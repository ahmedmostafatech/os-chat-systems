#include "SharedMemBackend.h"
#include "common.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr auto CALLBACK_TIMEOUT = std::chrono::seconds(3);

bool contains_user(const std::vector<std::string>& users, const std::string& name)
{
    return std::find(users.begin(), users.end(), name) != users.end();
}

bool run_auto_test()
{
    const std::vector<std::string> client_names = {
        "Ahmed", "Abdelrahman", "Radwa"
    };

    // The mock keeps one session per process, so these clients take turns.
    // With shm_core_win.cpp, separate CLI processes can share the same room.
    for (const auto& username : client_names) {
        SharedMemBackend client;
        std::mutex state_mutex;
        std::condition_variable state_changed;
        std::vector<std::string> active_users;
        bool users_received = false;
        bool message_received = false;
        bool disconnected = false;
        std::string error;
        const std::string message_text = "Hello from " + username;

        client.onUsersUpdated = [&](const std::vector<std::string>& users) {
            std::lock_guard<std::mutex> lock(state_mutex);
            active_users = users;
            users_received = true;
            state_changed.notify_all();
        };
        client.onMessageReceived = [&](const ChatMessage& message) {
            std::lock_guard<std::mutex> lock(state_mutex);
            if (username == message.sender && message_text == message.text) {
                message_received = true;
                state_changed.notify_all();
            }
        };
        client.onError = [&](const std::string& message) {
            std::lock_guard<std::mutex> lock(state_mutex);
            error = message;
            state_changed.notify_all();
        };
        client.onDisconnected = [&] {
            std::lock_guard<std::mutex> lock(state_mutex);
            disconnected = true;
            state_changed.notify_all();
        };

        if (!client.connectToChat(username)) {
            std::cerr << "FAIL: " << username << " could not connect";
            if (!error.empty()) {
                std::cerr << ": " << error;
            }
            std::cerr << '\n';
            return false;
        }

        {
            std::unique_lock<std::mutex> lock(state_mutex);
            if (!state_changed.wait_for(lock, CALLBACK_TIMEOUT, [&] {
                    return users_received || !error.empty();
                }) || !contains_user(active_users, username)) {
                std::cerr << "FAIL: " << username
                          << " did not receive the expected active user list\n";
                lock.unlock();
                client.disconnect();
                return false;
            }
        }

        client.sendMessage(message_text);
        {
            std::unique_lock<std::mutex> lock(state_mutex);
            if (!state_changed.wait_for(lock, CALLBACK_TIMEOUT, [&] {
                    return message_received || !error.empty();
                }) || !message_received) {
                std::cerr << "FAIL: " << username
                          << " did not receive its message\n";
                lock.unlock();
                client.disconnect();
                return false;
            }
        }

        client.disconnect();
        {
            std::lock_guard<std::mutex> lock(state_mutex);
            if (!disconnected || !error.empty()) {
                std::cerr << "FAIL: " << username
                          << " did not disconnect cleanly";
                if (!error.empty()) {
                    std::cerr << ": " << error;
                }
                std::cerr << '\n';
                return false;
            }
        }
    }

    std::cout << "PASS: Ahmed, Abdelrahman, and Radwa connected, received user "
                 "lists and messages, and disconnected cleanly.\n";
    return true;
}

std::string format_time(int64_t timestamp)
{
    const std::time_t message_time = static_cast<std::time_t>(timestamp);
    const std::tm* local_time = localtime(&message_time);
    if (local_time == nullptr) {
        return "--:--";
    }

    char result[6]{};
    if (strftime(result, sizeof(result), "%H:%M", local_time) == 0) {
        return "--:--";
    }
    return result;
}

int run_interactive(const std::string& username)
{
    SharedMemBackend backend;
    std::mutex output_mutex;
    std::vector<std::string> active_users;

    backend.onMessageReceived = [&](const ChatMessage& message) {
        std::lock_guard<std::mutex> lock(output_mutex);
        std::cout << '\n' << '[' << format_time(message.timestamp) << "] "
                  << message.sender << ": " << message.text << '\n'
                  << "> " << std::flush;
    };
    backend.onUsersUpdated = [&](const std::vector<std::string>& users) {
        std::lock_guard<std::mutex> lock(output_mutex);
        active_users = users;
        std::cout << "\nUsers:";
        for (const auto& user : active_users) {
            std::cout << ' ' << user;
        }
        std::cout << "\n> " << std::flush;
    };
    backend.onError = [&](const std::string& message) {
        std::lock_guard<std::mutex> lock(output_mutex);
        std::cerr << "\nError: " << message << "\n> " << std::flush;
    };
    backend.onDisconnected = [&] {
        std::lock_guard<std::mutex> lock(output_mutex);
        std::cout << "\nDisconnected.\n" << std::flush;
    };

    if (!backend.connectToChat(username)) {
        std::lock_guard<std::mutex> lock(output_mutex);
        std::cerr << "Could not join the Shared Memory chat.\n";
        return 1;
    }

    {
        std::lock_guard<std::mutex> lock(output_mutex);
        std::cout << "Commands: /users, /quit. Type a message to send.\n> "
                  << std::flush;
    }

    std::string input;
    while (std::getline(std::cin, input)) {
        if (input == "/quit") {
            break;
        }
        if (input == "/users") {
            std::lock_guard<std::mutex> lock(output_mutex);
            std::cout << "Users:";
            for (const auto& user : active_users) {
                std::cout << ' ' << user;
            }
            std::cout << "\n> " << std::flush;
            continue;
        }

        backend.sendMessage(input);
        std::lock_guard<std::mutex> lock(output_mutex);
        std::cout << "> " << std::flush;
    }

    backend.disconnect();
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc == 2 && std::string(argv[1]) == "--auto-test") {
        return run_auto_test() ? 0 : 1;
    }

    if (argc == 2 && argv[1][0] != '\0') {
        return run_interactive(argv[1]);
    }

    std::cerr << "Usage: chat_shm_cli <username> | --auto-test\n";
    return 1;
}
