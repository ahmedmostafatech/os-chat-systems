#pragma once

#include <windows.h>

#include <algorithm>
#include <deque>
#include <string>
#include <utility>

namespace socket_chat {

// Input is polled alongside network state, so an idle terminal or open pipe
// cannot keep a client alive after the server has disconnected it.
class ConsoleInput {
public:
    bool readLine(std::string& line)
    {
        if (lines_.empty() && !closed_) {
            poll();
        }
        if (lines_.empty()) {
            return false;
        }
        line = std::move(lines_.front());
        lines_.pop_front();
        return true;
    }

    bool closed() const { return closed_ && lines_.empty(); }

private:
    void consume(char value)
    {
        if (value == '\n' && previousCr_) {
            previousCr_ = false;
            return;
        }
        previousCr_ = value == '\r';
        if (value == '\r' || value == '\n') {
            lines_.push_back(std::move(line_));
            line_.clear();
        } else if (value == '\b') {
            eraseCharacter();
        } else if (line_.size() < 4096) {
            line_.push_back(value);
        }
    }

    void eraseCharacter()
    {
        if (line_.empty()) {
            return;
        }
        do {
            const auto value = static_cast<unsigned char>(line_.back());
            line_.pop_back();
            if ((value & 0xc0U) != 0x80U) {
                break;
            }
        } while (!line_.empty());
    }

    void endOfInput()
    {
        closed_ = true;
        if (!line_.empty()) {
            lines_.push_back(std::move(line_));
            line_.clear();
        }
    }

    void poll()
    {
        const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
        if (input == INVALID_HANDLE_VALUE || input == nullptr) {
            endOfInput();
            return;
        }
        DWORD mode = 0;
        if (GetConsoleMode(input, &mode)) {
            pollConsole(input);
            return;
        }
        const DWORD type = GetFileType(input);
        DWORD available = 256;
        if (type == FILE_TYPE_PIPE && !PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) {
            endOfInput();
            return;
        }
        if (type != FILE_TYPE_PIPE && type != FILE_TYPE_DISK) {
            endOfInput();
            return;
        }
        if (available == 0) {
            return;
        }
        char buffer[256]{};
        DWORD received = 0;
        if (!ReadFile(input, buffer, std::min<DWORD>(available, sizeof(buffer)), &received, nullptr) || received == 0) {
            endOfInput();
            return;
        }
        for (DWORD index = 0; index < received; ++index) {
            consume(buffer[index]);
        }
    }

    void pollConsole(HANDLE input)
    {
        DWORD available = 0;
        if (!GetNumberOfConsoleInputEvents(input, &available) || available == 0) {
            return;
        }
        INPUT_RECORD records[32]{};
        DWORD received = 0;
        if (!ReadConsoleInputW(input, records, std::min<DWORD>(available, 32), &received)) {
            endOfInput();
            return;
        }
        for (DWORD index = 0; index < received; ++index) {
            if (records[index].EventType != KEY_EVENT || !records[index].Event.KeyEvent.bKeyDown) {
                continue;
            }
            const wchar_t value = records[index].Event.KeyEvent.uChar.UnicodeChar;
            if (value == 0) {
                continue;
            }
            if (value == 4 || value == 26) {
                endOfInput();
                return;
            }
            if (value >= 0xd800 && value <= 0xdbff) {
                highSurrogate_ = value;
                continue;
            }
            wchar_t characters[2]{value, 0};
            int count = 1;
            if (value >= 0xdc00 && value <= 0xdfff && highSurrogate_ != 0) {
                characters[0] = highSurrogate_;
                characters[1] = value;
                count = 2;
            }
            highSurrogate_ = 0;
            char utf8[4]{};
            const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, characters, count, utf8, sizeof(utf8), nullptr, nullptr);
            if (length > 0) {
                for (WORD repeat = 0; repeat < records[index].Event.KeyEvent.wRepeatCount; ++repeat) {
                    for (int byte = 0; byte < length; ++byte) {
                        consume(utf8[byte]);
                    }
                    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
                    DWORD written = 0;
                    if (value == '\r') {
                        WriteConsoleW(output, L"\r\n", 2, &written, nullptr);
                    } else if (value == '\b') {
                        WriteConsoleW(output, L"\b \b", 3, &written, nullptr);
                    } else {
                        WriteConsoleW(output, characters, static_cast<DWORD>(count), &written, nullptr);
                    }
                }
            }
        }
    }

    bool closed_ = false;
    bool previousCr_ = false;
    wchar_t highSurrogate_ = 0;
    std::string line_;
    std::deque<std::string> lines_;
};

} // namespace socket_chat
