#include "SocketBackend.h"
#include "chatClient.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct Probe {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::string> users;
    std::vector<ChatMessage> messages;
    std::vector<std::string> errors;
    int disconnections = 0;
    bool sessionCallbackOnMain = false;
    bool lastErrorOnMain = false;
    const std::thread::id mainThread = std::this_thread::get_id();
    SocketBackend backend;

    Probe()
    {
        backend.onUsersUpdated = [this](const std::vector<std::string>& names) {
            std::lock_guard<std::mutex> lock(mutex);
            users = names;
            recordThread();
        };
        backend.onMessageReceived = [this](const ChatMessage& message) {
            std::lock_guard<std::mutex> lock(mutex);
            messages.push_back(message);
            recordThread();
        };
        backend.onError = [this](const std::string& error) {
            std::lock_guard<std::mutex> lock(mutex);
            errors.push_back(error);
            lastErrorOnMain = std::this_thread::get_id() == mainThread;
            changed.notify_all();
        };
        backend.onDisconnected = [this] {
            std::lock_guard<std::mutex> lock(mutex);
            ++disconnections;
            recordThread();
        };
    }

    ~Probe() { backend.disconnect(); }

    void recordThread()
    {
        sessionCallbackOnMain |= std::this_thread::get_id() == mainThread;
        changed.notify_all();
    }

    template <typename Predicate>
    void wait(Predicate predicate, const std::string& failure)
    {
        std::unique_lock<std::mutex> lock(mutex);
        require(changed.wait_for(lock, 8s, predicate), failure);
    }

    void expectUsers(std::vector<std::string> expected)
    {
        std::sort(expected.begin(), expected.end());
        wait([&] {
            auto actual = users;
            std::sort(actual.begin(), actual.end());
            return actual == expected;
        }, "User list did not match expected membership");
    }

    void expectMessage(const std::string& sender, const std::string& text)
    {
        wait([&] {
            return std::any_of(messages.begin(), messages.end(), [&](const ChatMessage& message) {
                return message.sender == sender && message.text == text && message.timestamp > 0;
            });
        }, "Missing message from " + sender);
    }

    void expectExactlyOnce(const std::string& sender, const std::string& text)
    {
        std::lock_guard<std::mutex> lock(mutex);
        require(std::count_if(messages.begin(), messages.end(), [&](const ChatMessage& message) {
            return message.sender == sender && message.text == text;
        }) == 1, "Message was missing or delivered more than once");
    }
};

void runProtocolTest(uint16_t port)
{
    Probe probe;
    require(probe.backend.connectToChat("ProtocolUser", DEFAULT_HOST, port), "Fake-server handshake failed");
    probe.expectUsers({"ProtocolUser"});
    probe.expectMessage("ProtocolUser", "Fragmented server response");
    probe.wait([&] { return probe.disconnections == 1; }, "Invalid server frame did not disconnect");
    probe.backend.disconnect();
    require(probe.errors.size() == 1 && !probe.lastErrorOnMain && !probe.sessionCallbackOnMain,
            "Protocol failure did not report exactly one background error and disconnection");
    std::cout << "PASS backend receives fragmented frames and rejects invalid server data\n";
}

void testGuiController(uint16_t port, Probe& observer)
{
    ChatClient client(std::make_unique<SocketBackend>());
    auto pump = [&](auto predicate, const std::string& failure) {
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto& state = client.update();
            require(state.error.empty(), state.error);
            if (predicate(state)) {
                return;
            }
            std::this_thread::sleep_for(5ms);
        }
        throw std::runtime_error(failure);
    };
    for (int session = 0; session != 2; ++session) {
        client.setBackend(std::make_unique<SocketBackend>());
        client.connect("GuiUser", DEFAULT_HOST, port);
        pump([](const ChatState& state) {
            return state.connected &&
                   std::find(state.users.begin(), state.users.end(), "GuiUser") != state.users.end();
        }, "GUI controller did not marshal users onto the UI thread");
        client.send("Message through GUI controller");
        pump([](const ChatState& state) {
            return std::any_of(state.messages.begin(), state.messages.end(), [](const ChatMessage& message) {
                return std::string(message.text) == "Message through GUI controller";
            });
        }, "GUI controller did not marshal messages onto the UI thread");
        client.disconnect();
        require(!client.update().connected && client.update().messages.empty(),
                "GUI controller retained a disconnected session");
        observer.expectUsers({"Ahmed", "Alaa"});
    }
    std::cout << "PASS GUI controller host/port forwarding, event delivery, and backend replacement\n";
}

void run(uint16_t port)
{
    Probe invalid;
    for (const auto& name : std::vector<std::string>{"", "   ", std::string(MAX_USERNAME, 'x'),
                                                   std::string("A\0B", 3)}) {
        require(!invalid.backend.connectToChat(name, DEFAULT_HOST, port), "Invalid username accepted");
    }
    require(!invalid.backend.connectToChat("InvalidPort", DEFAULT_HOST, 0), "Port zero accepted");
    require(!invalid.errors.empty(), "Connection failures did not report an error");
    const std::string longestName(MAX_USERNAME - 1, 'n');
    require(invalid.backend.connectToChat(longestName, DEFAULT_HOST, port), "31-byte username rejected");
    invalid.expectUsers({longestName});
    std::size_t errorCount;
    {
        std::lock_guard<std::mutex> lock(invalid.mutex);
        errorCount = invalid.errors.size();
    }
    for (const auto& text : std::vector<std::string>{"", std::string(MAX_MSG_LEN, 'x'), std::string("A\0B", 3)}) {
        invalid.backend.sendMessage(text);
    }
    {
        std::lock_guard<std::mutex> lock(invalid.mutex);
        require(invalid.errors.size() == errorCount + 3, "Invalid messages did not each report an error");
    }
    invalid.backend.sendMessage("Still connected after local validation");
    invalid.expectMessage(longestName, "Still connected after local validation");
    invalid.backend.disconnect();

    Probe ahmed;
    Probe alaa;
    require(ahmed.backend.connectToChat("Ahmed", DEFAULT_HOST, port), "Ahmed could not connect");
    require(alaa.backend.connectToChat("Alaa", DEFAULT_HOST, port), "Alaa could not connect");
    ahmed.expectUsers({"Ahmed", "Alaa"});
    alaa.expectUsers({"Ahmed", "Alaa"});
    ahmed.backend.sendMessage("Hello Alaa");
    ahmed.expectMessage("Ahmed", "Hello Alaa");
    alaa.expectMessage("Ahmed", "Hello Alaa");
    alaa.backend.sendMessage("Hello Ahmed");
    ahmed.expectMessage("Alaa", "Hello Ahmed");
    alaa.expectMessage("Alaa", "Hello Ahmed");
    const std::string maximum(MAX_MSG_LEN - 1, 'm');
    ahmed.backend.sendMessage(maximum);
    alaa.expectMessage("Ahmed", maximum);

    Probe duplicate;
    require(!duplicate.backend.connectToChat("Ahmed", DEFAULT_HOST, port), "Duplicate name accepted");
    require(!duplicate.errors.empty(), "Duplicate name rejection did not report an error");

    std::thread first([&] {
        for (int i = 0; i < 16; ++i) {
            ahmed.backend.sendMessage("A-" + std::to_string(i));
        }
    });
    std::thread second([&] {
        for (int i = 0; i < 16; ++i) {
            alaa.backend.sendMessage("B-" + std::to_string(i));
        }
    });
    first.join();
    second.join();
    for (int i = 0; i < 16; ++i) {
        for (auto* probe : {&ahmed, &alaa}) {
            probe->expectMessage("Ahmed", "A-" + std::to_string(i));
            probe->expectMessage("Alaa", "B-" + std::to_string(i));
        }
    }
    std::cout << "PASS two clients, sender identity, timestamps, 255-byte message, simultaneous broadcasts\n";

    alaa.backend.disconnect();
    alaa.backend.disconnect();
    require(alaa.disconnections == 1, "Disconnect callback was missing or repeated");
    ahmed.expectUsers({"Ahmed"});
    for (auto* probe : {&ahmed, &alaa}) {
        probe->expectExactlyOnce("Ahmed", "Hello Alaa");
        probe->expectExactlyOnce("Alaa", "Hello Ahmed");
        probe->expectExactlyOnce("Ahmed", maximum);
        for (int i = 0; i < 16; ++i) {
            probe->expectExactlyOnce("Ahmed", "A-" + std::to_string(i));
            probe->expectExactlyOnce("Alaa", "B-" + std::to_string(i));
        }
    }
    require(alaa.backend.connectToChat("Alaa", DEFAULT_HOST, port), "Backend could not reconnect");
    ahmed.expectUsers({"Ahmed", "Alaa"});
    alaa.expectUsers({"Ahmed", "Alaa"});

    std::vector<std::unique_ptr<Probe>> extra;
    for (int i = 2; i < MAX_USERS; ++i) {
        auto probe = std::make_unique<Probe>();
        require(probe->backend.connectToChat("User" + std::to_string(i), DEFAULT_HOST, port),
                "Room rejected a client before capacity");
        extra.push_back(std::move(probe));
    }
    ahmed.wait([&] { return ahmed.users.size() == MAX_USERS; }, "Full room list missing");
    Probe full;
    require(!full.backend.connectToChat("Overflow", DEFAULT_HOST, port), "Room capacity was exceeded");
    require(!full.errors.empty(), "Room-full failure did not report an error");
    extra.clear();
    ahmed.expectUsers({"Ahmed", "Alaa"});
    std::cout << "PASS duplicate and full-room rejection, leave notifications, idempotent disconnect, reconnect\n";

    testGuiController(port, ahmed);
    ahmed.expectUsers({"Ahmed", "Alaa"});
    alaa.backend.disconnect();
    ahmed.expectUsers({"Ahmed"});
    {
        std::lock_guard<std::mutex> lock(ahmed.mutex);
        require(!ahmed.sessionCallbackOnMain && !alaa.sessionCallbackOnMain,
                "Session callback executed on caller thread");
        require(ahmed.errors.empty() && alaa.errors.empty(), "Unexpected error during normal chat");
    }

    std::cout << "READY_FOR_SHUTDOWN\n" << std::flush;
    ahmed.wait([&] { return ahmed.disconnections == 1; }, "Server shutdown did not notify client");
    ahmed.backend.disconnect();
    require(ahmed.disconnections == 1, "Server shutdown callback repeated");
    require(!ahmed.sessionCallbackOnMain && !alaa.sessionCallbackOnMain,
            "Session callback executed on caller thread");
    std::cout << "PASS server shutdown interrupts receive and joins all backend readers\n";
}

} // namespace

int main(int argc, char* argv[])
{
    try {
        require(argc == 2 || (argc == 3 && std::string(argv[2]) == "--protocol-test"),
                "Usage: chat_socket_test <port> [--protocol-test]");
        const int port = std::stoi(argv[1]);
        require(port > 0 && port <= 65535, "Invalid port");
        if (argc == 3) {
            runProtocolTest(static_cast<uint16_t>(port));
        } else {
            run(static_cast<uint16_t>(port));
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
