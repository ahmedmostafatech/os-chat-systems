#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "imgui.h"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"

#include "SharedMemBackend.h"
#include "SocketBackend.h"
#include "chatClient.h"
#include "screens/chatScreen.h"
#include "screens/modeScreen.h"

#include <memory>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

using Microsoft::WRL::ComPtr;

struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11RenderTargetView> target;

    bool createTarget()
    {
        ComPtr<ID3D11Texture2D> buffer;
        return SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf()))) &&
               SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, target.GetAddressOf()));
    }

    bool init(HWND window)
    {
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 2;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = window;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        for (auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
            if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(
                    nullptr, driver, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc,
                    swapChain.ReleaseAndGetAddressOf(), device.ReleaseAndGetAddressOf(),
                    nullptr, context.ReleaseAndGetAddressOf()))) {
                return createTarget();
            }
        }
        return false;
    }

    bool resize(UINT width, UINT height)
    {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        target.Reset();
        return SUCCEEDED(swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)) &&
               createTarget();
    }

    bool present()
    {
        const float clearColor[] = {0.06f, 0.08f, 0.12f, 1.0f};
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(target.Get(), clearColor);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        return SUCCEEDED(swapChain->Present(1, 0));
    }
};

UINT resizeWidth = 0;
UINT resizeHeight = 0;

LRESULT CALLBACK WndProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(window, msg, wParam, lParam)) {
        return 1;
    }
    switch (msg) {
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {560, 520};
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            resizeWidth = LOWORD(lParam);
            resizeHeight = HIWORD(lParam);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wParam, lParam);
}

void configureUi()
{
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.Fonts->AddFontDefaultVector();
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.FontSizeBase = 17.0f;
    style.WindowPadding = ImVec2(20, 18);
    style.FramePadding = ImVec2(12, 8);
    style.ItemSpacing = ImVec2(12, 10);
    style.FrameRounding = 5;
    style.ChildRounding = 9;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.08f, 0.12f, 1);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.09f, 0.12f, 0.17f, 1);
    style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.65f, 0.73f, 0.82f, 1);
    style.Colors[ImGuiCol_Button] = ImVec4(0.04f, 0.42f, 0.41f, 1);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.05f, 0.52f, 0.49f, 1);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.03f, 0.34f, 0.34f, 1);
}

int runChat(HWND window, Graphics& graphics)
{
    ChatClient client(std::make_unique<SharedMemBackend>());
    ModeScreen login;
    ChatScreen chat;

    for (;;) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                return 0;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        const ChatState& state = client.update();
        if (IsIconic(window)) {
            Sleep(50);
            continue;
        }
        if (resizeWidth && resizeHeight) {
            if (!graphics.resize(resizeWidth, resizeHeight)) {
                return 1;
            }
            resizeWidth = resizeHeight = 0;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("OS Chat", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        if (!state.connected) {
            if (login.draw(state.error)) {
                chat = {};
                if (login.mode == ModeScreen::Mode::Sockets) {
                    client.setBackend(std::make_unique<SocketBackend>());
                    client.connect(login.username, login.host, static_cast<uint16_t>(login.port));
                } else {
                    client.setBackend(std::make_unique<SharedMemBackend>());
                    client.connect(login.username);
                }
            }
        } else {
            const auto action = chat.draw(state, login.username,
                                          login.mode == ModeScreen::Mode::Sockets ? "Sockets" : "Shared Memory");
            if (action == ChatScreen::Action::Disconnect) {
                client.disconnect();
            } else if (action == ChatScreen::Action::Send) {
                client.send(chat.draft);
                chat.draft[0] = '\0';
            }
        }
        ImGui::End();
        ImGui::Render();
        if (!graphics.present()) {
            return 1;
        }
    }
}

int runWindow(HWND window, int show)
{
    Graphics graphics;
    if (!graphics.init(window)) {
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    configureUi();
    int result = 1;
    if (ImGui_ImplWin32_Init(window)) {
        if (ImGui_ImplDX11_Init(graphics.device.Get(), graphics.context.Get())) {
            ShowWindow(window, show);
            UpdateWindow(window);
            result = runChat(window, graphics);
            ImGui_ImplDX11_Shutdown();
        }
        ImGui_ImplWin32_Shutdown();
    }
    ImGui::DestroyContext();
    return result;
}

} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show)
{
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"OSChatGui";
    if (!RegisterClassW(&wc)) {
        return 1;
    }

    HWND window = CreateWindowW(wc.lpszClassName, L"OS Chat System", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 900, 600,
                                nullptr, nullptr, instance, nullptr);
    const int result = window ? runWindow(window, show) : 1;
    if (IsWindow(window)) {
        DestroyWindow(window);
    }
    UnregisterClassW(wc.lpszClassName, instance);
    return result;
}
