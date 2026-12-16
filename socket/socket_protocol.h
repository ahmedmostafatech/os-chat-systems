#pragma once

// Internal transport declarations. Public GUI headers never include WinSock.
#include <winsock2.h>
#include <ws2tcpip.h>

#include "common.h"

#include <cstdint>
#include <string>
#include <vector>

namespace socket_chat {

constexpr std::size_t HEADER_SIZE = 8;
constexpr std::size_t MAX_PAYLOAD = 512;
constexpr int IO_TIMEOUT_MS = 5000;

enum class Type : std::uint8_t {
    Hello = 1, Welcome = 2, Say = 3, Message = 4,
    Users = 5, Error = 6, Goodbye = 7
};

struct Frame {
    Type type{};
    std::vector<std::uint8_t> payload;
};

enum class ParseResult { Incomplete, Complete, Invalid };
enum class ReadResult { Complete, Closed, Error };

class Winsock {
public:
    Winsock();
    ~Winsock();
    Winsock(const Winsock&) = delete;
    Winsock& operator=(const Winsock&) = delete;
    int error() const { return error_; }
private:
    int error_;
};

class Socket {
public:
    explicit Socket(SOCKET value = INVALID_SOCKET) : value_(value) {}
    ~Socket();
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    SOCKET get() const { return value_; }
    SOCKET release();
    void reset(SOCKET value = INVALID_SOCKET);
private:
    SOCKET value_;
};

std::string systemError(const std::string& action, int code);
bool validUsername(const std::string& name);
bool validText(const std::string& text);
std::vector<std::uint8_t> bytes(const std::string& text);
std::string text(const std::vector<std::uint8_t>& payload);
std::vector<std::uint8_t> encode(Type type, const std::vector<std::uint8_t>& payload = {});
ParseResult parse(std::vector<std::uint8_t>& buffer, Frame& frame, std::string& error);
ReadResult readFrame(SOCKET socket, Frame& frame, std::string& error, int firstByteTimeoutMs = -1);
bool sendFrame(SOCKET socket, Type type, const std::vector<std::uint8_t>& payload, std::string& error);
bool setBlocking(SOCKET socket, bool blocking, std::string& error);
bool configureSocket(SOCKET socket, std::string& error);
Socket connectSocket(const std::string& host, std::uint16_t port, std::string& error);
std::vector<std::uint8_t> encodeUsers(const std::vector<std::string>& users);
bool decodeUsers(const std::vector<std::uint8_t>& payload, std::vector<std::string>& users);
std::vector<std::uint8_t> encodeMessage(const std::string& sender, const std::string& message, std::int64_t timestamp);
bool decodeMessage(const std::vector<std::uint8_t>& payload, ChatMessage& message);

} // namespace socket_chat
