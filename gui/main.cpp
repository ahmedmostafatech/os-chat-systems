#include <windows.h>
#include <d3d11.h>
#include <string>
#include <vector>

#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"

#include "screens/modeScreen.h"
#include "screens/chatScreen.h"
#include "../common/ChatBackend.h"
#include "../shm/SharedMemBackend.h"
#include <memory>
#include <mutex>
#include <cstring>

static ChatMessage MakeChatMessage(const char* sender, const std::string& text) {
    ChatMessage msg{};
    if (sender) {
        std::strncpy(msg.sender, sender, MAX_USERNAME - 1);
        msg.sender[MAX_USERNAME - 1] = '\0';
    }
    std::strncpy(msg.text, text.c_str(), MAX_MSG_LEN - 1);
    msg.text[MAX_MSG_LEN - 1] = '\0';
    msg.timestamp = 0;
    return msg;
}

static ID3D11Device* g_pd3dDevice = nullptr;
static ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
static IDXGISwapChain* g_pSwapChain = nullptr;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, featureLevelArray, 2,
        D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext
    );
    if (res != S_OK) return false;

    ID3D11Texture2D* pBackBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
    return g_mainRenderTargetView != nullptr;
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED && g_pd3dDevice) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            ID3D11Texture2D* pBackBuffer = nullptr;
            g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
            if (pBackBuffer) {
                g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
                pBackBuffer->Release();
            }
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int main() {
    WNDCLASSEXW wc{ sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandleW(nullptr), nullptr, nullptr, nullptr, nullptr, L"OSChatGui", nullptr };
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"OS Chat System", WS_OVERLAPPEDWINDOW, 100, 100, 900, 600, nullptr, nullptr, wc.hInstance, nullptr);

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    enum class AppScreen { ModeSelect, Chat };
    AppScreen currentScreen = AppScreen::ModeSelect;
    ChatMode selectedMode = ChatMode::Sockets;
    std::vector<ChatMessage> messages;
    std::string outgoingMessage;
    bool sendClicked = false;
    std::unique_ptr<ChatBackend> backend;
std::mutex incomingMutex;
std::vector<ChatMessage> incomingQueue;
bool isConnected = false;

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (currentScreen == AppScreen::ModeSelect) {
    if (DrawModeScreen(selectedMode)) {
        messages.clear();
        isConnected = false;
        backend.reset();

        if (selectedMode == ChatMode::SharedMemory) {
            auto shm = std::make_unique<SharedMemBackend>();
            shm->onMessageReceived = [&](const ChatMessage& msg) {
                std::lock_guard<std::mutex> lock(incomingMutex);
                incomingQueue.push_back(msg);
            };
            shm->onError = [&](const std::string& err) {
                std::lock_guard<std::mutex> lock(incomingMutex);
               incomingQueue.push_back(MakeChatMessage("System", err));
            };
            if (shm->connectToChat("Jana")) {
                isConnected = true;
            }
            backend = std::move(shm);
        }

        currentScreen = AppScreen::Chat;
    }
} else {
    {
        std::lock_guard<std::mutex> lock(incomingMutex);
        for (auto& m : incomingQueue) {
            messages.push_back(m);
        }
        incomingQueue.clear();
    }

    bool stay = DrawChatScreen(selectedMode, messages, outgoingMessage, sendClicked);
    if (sendClicked && !outgoingMessage.empty()) {
        if (backend && isConnected && selectedMode == ChatMode::SharedMemory) {
            backend->sendMessage(outgoingMessage);
        }
    messages.push_back(MakeChatMessage("Me", outgoingMessage));
        outgoingMessage.clear();
        sendClicked = false;
    }
    if (!stay) {
        if (backend) {
            backend->disconnect();
            backend.reset();
        }
        isConnected = false;
        currentScreen = AppScreen::ModeSelect;
    }
}

        ImGui::Render();
        const float clear_color[4] = { 0.1f, 0.1f, 0.12f, 1.0f };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_pSwapChain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}