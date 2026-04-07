#include "../../include/flexql.h"

#include <iostream>
#include <string>

namespace {

int print_callback(void *, int column_count, char **values, char **column_names) {
    for (int i = 0; i < column_count; ++i) {
        std::cout << column_names[i] << " = " << (values[i] ? values[i] : "NULL");
        if (i + 1 < column_count) {
            std::cout << "  ";
        }
    }
    std::cout << "\n";
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    const int port = argc > 2 ? std::stoi(argv[2]) : 9000;

    FlexQL *db = nullptr;
    if (flexql_open(host, port, &db) != FLEXQL_OK) {
        std::cerr << "Unable to connect to FlexQL server on " << host << ":" << port << "\n";
        return 1;
    }

    std::cout << "Connected to FlexQL server\n";
    std::string line;
    while (true) {
        std::cout << "flexql> ";
        if (!std::getline(std::cin, line)) {
            break;
        }
        if (line == ".exit" || line == "exit" || line == "quit") {
            break;
        }
        char *errmsg = nullptr;
        if (flexql_exec(db, line.c_str(), print_callback, nullptr, &errmsg) != FLEXQL_OK) {
            std::cerr << "SQL error: " << (errmsg ? errmsg : "unknown error") << "\n";
            flexql_free(errmsg);
            continue;
        }
        std::cout << "Query executed successfully\n";
    }

    flexql_close(db);
    std::cout << "Connection closed\n";
    return 0;
}
