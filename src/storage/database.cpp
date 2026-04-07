#include "database.hpp"

#include "../utils/string_utils.hpp"

#include <chrono>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace flexql {

namespace {

std::int64_t now_epoch() {
    return static_cast<std::int64_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
}

std::string normalize_identifier(const std::string &value) {
    return to_upper(trim(value));
}

std::string qualify(const std::string &table_name, const std::string &column_name) {
    return normalize_identifier(table_name) + "." + normalize_identifier(column_name);
}

std::string strip_quotes(std::string value) {
    value = trim(value);
    if (value.size() >= 2 && value.front() == '\'' && value.back() == '\'') {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

bool compare_values(const std::string &lhs, const std::string &op, const std::string &rhs) {
    if (op == "=") return lhs == rhs;
    if (op == "!=") return lhs != rhs;
    if (op == "<") return lhs < rhs;
    if (op == ">") return lhs > rhs;
    if (op == "<=") return lhs <= rhs;
    if (op == ">=") return lhs >= rhs;
    return false;
}

}  // namespace

DatabaseEngine::DatabaseEngine(fs::path data_root)
    : data_root_(std::move(data_root)),
      tables_root_(data_root_ / "tables"),
      indexes_root_(data_root_ / "indexes"),
      cache_(128) {}

bool DatabaseEngine::initialize(std::string &error) {
    fs::create_directories(tables_root_);
    fs::create_directories(indexes_root_);
    return load_existing_tables(error);
}

fs::path DatabaseEngine::schema_path_for(const std::string &table_name) const {
    return tables_root_ / (normalize_identifier(table_name) + ".schema");
}

fs::path DatabaseEngine::rows_path_for(const std::string &table_name) const {
    return tables_root_ / (normalize_identifier(table_name) + ".rows");
}

fs::path DatabaseEngine::index_path_for(const std::string &table_name) const {
    return indexes_root_ / (normalize_identifier(table_name) + ".idx");
}

bool DatabaseEngine::load_existing_tables(std::string &error) {
    for (const auto &entry : fs::directory_iterator(tables_root_)) {
        if (entry.path().extension() == ".schema" && !load_table(entry.path(), error)) {
            return false;
        }
    }
    return true;
}

bool DatabaseEngine::load_table(const fs::path &schema_path, std::string &error) {
    std::ifstream schema_file(schema_path);
    if (!schema_file) {
        error = "failed to open schema: " + schema_path.string();
        return false;
    }

    Table table;
    table.name = schema_path.stem().string();
    std::string line;
    while (std::getline(schema_file, line)) {
        if (trim(line).empty()) {
            continue;
        }
        const auto parts = split_escaped(line, '|');
        if (parts.size() != 4) {
            error = "invalid schema line for " + table.name;
            return false;
        }
        const auto type = parse_data_type(parts[1]);
        if (!type) {
            error = "invalid data type in schema for " + table.name;
            return false;
        }
        table.columns.push_back(ColumnDef{parts[0], *type, parts[2] == "1", parts[3] == "1"});
    }

    std::ifstream rows_file(rows_path_for(table.name));
    while (std::getline(rows_file, line)) {
        if (trim(line).empty()) {
            continue;
        }
        const auto parts = split_escaped(line, '|');
        if (parts.size() != table.columns.size() + 1) {
            error = "invalid row shape for " + table.name;
            return false;
        }
        Row row;
        const auto expires = parse_integer(parts[0]);
        if (!expires) {
            error = "invalid expiration value in " + table.name;
            return false;
        }
        row.expires_at = *expires;
        row.values.assign(parts.begin() + 1, parts.end());
        table.rows.push_back(row);
    }

    for (std::size_t column_index = 0; column_index < table.columns.size(); ++column_index) {
        if (!table.columns[column_index].primary_key) {
            continue;
        }
        for (std::size_t row_index = 0; row_index < table.rows.size(); ++row_index) {
            if (row_is_visible(table.rows[row_index])) {
                table.primary_index[table.rows[row_index].values[column_index]] = row_index;
            }
        }
        break;
    }

    std::unique_lock<std::shared_mutex> lock(catalog_mutex_);
    tables_[normalize_identifier(table.name)] = std::make_shared<Table>(std::move(table));
    return true;
}

bool DatabaseEngine::persist_schema(const Table &table, std::string &error) const {
    std::ofstream file(schema_path_for(table.name), std::ios::trunc);
    if (!file) {
        error = "failed to write schema for " + table.name;
        return false;
    }
    for (const auto &column : table.columns) {
        file << escape_field(column.name) << '|'
             << data_type_to_string(column.type) << '|'
             << (column.primary_key ? "1" : "0") << '|'
             << (column.not_null ? "1" : "0") << '\n';
    }
    return true;
}

bool DatabaseEngine::persist_rows(const Table &table, std::string &error) const {
    std::ofstream file(rows_path_for(table.name), std::ios::trunc);
    if (!file) {
        error = "failed to write rows for " + table.name;
        return false;
    }
    for (const auto &row : table.rows) {
        file << row.expires_at;
        for (const auto &value : row.values) {
            file << '|' << escape_field(value);
        }
        file << '\n';
    }
    return true;
}

bool DatabaseEngine::persist_index(const Table &table, std::string &error) const {
    std::ofstream file(index_path_for(table.name), std::ios::trunc);
    if (!file) {
        error = "failed to write index for " + table.name;
        return false;
    }
    for (const auto &[key, row_index] : table.primary_index) {
        file << escape_field(key) << '|' << row_index << '\n';
    }
    return true;
}

bool DatabaseEngine::validate_value(const ColumnDef &column, const std::string &value, std::string &normalized, std::string &error) const {
    const auto trimmed = trim(value);
    if (trimmed.empty()) {
        if (column.not_null) {
            error = "column " + column.name + " cannot be null";
            return false;
        }
        normalized.clear();
        return true;
    }

    switch (column.type) {
        case DataType::Int: {
            const auto parsed = parse_integer(trimmed);
            if (!parsed) {
                error = "invalid INT value for column " + column.name;
                return false;
            }
            normalized = std::to_string(*parsed);
            return true;
        }
        case DataType::Decimal: {
            const auto parsed = parse_decimal(trimmed);
            if (!parsed) {
                error = "invalid DECIMAL value for column " + column.name;
                return false;
            }
            std::ostringstream stream;
            stream << *parsed;
            normalized = stream.str();
            return true;
        }
        case DataType::Varchar:
            normalized = trimmed;
            return true;
        case DataType::Datetime: {
            const auto parsed = parse_datetime_to_epoch(trimmed);
            if (!parsed) {
                error = "invalid DATETIME for column " + column.name;
                return false;
            }
            normalized = epoch_to_datetime(*parsed);
            return true;
        }
    }
    error = "unsupported type";
    return false;
}

bool DatabaseEngine::row_is_visible(const Row &row) const {
    return row.expires_at >= now_epoch();
}

std::optional<std::size_t> DatabaseEngine::resolve_column_index(const Table &table, const std::string &column_name) const {
    const auto normalized = normalize_identifier(column_name);
    for (std::size_t i = 0; i < table.columns.size(); ++i) {
        if (normalize_identifier(table.columns[i].name) == normalized) {
            return i;
        }
    }
    return std::nullopt;
}

ExecutionResult DatabaseEngine::execute(const std::string &sql) {
    std::string error;
    const auto statement = parse_sql(sql, error);
    if (!statement) {
        return {false, error, {}};
    }
    if (std::holds_alternative<CreateTableStatement>(*statement)) {
        return execute_create(std::get<CreateTableStatement>(*statement));
    }
    if (std::holds_alternative<InsertStatement>(*statement)) {
        return execute_insert(std::get<InsertStatement>(*statement));
    }
    return execute_select(std::get<SelectStatement>(*statement));
}

ExecutionResult DatabaseEngine::execute_create(const CreateTableStatement &statement) {
    const auto key = normalize_identifier(statement.table_name);
    {
        std::shared_lock<std::shared_mutex> read_lock(catalog_mutex_);
        if (tables_.count(key) != 0) {
            return {false, "table already exists: " + statement.table_name, {}};
        }
    }

    Table table;
    table.name = key;
    table.columns = statement.columns;

    std::unique_lock<std::shared_mutex> write_lock(catalog_mutex_);
    tables_[key] = std::make_shared<Table>(table);
    write_lock.unlock();

    std::string error;
    if (!persist_schema(table, error) || !persist_rows(table, error) || !persist_index(table, error)) {
        return {false, error, {}};
    }
    cache_.invalidate_table(key);
    return {true, "table created", {}};
}

ExecutionResult DatabaseEngine::execute_insert(const InsertStatement &statement) {
    const auto key = normalize_identifier(statement.table_name);
    std::shared_lock<std::shared_mutex> catalog_lock(catalog_mutex_);
    const auto table_it = tables_.find(key);
    if (table_it == tables_.end()) {
        return {false, "unknown table: " + statement.table_name, {}};
    }
    auto &table = *table_it->second;
    std::unique_lock<std::shared_mutex> table_lock(table.mutex);

    if (statement.values.size() != table.columns.size()) {
        return {false, "column count mismatch for INSERT", {}};
    }

    Row row;
    row.expires_at = statement.expires_at.value_or(std::numeric_limits<std::int64_t>::max());
    for (std::size_t i = 0; i < table.columns.size(); ++i) {
        std::string normalized;
        std::string error;
        if (!validate_value(table.columns[i], statement.values[i], normalized, error)) {
            return {false, error, {}};
        }
        row.values.push_back(normalized);
    }

    for (std::size_t i = 0; i < table.columns.size(); ++i) {
        if (!table.columns[i].primary_key) {
            continue;
        }
        if (table.primary_index.count(row.values[i]) != 0) {
            return {false, "duplicate primary key value: " + row.values[i], {}};
        }
        table.primary_index[row.values[i]] = table.rows.size();
        break;
    }

    table.rows.push_back(row);
    std::string error;
    if (!persist_rows(table, error) || !persist_index(table, error)) {
        return {false, error, {}};
    }
    cache_.invalidate_table(key);
    return {true, "row inserted", {}};
}

ExecutionResult DatabaseEngine::execute_select(const SelectStatement &statement) {
    const auto cache_key = to_upper(trim(
        statement.table_name + "|" + join_escaped(statement.columns, ',') + "|" +
        (statement.join ? statement.join->table_name : "") + "|" +
        (statement.where ? statement.where->lhs + statement.where->op + statement.where->rhs : "")
    ));
    if (const auto cached = cache_.get(cache_key)) {
        return {true, "query executed successfully (cache hit)", {cached->columns, cached->rows}};
    }

    const auto left_key = normalize_identifier(statement.table_name);
    std::shared_lock<std::shared_mutex> catalog_lock(catalog_mutex_);
    const auto left_it = tables_.find(left_key);
    if (left_it == tables_.end()) {
        return {false, "unknown table: " + statement.table_name, {}};
    }
    auto &left_table = *left_it->second;
    std::shared_lock<std::shared_mutex> left_lock(left_table.mutex);

    QueryResult result;
    if (statement.join) {
        const auto right_key = normalize_identifier(statement.join->table_name);
        const auto right_it = tables_.find(right_key);
        if (right_it == tables_.end()) {
            return {false, "unknown join table: " + statement.join->table_name, {}};
        }
        auto &right_table = *right_it->second;
        std::shared_lock<std::shared_mutex> right_lock(right_table.mutex);

        const auto left_join_idx = resolve_column_index(left_table, statement.join->left_column.substr(statement.join->left_column.find('.') + 1));
        const auto right_join_idx = resolve_column_index(right_table, statement.join->right_column.substr(statement.join->right_column.find('.') + 1));
        if (!left_join_idx || !right_join_idx) {
            return {false, "invalid join columns", {}};
        }

        if (statement.columns.size() == 1 && trim(statement.columns[0]) == "*") {
            for (const auto &column : left_table.columns) result.columns.push_back(qualify(left_table.name, column.name));
            for (const auto &column : right_table.columns) result.columns.push_back(qualify(right_table.name, column.name));
        } else {
            for (const auto &column : statement.columns) result.columns.push_back(normalize_identifier(column));
        }

        for (const auto &left_row : left_table.rows) {
            if (!row_is_visible(left_row)) {
                continue;
            }
            const auto &join_value = left_row.values[*left_join_idx];
            auto emit_joined = [&](const Row &right_row) {
                if (!row_is_visible(right_row)) {
                    return;
                }
                if (statement.where) {
                    const auto lhs_name = normalize_identifier(statement.where->lhs);
                    std::string lhs_value;
                    if (lhs_name.find(normalize_identifier(left_table.name) + ".") == 0) {
                        const auto idx = resolve_column_index(left_table, lhs_name.substr(lhs_name.find('.') + 1));
                        lhs_value = left_row.values[*idx];
                    } else {
                        const auto idx = resolve_column_index(right_table, lhs_name.substr(lhs_name.find('.') + 1));
                        lhs_value = right_row.values[*idx];
                    }
                    if (!compare_values(lhs_value, statement.where->op, strip_quotes(statement.where->rhs))) {
                        return;
                    }
                }

                std::vector<std::string> projected;
                if (statement.columns.size() == 1 && trim(statement.columns[0]) == "*") {
                    projected = left_row.values;
                    projected.insert(projected.end(), right_row.values.begin(), right_row.values.end());
                } else {
                    for (const auto &column : statement.columns) {
                        const auto normalized = normalize_identifier(column);
                        if (normalized.find(normalize_identifier(left_table.name) + ".") == 0) {
                            const auto idx = resolve_column_index(left_table, normalized.substr(normalized.find('.') + 1));
                            projected.push_back(left_row.values[*idx]);
                        } else {
                            const auto idx = resolve_column_index(right_table, normalized.substr(normalized.find('.') + 1));
                            projected.push_back(right_row.values[*idx]);
                        }
                    }
                }
                result.rows.push_back(projected);
            };

            if (right_table.columns[*right_join_idx].primary_key) {
                const auto index_it = right_table.primary_index.find(join_value);
                if (index_it != right_table.primary_index.end()) {
                    emit_joined(right_table.rows[index_it->second]);
                }
            } else {
                for (const auto &right_row : right_table.rows) {
                    if (right_row.values[*right_join_idx] == join_value) {
                        emit_joined(right_row);
                    }
                }
            }
        }
    } else {
        std::vector<std::size_t> selected_indices;
        if (statement.columns.size() == 1 && trim(statement.columns[0]) == "*") {
            for (std::size_t i = 0; i < left_table.columns.size(); ++i) {
                selected_indices.push_back(i);
                result.columns.push_back(normalize_identifier(left_table.columns[i].name));
            }
        } else {
            for (const auto &column : statement.columns) {
                const auto idx = resolve_column_index(left_table, column);
                if (!idx) {
                    return {false, "unknown column in SELECT: " + column, {}};
                }
                selected_indices.push_back(*idx);
                result.columns.push_back(normalize_identifier(left_table.columns[*idx].name));
            }
        }

        std::vector<const Row *> candidates;
        if (statement.where) {
            const auto where_idx = resolve_column_index(left_table, statement.where->lhs);
            if (!where_idx) {
                return {false, "unknown column in WHERE: " + statement.where->lhs, {}};
            }
            const auto rhs = strip_quotes(statement.where->rhs);
            if (left_table.columns[*where_idx].primary_key && statement.where->op == "=") {
                const auto index_it = left_table.primary_index.find(rhs);
                if (index_it != left_table.primary_index.end()) {
                    candidates.push_back(&left_table.rows[index_it->second]);
                }
            } else {
                for (const auto &row : left_table.rows) {
                    if (row_is_visible(row) && compare_values(row.values[*where_idx], statement.where->op, rhs)) {
                        candidates.push_back(&row);
                    }
                }
            }
        } else {
            for (const auto &row : left_table.rows) {
                if (row_is_visible(row)) {
                    candidates.push_back(&row);
                }
            }
        }

        for (const auto *row : candidates) {
            if (!row_is_visible(*row)) {
                continue;
            }
            std::vector<std::string> projected;
            for (const auto index : selected_indices) {
                projected.push_back(row->values[index]);
            }
            result.rows.push_back(projected);
        }
    }

    cache_.put(cache_key, QueryCache::Entry{result.columns, result.rows});
    return {true, "query executed successfully", result};
}

std::string serialize_response(const ExecutionResult &result) {
    std::ostringstream stream;
    if (!result.ok) {
        stream << "ERROR\n" << escape_field(result.message) << '\n';
        return stream.str();
    }
    stream << "OK\n";
    stream << escape_field(result.message) << '\n';
    stream << join_escaped(result.result.columns, '\t') << '\n';
    stream << result.result.rows.size() << '\n';
    for (const auto &row : result.result.rows) {
        stream << join_escaped(row, '\t') << '\n';
    }
    return stream.str();
}

ExecutionResult deserialize_response(const std::string &payload) {
    std::istringstream stream(payload);
    std::string status;
    std::getline(stream, status);
    std::string message;
    std::getline(stream, message);
    message = unescape_field(message);
    if (status != "OK") {
        return {false, message, {}};
    }

    ExecutionResult result;
    result.ok = true;
    result.message = message;
    std::string columns_line;
    std::getline(stream, columns_line);
    if (!columns_line.empty()) {
        result.result.columns = split_escaped(columns_line, '\t');
    }
    std::string row_count_line;
    std::getline(stream, row_count_line);
    const auto row_count = parse_integer(row_count_line).value_or(0);
    for (std::int64_t i = 0; i < row_count; ++i) {
        std::string row_line;
        std::getline(stream, row_line);
        result.result.rows.push_back(row_line.empty() ? std::vector<std::string>{} : split_escaped(row_line, '\t'));
    }
    return result;
}

}  // namespace flexql
