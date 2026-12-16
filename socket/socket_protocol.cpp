#include "socket_protocol.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>

namespace socket_chat {
namespace {

using Clock = std::chrono::steady_clock;

bool waitReadable(SOCKET socket, int timeoutMs, std::string& error)
{
    fd_set readers;
    FD_ZERO(&readers);
    FD_SET(socket, &readers);
    timeval timeout{};
    timeout.tv_sec = timeoutMs / 1000;
    timeout.tv_usec = (timeoutMs % 1000) * 1000;
    const int result = select(0, &readers, nullptr, nullptr, timeoutMs < 0 ? nullptr : &timeout);
    if (result > 0) {
        return true;
    }
    error = result == 0 ? "Timed out while receiving a socket frame."
                        : systemError("select", WSAGetLastError());
    return false;
}

ReadResult readBytes(SOCKET socket, std::uint8_t* data, std::size_t size,
                     Clock::time_point deadline, std::string& error)
{
    std::size_t offset = 0;
    while (offset < size) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (remaining <= 0 || !waitReadable(socket, static_cast<int>(remaining), error)) {
            if (remaining <= 0) {
                error = "Timed out while receiving a socket frame.";
            }
            return ReadResult::Error;
        }
        const int received = recv(socket, reinterpret_cast<char*>(data + offset), static_cast<int>(size - offset), 0);
        if (received == 0) {
            error = "The server closed an incomplete socket frame.";
            return ReadResult::Error;
        }
        if (received == SOCKET_ERROR) {
            error = systemError("recv", WSAGetLastError());
            return ReadResult::Error;
        }
        offset += static_cast<std::size_t>(received);
    }
    return ReadResult::Complete;
}

bool headerLength(const std::uint8_t* header, std::size_t& length, std::string& error)
{
    if (std::memcmp(header, "OSC1", 4) != 0 || header[5] != 0 ||
        header[4] < static_cast<std::uint8_t>(Type::Hello) ||
        header[4] > static_cast<std::uint8_t>(Type::Goodbye)) {
        error = "Invalid socket protocol header.";
        return false;
    }
    length = (static_cast<std::size_t>(header[6]) << 8U) | header[7];
    if (length > MAX_PAYLOAD) {
        error = "Socket frame exceeds the payload limit.";
        return false;
    }
    return true;
}

} // namespace

Winsock::Winsock()
{
    WSADATA data{};
    error_ = WSAStartup(MAKEWORD(2, 2), &data);
}

Winsock::~Winsock()
{
    if (error_ == 0) {
        WSACleanup();
    }
}

Socket::~Socket() { reset(); }
Socket::Socket(Socket&& other) noexcept : value_(other.release()) {}
Socket& Socket::operator=(Socket&& other) noexcept
{
    if (this != &other) {
        reset(other.release());
    }
    return *this;
}
SOCKET Socket::release()
{
    return std::exchange(value_, INVALID_SOCKET);
}
void Socket::reset(SOCKET value)
{
    if (value_ != INVALID_SOCKET) {
        closesocket(value_);
    }
    value_ = value;
}

std::string systemError(const std::string& action, int code)
{
    return action + " failed (WinSock error " + std::to_string(code) + ").";
}

bool validUsername(const std::string& name)
{
    return !name.empty() && name.size() < MAX_USERNAME &&
           name.find_first_not_of(' ') != std::string::npos &&
           std::none_of(name.begin(), name.end(), [](unsigned char value) { return value < 32 || value == 127; });
}

bool validText(const std::string& message)
{
    return !message.empty() && message.size() < MAX_MSG_LEN && message.find('\0') == std::string::npos;
}

std::vector<std::uint8_t> bytes(const std::string& value)
{
    return {value.begin(), value.end()};
}
std::string text(const std::vector<std::uint8_t>& payload)
{
    return {payload.begin(), payload.end()};
}

std::vector<std::uint8_t> encode(Type type, const std::vector<std::uint8_t>& payload)
{
    std::vector<std::uint8_t> result = {
        'O', 'S', 'C', '1', static_cast<std::uint8_t>(type), 0,
        static_cast<std::uint8_t>(payload.size() >> 8U), static_cast<std::uint8_t>(payload.size())
    };
    result.insert(result.end(), payload.begin(), payload.end());
    return result;
}

ParseResult parse(std::vector<std::uint8_t>& buffer, Frame& frame, std::string& error)
{
    if (buffer.size() < HEADER_SIZE) {
        return ParseResult::Incomplete;
    }
    std::size_t length = 0;
    if (!headerLength(buffer.data(), length, error)) {
        return ParseResult::Invalid;
    }
    if (buffer.size() < HEADER_SIZE + length) {
        return ParseResult::Incomplete;
    }
    frame.type = static_cast<Type>(buffer[4]);
    frame.payload.assign(buffer.begin() + HEADER_SIZE, buffer.begin() + HEADER_SIZE + length);
    buffer.erase(buffer.begin(), buffer.begin() + HEADER_SIZE + length);
    return ParseResult::Complete;
}

ReadResult readFrame(SOCKET socket, Frame& frame, std::string& error, int firstByteTimeoutMs)
{
    std::uint8_t header[HEADER_SIZE]{};
    if (!waitReadable(socket, firstByteTimeoutMs, error)) {
        return ReadResult::Error;
    }
    const int received = recv(socket, reinterpret_cast<char*>(header), 1, 0);
    if (received == 0) {
        return ReadResult::Closed;
    }
    if (received == SOCKET_ERROR) {
        error = systemError("recv", WSAGetLastError());
        return ReadResult::Error;
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(IO_TIMEOUT_MS);
    if (readBytes(socket, header + 1, HEADER_SIZE - 1, deadline, error) != ReadResult::Complete) {
        return ReadResult::Error;
    }
    std::size_t length = 0;
    if (!headerLength(header, length, error)) {
        return ReadResult::Error;
    }
    frame.type = static_cast<Type>(header[4]);
    frame.payload.resize(length);
    return readBytes(socket, frame.payload.data(), length, deadline, error);
}

bool sendFrame(SOCKET socket, Type type, const std::vector<std::uint8_t>& payload, std::string& error)
{
    if (payload.size() > MAX_PAYLOAD) {
        error = "Socket frame exceeds the payload limit.";
        return false;
    }
    const auto packet = encode(type, payload);
    std::size_t offset = 0;
    while (offset < packet.size()) {
        const int sent = send(socket, reinterpret_cast<const char*>(packet.data() + offset),
                              static_cast<int>(packet.size() - offset), 0);
        if (sent <= 0) {
            error = systemError("send", WSAGetLastError());
            return false;
        }
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

bool setBlocking(SOCKET socket, bool blocking, std::string& error)
{
    u_long mode = blocking ? 0 : 1;
    if (ioctlsocket(socket, FIONBIO, &mode) == SOCKET_ERROR) {
        error = systemError("ioctlsocket", WSAGetLastError());
        return false;
    }
    return true;
}

bool configureSocket(SOCKET socket, std::string& error)
{
    const DWORD sendTimeout = 2000;
    const int noDelay = 1;
    if (setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&sendTimeout), sizeof(sendTimeout)) == SOCKET_ERROR ||
        setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay)) == SOCKET_ERROR) {
        error = systemError("setsockopt", WSAGetLastError());
        return false;
    }
    return true;
}

Socket connectSocket(const std::string& host, std::uint16_t port, std::string& error)
{
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* addresses = nullptr;
    const int lookup = getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &addresses);
    if (lookup != 0) {
        error = systemError("getaddrinfo", lookup);
        return Socket{};
    }
    const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> cleanup(addresses, freeaddrinfo);
    const auto deadline = Clock::now() + std::chrono::milliseconds(IO_TIMEOUT_MS);
    for (const addrinfo* address = addresses; address != nullptr; address = address->ai_next) {
        Socket candidate(socket(address->ai_family, address->ai_socktype, address->ai_protocol));
        if (candidate.get() == INVALID_SOCKET) {
            error = systemError("socket", WSAGetLastError());
            continue;
        }
        if (!setBlocking(candidate.get(), false, error)) {
            continue;
        }
        int result = connect(candidate.get(), address->ai_addr, static_cast<int>(address->ai_addrlen));
        if (result == SOCKET_ERROR) {
            const int code = WSAGetLastError();
            if (code != WSAEWOULDBLOCK && code != WSAEINPROGRESS) {
                error = systemError("connect", code);
                continue;
            }
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (remaining <= 0) {
                error = "Timed out connecting to the socket server.";
                break;
            }
            fd_set writable;
            fd_set failures;
            FD_ZERO(&writable);
            FD_ZERO(&failures);
            FD_SET(candidate.get(), &writable);
            FD_SET(candidate.get(), &failures);
            timeval timeout{};
            timeout.tv_sec = static_cast<long>(remaining / 1000);
            timeout.tv_usec = static_cast<long>((remaining % 1000) * 1000);
            result = select(0, nullptr, &writable, &failures, &timeout);
            int connectError = 0;
            int errorSize = sizeof(connectError);
            if (result <= 0 || getsockopt(candidate.get(), SOL_SOCKET, SO_ERROR,
                                          reinterpret_cast<char*>(&connectError), &errorSize) == SOCKET_ERROR || connectError != 0) {
                error = result == 0 ? "Timed out connecting to the socket server."
                                    : systemError("connect", connectError == 0 ? WSAGetLastError() : connectError);
                continue;
            }
        }
        if (setBlocking(candidate.get(), true, error) && configureSocket(candidate.get(), error)) {
            return candidate;
        }
    }
    if (error.empty()) {
        error = "No IPv4 address was available for the socket server.";
    }
    return Socket{};
}

std::vector<std::uint8_t> encodeUsers(const std::vector<std::string>& users)
{
    std::vector<std::uint8_t> payload{static_cast<std::uint8_t>(users.size())};
    for (const auto& user : users) {
        payload.push_back(static_cast<std::uint8_t>(user.size()));
        payload.insert(payload.end(), user.begin(), user.end());
    }
    return payload;
}

bool decodeUsers(const std::vector<std::uint8_t>& payload, std::vector<std::string>& users)
{
    users.clear();
    if (payload.empty() || payload[0] == 0 || payload[0] > MAX_USERS) {
        return false;
    }
    std::size_t offset = 1;
    for (std::uint8_t index = 0; index < payload[0]; ++index) {
        if (offset >= payload.size()) {
            return false;
        }
        const std::size_t length = payload[offset++];
        if (offset + length > payload.size()) {
            return false;
        }
        const std::string name(payload.begin() + offset, payload.begin() + offset + length);
        if (!validUsername(name) || std::find(users.begin(), users.end(), name) != users.end()) {
            return false;
        }
        users.push_back(name);
        offset += length;
    }
    return offset == payload.size();
}

std::vector<std::uint8_t> encodeMessage(const std::string& sender, const std::string& message, std::int64_t timestamp)
{
    std::vector<std::uint8_t> payload;
    const auto value = static_cast<std::uint64_t>(timestamp);
    for (int shift = 56; shift >= 0; shift -= 8) {
        payload.push_back(static_cast<std::uint8_t>(value >> shift));
    }
    payload.push_back(static_cast<std::uint8_t>(sender.size()));
    payload.insert(payload.end(), sender.begin(), sender.end());
    payload.insert(payload.end(), message.begin(), message.end());
    return payload;
}

bool decodeMessage(const std::vector<std::uint8_t>& payload, ChatMessage& message)
{
    if (payload.size() < 10) {
        return false;
    }
    std::uint64_t timestamp = 0;
    for (std::size_t index = 0; index < 8; ++index) {
        timestamp = (timestamp << 8U) | payload[index];
    }
    const std::size_t length = payload[8];
    if (9 + length > payload.size() || timestamp > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return false;
    }
    const std::string sender(payload.begin() + 9, payload.begin() + 9 + length);
    const std::string value(payload.begin() + 9 + length, payload.end());
    if (!validUsername(sender) || !validText(value)) {
        return false;
    }
    message = {};
    std::memcpy(message.sender, sender.data(), sender.size());
    std::memcpy(message.text, value.data(), value.size());
    message.timestamp = static_cast<std::int64_t>(timestamp);
    return true;
}

} // namespace socket_chat
