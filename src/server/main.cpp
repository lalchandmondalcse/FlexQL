#include "../common/platform.hpp"
#include "../storage/database.hpp"

#include <filesystem>
#include <iostream>
#include <thread>

namespace {

void handle_client(SocketHandle client_socket, flexql::DatabaseEngine &engine) {
    while (true) {
        std::string payload;
        std::string error;
        if (!flexql::recv_frame(client_socket, payload, error)) {
            break;
        }
        const auto result = engine.execute(payload);
        if (!flexql::send_frame(client_socket, flexql::serialize_response(result), error)) {
            break;
        }
    }
    flexql::close_socket(client_socket);
}

SocketHandle create_server_socket(int port, std::string &error) {
    SocketHandle listen_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_socket == kInvalidSocket) {
        error = "failed to create socket";
        return kInvalidSocket;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<u_short>(port));
    const int opt = 1;
    setsockopt(listen_socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&opt), sizeof(opt));

    if (bind(listen_socket, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
        error = "bind failed: " + flexql::last_socket_error();
        flexql::close_socket(listen_socket);
        return kInvalidSocket;
    }
    if (listen(listen_socket, SOMAXCONN) != 0) {
        error = "listen failed: " + flexql::last_socket_error();
        flexql::close_socket(listen_socket);
        return kInvalidSocket;
    }
    return listen_socket;
}

}  // namespace

int main(int argc, char **argv) {
    const int port = argc > 1 ? std::stoi(argv[1]) : 9000;
    const std::filesystem::path data_root = argc > 2 ? argv[2] : (std::filesystem::current_path() / "data");

    std::string error;
    if (!flexql::initialize_sockets(error)) {
        std::cerr << error << "\n";
        return 1;
    }

    flexql::DatabaseEngine engine(data_root);
    if (!engine.initialize(error)) {
        std::cerr << error << "\n";
        return 1;
    }

    SocketHandle listen_socket = create_server_socket(port, error);
    if (listen_socket == kInvalidSocket) {
        std::cerr << error << "\n";
        return 1;
    }

    std::cout << "FlexQL server listening on port " << port << "\n";
    while (true) {
        sockaddr_in client_address{};
        int client_len = sizeof(client_address);
        SocketHandle client_socket = accept(listen_socket, reinterpret_cast<sockaddr *>(&client_address), &client_len);
        if (client_socket == kInvalidSocket) {
            std::cerr << "accept failed: " << flexql::last_socket_error() << "\n";
            continue;
        }
        std::thread(handle_client, client_socket, std::ref(engine)).detach();
    }

    flexql::close_socket(listen_socket);
    flexql::cleanup_sockets();
    return 0;
}
