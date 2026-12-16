#include "SocketBackend.h"
#include "console_input.h"

#include <atomic>
#include <charconv>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

int main(int argc, char* argv[])
{
    if (argc < 2 || argc > 4) {
        std::cerr << "Usage: chat_socket_cli <username> [host] [port]\n";
        return 1;
    }
    std::uint16_t port = DEFAULT_PORT;
    if (argc == 4) {
        const std::string value = argv[3];
        unsigned int number = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
        if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || number == 0 || number > 65535) {
            std::cerr << "Port must be from 1 to 65535.\n";
            return 1;
        }
        port = static_cast<std::uint16_t>(number);
    }
    // Callback state outlives the backend that owns the receiver thread.
    std::mutex outputMutex;
    std::vector<std::string> users;
    std::atomic<bool> connected{false};
    SocketBackend backend;
    backend.onMessageReceived = [&](const ChatMessage& message) {
        std::lock_guard<std::mutex> lock(outputMutex);
        std::cout << message.sender << ": " << message.text << '\n' << std::flush;
    };
    backend.onUsersUpdated = [&](const std::vector<std::string>& updated) {
        std::lock_guard<std::mutex> lock(outputMutex);
        users = updated;
        std::cout << "Users:";
        for (const auto& user : users) {
            std::cout << ' ' << user;
        }
        std::cout << '\n' << std::flush;
    };
    backend.onError = [&](const std::string& error) {
        std::lock_guard<std::mutex> lock(outputMutex);
        std::cerr << "Error: " << error << '\n' << std::flush;
    };
    backend.onDisconnected = [&] {
        connected = false;
        std::lock_guard<std::mutex> lock(outputMutex);
        std::cout << "Disconnected.\n" << std::flush;
    };
    connected = true;
    if (!backend.connectToChat(argv[1], argc >= 3 ? argv[2] : DEFAULT_HOST, port)) {
        return 1;
    }
    std::cout << "Commands /users and /quit. Type a message to send.\n" << std::flush;
    socket_chat::ConsoleInput console;
    std::string input;
    while (connected) {
        if (!console.readLine(input)) {
            if (console.closed()) {
                break;
            }
            Sleep(25);
            continue;
        }
        if (input == "/quit") {
            break;
        }
        if (input == "/users") {
            std::lock_guard<std::mutex> lock(outputMutex);
            std::cout << "Users:";
            for (const auto& user : users) {
                std::cout << ' ' << user;
            }
            std::cout << '\n' << std::flush;
        } else {
            backend.sendMessage(input);
        }
    }
    backend.disconnect();
    return 0;
}
