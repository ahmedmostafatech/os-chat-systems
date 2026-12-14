#pragma once


enum class ChatMode
{
    Sockets,
    SharedMemory
};


bool DrawModeScreen(ChatMode& selectedMode);