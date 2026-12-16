#include "SocketBackend.h"
#include "socket_protocol.h"

#include <atomic>
#include <mutex>
#include <system_error>
#include <thread>

struct SocketBackend::Impl {
    explicit Impl(SocketBackend& backend) : owner(backend) {}

    SocketBackend& owner;
    socket_chat::Winsock winsock;
    socket_chat::Socket connection;
    std::mutex operationMutex;
    std::mutex socketMutex;
    std::mutex sendMutex;
    std::thread reader;
    std::atomic<bool> connected{false};
    std::atomic<bool> stopping{false};
    static thread_local Impl* receiving;

    void error(const std::string& message)
    {
        if (owner.onError) {
            owner.onError(message);
        }
    }

    void requestStop()
    {
        stopping = true;
        std::lock_guard<std::mutex> lock(socketMutex);
        if (connection.get() != INVALID_SOCKET) {
            shutdown(connection.get(), SD_BOTH);
        }
    }

    void stopAndJoin()
    {
        requestStop();
        if (reader.joinable()) {
            reader.join();
        }
        std::lock_guard<std::mutex> sendLock(sendMutex);
        std::lock_guard<std::mutex> socketLock(socketMutex);
        connection.reset();
        connected = false;
    }

    void receiveLoop()
    {
        receiving = this;
        SOCKET socket;
        {
            std::lock_guard<std::mutex> lock(socketMutex);
            socket = connection.get();
        }
        while (!stopping) {
            socket_chat::Frame frame;
            std::string failure;
            const auto result = socket_chat::readFrame(socket, frame, failure);
            if (result != socket_chat::ReadResult::Complete) {
                if (!stopping && result == socket_chat::ReadResult::Error) {
                    error(failure);
                }
                break;
            }
            if (stopping) {
                break;
            }
            if (frame.type == socket_chat::Type::Message) {
                ChatMessage message{};
                if (!socket_chat::decodeMessage(frame.payload, message)) {
                    error("The server sent an invalid chat message.");
                    break;
                }
                if (owner.onMessageReceived) {
                    owner.onMessageReceived(message);
                }
            } else if (frame.type == socket_chat::Type::Users) {
                std::vector<std::string> users;
                if (!socket_chat::decodeUsers(frame.payload, users)) {
                    error("The server sent an invalid user list.");
                    break;
                }
                if (owner.onUsersUpdated) {
                    owner.onUsersUpdated(users);
                }
            } else if (frame.type == socket_chat::Type::Error) {
                error(socket_chat::text(frame.payload));
                break;
            } else {
                error("The server sent an unexpected socket frame.");
                break;
            }
        }
        connected = false;
        requestStop();
        if (owner.onDisconnected) {
            owner.onDisconnected();
        }
        receiving = nullptr;
    }
};

thread_local SocketBackend::Impl* SocketBackend::Impl::receiving = nullptr;

SocketBackend::SocketBackend() : impl_(std::make_unique<Impl>(*this)) {}
SocketBackend::~SocketBackend() { disconnect(); }

bool SocketBackend::connectToChat(const std::string& username, const std::string& host, std::uint16_t port)
{
    if (Impl::receiving == impl_.get()) {
        return false;
    }
    std::unique_lock<std::mutex> operation(impl_->operationMutex);
    impl_->stopAndJoin();
    std::string failure;
    if (impl_->winsock.error() != 0) {
        failure = socket_chat::systemError("WSAStartup", impl_->winsock.error());
    } else if (!socket_chat::validUsername(username)) {
        failure = "Username must contain 1 to 31 bytes, with no control characters or all spaces.";
    } else if (host.empty() || host.find('\0') != std::string::npos || port == 0) {
        failure = "Enter a server host and a port from 1 to 65535.";
    }
    if (!failure.empty()) {
        operation.unlock();
        impl_->error(failure);
        return false;
    }
    auto candidate = socket_chat::connectSocket(host, port, failure);
    if (candidate.get() != INVALID_SOCKET &&
        socket_chat::sendFrame(candidate.get(), socket_chat::Type::Hello, socket_chat::bytes(username), failure)) {
        socket_chat::Frame response;
        if (socket_chat::readFrame(candidate.get(), response, failure, socket_chat::IO_TIMEOUT_MS) == socket_chat::ReadResult::Complete) {
            if (response.type == socket_chat::Type::Welcome && response.payload.empty()) {
                {
                    std::lock_guard<std::mutex> lock(impl_->socketMutex);
                    impl_->connection = std::move(candidate);
                }
                impl_->stopping = false;
                impl_->connected = true;
                try {
                    impl_->reader = std::thread(&Impl::receiveLoop, impl_.get());
                    return true;
                } catch (const std::system_error& exception) {
                    impl_->stopAndJoin();
                    failure = std::string("Could not start the socket receiver. ") + exception.what();
                }
            } else {
                failure = response.type == socket_chat::Type::Error ? socket_chat::text(response.payload)
                                                                   : "The server rejected the socket handshake.";
            }
        }
    }
    if (failure.empty()) {
        failure = "The server closed the socket handshake.";
    }
    operation.unlock();
    impl_->error(failure);
    return false;
}

void SocketBackend::sendMessage(const std::string& text)
{
    std::string failure;
    if (!socket_chat::validText(text)) {
        impl_->error("Message must contain 1 to 255 bytes and no NUL characters.");
        return;
    }
    {
        std::lock_guard<std::mutex> sendLock(impl_->sendMutex);
        SOCKET socket;
        {
            std::lock_guard<std::mutex> lock(impl_->socketMutex);
            socket = impl_->connection.get();
        }
        if (!impl_->connected || impl_->stopping || socket == INVALID_SOCKET) {
            failure = "Not connected to the Socket chat.";
        } else if (!socket_chat::sendFrame(socket, socket_chat::Type::Say, socket_chat::bytes(text), failure)) {
            impl_->requestStop();
        }
    }
    if (!failure.empty()) {
        impl_->error(failure);
    }
}

void SocketBackend::disconnect()
{
    if (Impl::receiving == impl_.get()) {
        impl_->requestStop();
        return;
    }
    std::lock_guard<std::mutex> operation(impl_->operationMutex);
    impl_->stopAndJoin();
}
