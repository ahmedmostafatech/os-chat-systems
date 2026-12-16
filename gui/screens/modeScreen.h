#pragma once

#include "common.h"

#include <string>

struct ModeScreen {
    enum class Mode { SharedMemory, Sockets };

    ModeScreen();

    Mode mode = Mode::SharedMemory;
    char username[MAX_USERNAME]{};
    char host[256]{};
    int port = DEFAULT_PORT;
    bool focusInput = true;

    bool draw(const std::string& error);

private:
    std::string inputError_;
};
