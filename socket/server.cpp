#include "socket_protocol.h"
#include "console_input.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <ctime>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

using socket_chat::Frame;
using socket_chat::Socket;
using socket_chat::Type;
using Clock = std::chrono::steady_clock;
constexpr std::size_t MAX_PENDING_BYTES = 64 * 1024;
constexpr std::size_t MAX_CONNECTIONS = MAX_USERS * 3;
std::atomic<bool> stopRequested{false};

BOOL WINAPI stopHandler(DWORD event)
{
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT || event == CTRL_CLOSE_EVENT) {
        stopRequested = true;
        return TRUE;
    }
    return FALSE;
}

struct Peer {
    explicit Peer(Socket accepted) : socket(std::move(accepted)) {}
    Socket socket;
    std::string username;
    std::vector<std::uint8_t> input;
    std::vector<std::uint8_t> output;
    std::size_t sent = 0;
    bool closing = false;
    bool dead = false;
    Clock::time_point acceptedAt = Clock::now();
    Clock::time_point partialSince = acceptedAt;
    Clock::time_point queuedSince = acceptedAt;
    Clock::time_point closingSince = acceptedAt;
};

class Server {
public:
    int run(const std::string& host, std::uint16_t port)
    {
        socket_chat::Winsock winsock;
        if (winsock.error() != 0) {
            std::cerr << socket_chat::systemError("WSAStartup", winsock.error()) << '\n';
            return 1;
        }
        // Connection owners must be destroyed before WSACleanup.
        Socket listener(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
        if (listener.get() == INVALID_SOCKET) {
            std::cerr << socket_chat::systemError("socket", WSAGetLastError()) << '\n';
            return 1;
        }
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
            std::cerr << "Server host must be an IPv4 address.\n";
            return 1;
        }
        const int exclusive = 1;
        std::string error;
        if (setsockopt(listener.get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) == SOCKET_ERROR ||
            bind(listener.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR ||
            listen(listener.get(), SOMAXCONN) == SOCKET_ERROR) {
            std::cerr << socket_chat::systemError("bind/listen", WSAGetLastError()) << '\n';
            return 1;
        }
        if (!socket_chat::setBlocking(listener.get(), false, error)) {
            std::cerr << error << '\n';
            return 1;
        }
        int addressSize = sizeof(address);
        if (getsockname(listener.get(), reinterpret_cast<sockaddr*>(&address), &addressSize) == SOCKET_ERROR) {
            std::cerr << socket_chat::systemError("getsockname", WSAGetLastError()) << '\n';
            return 1;
        }
        SetConsoleCtrlHandler(stopHandler, TRUE);
        std::cout << "Listening on " << host << ':' << ntohs(address.sin_port) << std::endl;
        std::cout << "Type /quit or press Ctrl+C to stop.\n" << std::flush;
        socket_chat::ConsoleInput commands;
        int result = 0;
        while (!stopRequested) {
            std::string command;
            while (commands.readLine(command)) {
                if (command == "/quit" || command == "quit") {
                    stopRequested = true;
                    break;
                }
            }
            if (stopRequested) {
                break;
            }
            fd_set readable;
            fd_set writable;
            FD_ZERO(&readable);
            FD_ZERO(&writable);
            FD_SET(listener.get(), &readable);
            for (const auto& peer : peers_) {
                if (!peer->dead && !peer->closing) {
                    FD_SET(peer->socket.get(), &readable);
                }
                if (!peer->dead && peer->sent < peer->output.size()) {
                    FD_SET(peer->socket.get(), &writable);
                }
            }
            timeval timeout{0, 50000};
            const int ready = select(0, &readable, &writable, nullptr, &timeout);
            if (ready == SOCKET_ERROR) {
                std::cerr << socket_chat::systemError("select", WSAGetLastError()) << '\n';
                result = 1;
                break;
            }
            if (FD_ISSET(listener.get(), &readable)) {
                acceptPeers(listener.get());
            }
            for (const auto& peer : peers_) {
                if (!peer->dead && !peer->closing && FD_ISSET(peer->socket.get(), &readable)) {
                    receive(*peer);
                }
                if (!peer->dead && FD_ISSET(peer->socket.get(), &writable)) {
                    transmit(*peer);
                }
                expire(*peer);
            }
            // Queue one coherent user list. Dropping a slow peer while queueing
            // can change membership again, so repeat until it stays stable.
            while (usersDirty_) {
                usersDirty_ = false;
                broadcast(Type::Users, socket_chat::encodeUsers(usernames()));
            }
            peers_.erase(std::remove_if(peers_.begin(), peers_.end(), [](const auto& peer) {
                return peer->dead || (peer->closing && peer->sent == peer->output.size());
            }), peers_.end());
        }
        for (const auto& peer : peers_) {
            shutdown(peer->socket.get(), SD_BOTH);
        }
        peers_.clear();
        SetConsoleCtrlHandler(stopHandler, FALSE);
        std::cout << "Socket server stopped cleanly.\n" << std::flush;
        return result;
    }

private:
    std::vector<std::unique_ptr<Peer>> peers_;
    bool usersDirty_ = false;

    std::vector<std::string> usernames() const
    {
        std::vector<std::string> result;
        for (const auto& peer : peers_) {
            if (!peer->dead && !peer->closing && !peer->username.empty()) {
                result.push_back(peer->username);
            }
        }
        return result;
    }

    void markDead(Peer& peer)
    {
        if (!peer.dead && !peer.closing && !peer.username.empty()) {
            usersDirty_ = true;
        }
        peer.dead = true;
    }

    void queue(Peer& peer, Type type, const std::vector<std::uint8_t>& payload)
    {
        const auto packet = socket_chat::encode(type, payload);
        if (peer.output.size() - peer.sent + packet.size() > MAX_PENDING_BYTES) {
            markDead(peer);
            return;
        }
        if (peer.sent != 0) {
            peer.output.erase(peer.output.begin(), peer.output.begin() + peer.sent);
            peer.sent = 0;
        }
        if (peer.output.empty()) {
            peer.queuedSince = Clock::now();
        }
        peer.output.insert(peer.output.end(), packet.begin(), packet.end());
    }

    void reject(Peer& peer, const std::string& error)
    {
        if (peer.closing || peer.dead) {
            return;
        }
        queue(peer, Type::Error, socket_chat::bytes(error));
        if (!peer.username.empty()) {
            usersDirty_ = true;
        }
        peer.closing = true;
        peer.closingSince = Clock::now();
        peer.input.clear();
    }

    void broadcast(Type type, const std::vector<std::uint8_t>& payload)
    {
        for (const auto& peer : peers_) {
            if (!peer->username.empty() && !peer->closing && !peer->dead) {
                queue(*peer, type, payload);
            }
        }
    }

    void acceptPeers(SOCKET listener)
    {
        // Bound each pass so a connection flood cannot starve existing chat.
        for (std::size_t count = 0; count < MAX_CONNECTIONS; ++count) {
            Socket accepted(accept(listener, nullptr, nullptr));
            if (accepted.get() == INVALID_SOCKET) {
                return;
            }
            if (peers_.size() >= MAX_CONNECTIONS) {
                continue;
            }
            std::string error;
            if (!socket_chat::setBlocking(accepted.get(), false, error) ||
                !socket_chat::configureSocket(accepted.get(), error)) {
                continue;
            }
            peers_.push_back(std::make_unique<Peer>(std::move(accepted)));
        }
    }

    void process(Peer& peer, const Frame& frame)
    {
        if (peer.username.empty()) {
            const std::string name = socket_chat::text(frame.payload);
            const auto active = usernames();
            if (frame.type != Type::Hello || !socket_chat::validUsername(name)) {
                reject(peer, "Send a valid username of 1 to 31 bytes before chatting.");
            } else if (std::find(active.begin(), active.end(), name) != active.end()) {
                reject(peer, "That username is already connected.");
            } else if (active.size() >= MAX_USERS) {
                reject(peer, "The socket chat room is full (8 users).");
            } else {
                peer.username = name;
                queue(peer, Type::Welcome, {});
                usersDirty_ = true;
                std::cout << "Joined: " << name << '\n' << std::flush;
            }
            return;
        }
        if (frame.type == Type::Say) {
            const std::string message = socket_chat::text(frame.payload);
            if (!socket_chat::validText(message)) {
                reject(peer, "Message must contain 1 to 255 bytes and no NUL characters.");
                return;
            }
            broadcast(Type::Message, socket_chat::encodeMessage(peer.username, message, static_cast<std::int64_t>(std::time(nullptr))));
        } else if (frame.type == Type::Goodbye && frame.payload.empty()) {
            markDead(peer);
        } else {
            reject(peer, "Unexpected socket frame for a connected user.");
        }
    }

    void receive(Peer& peer)
    {
        std::uint8_t buffer[4096]{};
        const int received = recv(peer.socket.get(), reinterpret_cast<char*>(buffer), sizeof(buffer), 0);
        if (received == 0) {
            markDead(peer);
            return;
        }
        if (received == SOCKET_ERROR) {
            if (WSAGetLastError() != WSAEWOULDBLOCK) {
                markDead(peer);
            }
            return;
        }
        if (peer.input.empty()) {
            peer.partialSince = Clock::now();
        }
        peer.input.insert(peer.input.end(), buffer, buffer + received);
        while (!peer.dead && !peer.closing) {
            Frame frame;
            std::string error;
            const auto result = socket_chat::parse(peer.input, frame, error);
            if (result == socket_chat::ParseResult::Invalid) {
                reject(peer, error);
                break;
            }
            if (result == socket_chat::ParseResult::Incomplete) {
                break;
            }
            process(peer, frame);
            peer.partialSince = Clock::now();
        }
    }

    void transmit(Peer& peer)
    {
        if (peer.sent == peer.output.size()) {
            return;
        }
        const int sent = send(peer.socket.get(), reinterpret_cast<const char*>(peer.output.data() + peer.sent),
                              static_cast<int>(peer.output.size() - peer.sent), 0);
        if (sent == SOCKET_ERROR) {
            if (WSAGetLastError() != WSAEWOULDBLOCK) {
                markDead(peer);
            }
        } else if (sent > 0) {
            peer.sent += static_cast<std::size_t>(sent);
            if (peer.sent == peer.output.size()) {
                peer.output.clear();
                peer.sent = 0;
            }
        }
    }

    void expire(Peer& peer)
    {
        const auto now = Clock::now();
        if (!peer.dead && !peer.closing && peer.username.empty() &&
            now - peer.acceptedAt > std::chrono::milliseconds(socket_chat::IO_TIMEOUT_MS)) {
            reject(peer, "Timed out waiting for a username.");
        } else if (!peer.dead && !peer.closing && !peer.input.empty() &&
                   now - peer.partialSince > std::chrono::milliseconds(socket_chat::IO_TIMEOUT_MS)) {
            reject(peer, "Timed out receiving an incomplete socket frame.");
        }
        if ((peer.closing && now - peer.closingSince > std::chrono::seconds(2)) ||
            (!peer.output.empty() && now - peer.queuedSince > std::chrono::seconds(5))) {
            markDead(peer);
        }
    }
};

bool parsePort(const std::string& value, std::uint16_t& port)
{
    unsigned int number = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), number);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || number > 65535) {
        return false;
    }
    port = static_cast<std::uint16_t>(number);
    return true;
}

} // namespace

int main(int argc, char* argv[])
{
    std::string host = DEFAULT_HOST;
    std::uint16_t port = DEFAULT_PORT;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--host" && index + 1 < argc) {
            host = argv[++index];
        } else if (argument == "--port" && index + 1 < argc) {
            if (!parsePort(argv[++index], port)) {
                std::cerr << "Server port must be from 0 to 65535.\n";
                return 1;
            }
        } else {
            std::cerr << "Usage: chat_socket_server [--host IPv4-address] [--port 0..65535]\n";
            return argument == "--help" ? 0 : 1;
        }
    }
    Server server;
    return server.run(host, port);
}
