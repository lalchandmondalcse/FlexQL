#include "../src/storage/database.hpp"

#include <filesystem>
#include <iostream>

int main() {
    flexql::DatabaseEngine engine(std::filesystem::current_path() / "test_data");
    std::string error;
    if (!engine.initialize(error)) {
        std::cerr << error << "\n";
        return 1;
    }

    const auto create_result = engine.execute(
        "CREATE TABLE STUDENT (ID INT PRIMARY KEY, FIRST_NAME VARCHAR NOT NULL, LAST_NAME VARCHAR NOT NULL, EMAIL VARCHAR NOT NULL);"
    );
    if (!create_result.ok && create_result.message.find("already exists") == std::string::npos) {
        std::cerr << create_result.message << "\n";
        return 1;
    }

    const auto insert_one = engine.execute("INSERT INTO STUDENT VALUES (1, 'John', 'Doe', 'john@gmail.com') TTL 3600;");
    if (!insert_one.ok && insert_one.message.find("duplicate primary key") == std::string::npos) {
        std::cerr << insert_one.message << "\n";
        return 1;
    }

    const auto insert_two = engine.execute("INSERT INTO STUDENT VALUES (2, 'Alice', 'Smith', 'alice@gmail.com') TTL 3600;");
    if (!insert_two.ok && insert_two.message.find("duplicate primary key") == std::string::npos) {
        std::cerr << insert_two.message << "\n";
        return 1;
    }

    const auto select_result = engine.execute("SELECT * FROM STUDENT;");
    if (!select_result.ok || select_result.result.rows.size() < 2) {
        std::cerr << "select test failed\n";
        return 1;
    }

    std::cout << "smoke test passed\n";
    return 0;
}
