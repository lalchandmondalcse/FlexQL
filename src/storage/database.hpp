#pragma once

#include "../cache/lru_cache.hpp"
#include "../parser/sql_parser.hpp"

#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace flexql {

struct QueryResult {
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

struct ExecutionResult {
    bool ok = false;
    std::string message;
    QueryResult result;
};

class DatabaseEngine {
  public:
    explicit DatabaseEngine(std::filesystem::path data_root);
    bool initialize(std::string &error);
    ExecutionResult execute(const std::string &sql);

  private:
    struct Row {
        std::vector<std::string> values;
        std::int64_t expires_at = std::numeric_limits<std::int64_t>::max();
    };

    struct Table {
        std::string name;
        std::vector<ColumnDef> columns;
        std::vector<Row> rows;
        std::unordered_map<std::string, std::size_t> primary_index;
        std::shared_mutex mutex;

        Table() = default;
        Table(const Table &other)
            : name(other.name), columns(other.columns), rows(other.rows), primary_index(other.primary_index) {}
        Table &operator=(const Table &other) {
            if (this != &other) {
                name = other.name;
                columns = other.columns;
                rows = other.rows;
                primary_index = other.primary_index;
            }
            return *this;
        }
        Table(Table &&other) noexcept
            : name(std::move(other.name)),
              columns(std::move(other.columns)),
              rows(std::move(other.rows)),
              primary_index(std::move(other.primary_index)) {}
        Table &operator=(Table &&other) noexcept {
            if (this != &other) {
                name = std::move(other.name);
                columns = std::move(other.columns);
                rows = std::move(other.rows);
                primary_index = std::move(other.primary_index);
            }
            return *this;
        }
    };

    std::filesystem::path data_root_;
    std::filesystem::path tables_root_;
    std::filesystem::path indexes_root_;
    std::unordered_map<std::string, std::shared_ptr<Table>> tables_;
    std::shared_mutex catalog_mutex_;
    QueryCache cache_;

    std::filesystem::path schema_path_for(const std::string &table_name) const;
    std::filesystem::path rows_path_for(const std::string &table_name) const;
    std::filesystem::path index_path_for(const std::string &table_name) const;
    bool load_existing_tables(std::string &error);
    bool load_table(const std::filesystem::path &schema_path, std::string &error);
    bool persist_schema(const Table &table, std::string &error) const;
    bool persist_rows(const Table &table, std::string &error) const;
    bool persist_index(const Table &table, std::string &error) const;
    bool validate_value(const ColumnDef &column, const std::string &value, std::string &normalized, std::string &error) const;
    bool row_is_visible(const Row &row) const;
    std::optional<std::size_t> resolve_column_index(const Table &table, const std::string &column_name) const;
    ExecutionResult execute_create(const CreateTableStatement &statement);
    ExecutionResult execute_insert(const InsertStatement &statement);
    ExecutionResult execute_select(const SelectStatement &statement);
};

std::string serialize_response(const ExecutionResult &result);
ExecutionResult deserialize_response(const std::string &payload);

}  // namespace flexql
