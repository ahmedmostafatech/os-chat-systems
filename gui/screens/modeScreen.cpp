#include "ModeScreen.h"
#include "../third_party/imgui/imgui.h"

bool DrawModeScreen(ChatMode& selectedMode)
{
    bool modeSelected = false;

    ImGui::Begin("Choose Chat System");

    ImGui::Text("Welcome to OS Chat System");

    ImGui::Spacing();

    ImGui::Text("Select communication method:");

    ImGui::Spacing();

    if (ImGui::Button("System A - Sockets", ImVec2(250, 50)))
    {
        selectedMode = ChatMode::Sockets;
        modeSelected = true;
    }

    ImGui::Spacing();

    if (ImGui::Button("System B - Shared Memory", ImVec2(250, 50)))
    {
        selectedMode = ChatMode::SharedMemory;
        modeSelected = true;
    }

    ImGui::End();

    return modeSelected;
}