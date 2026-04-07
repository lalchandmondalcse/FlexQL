#include "platform.hpp"

#include <cstring>

namespace flexql {

namespace {

bool send_all(SocketHandle socket_handle, const char *data, std::size_t size, std::string &error) {
    std::size_t sent = 0;
    while (sent < size) {
        const int chunk = send(socket_handle, data + sent, static_cast<int>(size - sent), 0);
        if (chunk <= 0) {
            error = "send failed: " + last_socket_error();
            return false;
        }
        sent += static_cast<std::size_t>(chunk);
    }
    return true;
}

bool recv_all(SocketHandle socket_handle, char *data, std::size_t size, std::string &error) {
    std::size_t received = 0;
    while (received < size) {
        const int chunk = recv(socket_handle, data + received, static_cast<int>(size - received), 0);
        if (chunk <= 0) {
            error = "recv failed: " + last_socket_error();
            return false;
        }
        received += static_cast<std::size_t>(chunk);
    }
    return true;
}

}  // namespace

bool initialize_sockets(std::string &error) {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        error = "WSAStartup failed";
        return false;
    }
#else
    (void) error;
#endif
    return true;
}

void cleanup_sockets() {
#ifdef _WIN32
    WSACleanup();
#endif
}

void close_socket(SocketHandle socket_handle) {
    if (socket_handle == kInvalidSocket) {
        return;
    }
#ifdef _WIN32
    closesocket(socket_handle);
#else
    close(socket_handle);
#endif
}

std::string last_socket_error() {
#ifdef _WIN32
    return "socket error code " + std::to_string(WSAGetLastError());
#else
    return std::strerror(errno);
#endif
}

bool send_frame(SocketHandle socket_handle, const std::string &payload, std::string &error) {
    const std::uint32_t size = htonl(static_cast<std::uint32_t>(payload.size()));
    if (!send_all(socket_handle, reinterpret_cast<const char *>(&size), sizeof(size), error)) {
        return false;
    }
    return send_all(socket_handle, payload.data(), payload.size(), error);
}

bool recv_frame(SocketHandle socket_handle, std::string &payload, std::string &error) {
    std::uint32_t network_size = 0;
    if (!recv_all(socket_handle, reinterpret_cast<char *>(&network_size), sizeof(network_size), error)) {
        return false;
    }
    const auto size = ntohl(network_size);
    payload.assign(size, '\0');
    return size == 0 || recv_all(socket_handle, payload.data(), payload.size(), error);
}

}  // namespace flexql
