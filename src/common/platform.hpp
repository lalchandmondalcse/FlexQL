#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace flexql {

bool initialize_sockets(std::string &error);
void cleanup_sockets();
void close_socket(SocketHandle socket_handle);
bool send_frame(SocketHandle socket_handle, const std::string &payload, std::string &error);
bool recv_frame(SocketHandle socket_handle, std::string &payload, std::string &error);
std::string last_socket_error();

}  // namespace flexql
