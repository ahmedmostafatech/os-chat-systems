#pragma once

#include "common.h"

#include <string>

struct ModeScreen {
    char username[MAX_USERNAME]{};
    bool focusInput = true;

    bool draw(const std::string& error);
};
