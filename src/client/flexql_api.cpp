#include "../../include/flexql.h"

#include "../common/platform.hpp"
#include "../storage/database.hpp"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct FlexQL {
    SocketHandle socket_handle = kInvalidSocket;
};

namespace {

SocketHandle connect_socket(const char *host, int port, std::string &error) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo *result = nullptr;
    if (getaddrinfo(host, std::to_string(port).c_str(), &hints, &result) != 0) {
        error = "getaddrinfo failed";
        return kInvalidSocket;
    }

    SocketHandle socket_handle = kInvalidSocket;
    for (auto *it = result; it != nullptr; it = it->ai_next) {
        socket_handle = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (socket_handle == kInvalidSocket) {
            continue;
        }
        if (connect(socket_handle, it->ai_addr, static_cast<int>(it->ai_addrlen)) == 0) {
            break;
        }
        flexql::close_socket(socket_handle);
        socket_handle = kInvalidSocket;
    }

    freeaddrinfo(result);
    if (socket_handle == kInvalidSocket) {
        error = "connect failed";
    }
    return socket_handle;
}

char *duplicate_string(const std::string &value) {
    auto *ptr = static_cast<char *>(std::malloc(value.size() + 1));
    if (!ptr) {
        return nullptr;
    }
    std::memcpy(ptr, value.c_str(), value.size() + 1);
    return ptr;
}

}  // namespace

extern "C" int flexql_open(const char *host, int port, FlexQL **db) {
    if (!host || !db) {
        return FLEXQL_ERROR;
    }
    std::string error;
    if (!flexql::initialize_sockets(error)) {
        return FLEXQL_ERROR;
    }
    SocketHandle socket_handle = connect_socket(host, port, error);
    if (socket_handle == kInvalidSocket) {
        flexql::cleanup_sockets();
        return FLEXQL_ERROR;
    }
    *db = new FlexQL{socket_handle};
    return FLEXQL_OK;
}

extern "C" int flexql_close(FlexQL *db) {
    if (!db) {
        return FLEXQL_ERROR;
    }
    flexql::close_socket(db->socket_handle);
    delete db;
    flexql::cleanup_sockets();
    return FLEXQL_OK;
}

extern "C" int flexql_exec(
    FlexQL *db,
    const char *sql,
    int (*callback)(void *, int, char **, char **),
    void *arg,
    char **errmsg
) {
    if (!db || !sql) {
        if (errmsg) {
            *errmsg = duplicate_string("invalid database handle or SQL");
        }
        return FLEXQL_ERROR;
    }

    std::string error;
    if (!flexql::send_frame(db->socket_handle, sql, error)) {
        if (errmsg) {
            *errmsg = duplicate_string(error);
        }
        return FLEXQL_ERROR;
    }

    std::string payload;
    if (!flexql::recv_frame(db->socket_handle, payload, error)) {
        if (errmsg) {
            *errmsg = duplicate_string(error);
        }
        return FLEXQL_ERROR;
    }

    const auto response = flexql::deserialize_response(payload);
    if (!response.ok) {
        if (errmsg) {
            *errmsg = duplicate_string(response.message);
        }
        return FLEXQL_ERROR;
    }

    if (callback) {
        std::vector<char *> column_names;
        for (const auto &column : response.result.columns) {
            column_names.push_back(const_cast<char *>(column.c_str()));
        }
        for (const auto &row : response.result.rows) {
            std::vector<char *> values;
            for (const auto &value : row) {
                values.push_back(const_cast<char *>(value.c_str()));
            }
            if (callback(arg, static_cast<int>(values.size()), values.data(), column_names.data()) != 0) {
                break;
            }
        }
    }

    if (errmsg) {
        *errmsg = nullptr;
    }
    return FLEXQL_OK;
}

extern "C" void flexql_free(void *ptr) {
    std::free(ptr);
}
