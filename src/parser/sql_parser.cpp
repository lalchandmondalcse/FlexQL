#include "sql_parser.hpp"

#include "../utils/string_utils.hpp"

#include <chrono>
#include <sstream>

namespace flexql {

namespace {

std::string strip_quotes(std::string value) {
    value = trim(value);
    if (value.size() >= 2 && value.front() == '\'' && value.back() == '\'') {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

std::optional<Condition> parse_condition_text(const std::string &text) {
    static const std::vector<std::string> ops = {"<=", ">=", "!=", "=", "<", ">"};
    for (const auto &op : ops) {
        const auto pos = text.find(op);
        if (pos == std::string::npos) {
            continue;
        }
        Condition condition;
        condition.lhs = trim(text.substr(0, pos));
        condition.op = op;
        condition.rhs = trim(text.substr(pos + op.size()));
        condition.rhs_is_column = condition.rhs.find('.') != std::string::npos &&
                                  condition.rhs.find('\'') == std::string::npos;
        if (!condition.lhs.empty() && !condition.rhs.empty()) {
            return condition;
        }
    }
    return std::nullopt;
}

}  // namespace

std::optional<DataType> parse_data_type(const std::string &value) {
    const auto normalized = to_upper(trim(value));
    if (normalized == "INT") return DataType::Int;
    if (normalized == "DECIMAL") return DataType::Decimal;
    if (normalized == "VARCHAR" || normalized == "TEXT") return DataType::Varchar;
    if (normalized == "DATETIME") return DataType::Datetime;
    return std::nullopt;
}

std::string data_type_to_string(DataType value) {
    switch (value) {
        case DataType::Int: return "INT";
        case DataType::Decimal: return "DECIMAL";
        case DataType::Varchar: return "VARCHAR";
        case DataType::Datetime: return "DATETIME";
    }
    return "VARCHAR";
}

std::optional<Statement> parse_sql(const std::string &sql, std::string &error) {
    std::string cleaned = trim(sql);
    if (!cleaned.empty() && cleaned.back() == ';') {
        cleaned.pop_back();
    }
    const auto upper = to_upper(cleaned);

    if (starts_with_icase(cleaned, "CREATE TABLE")) {
        const auto open_paren = cleaned.find('(');
        const auto close_paren = cleaned.rfind(')');
        if (open_paren == std::string::npos || close_paren == std::string::npos || close_paren <= open_paren) {
            error = "invalid CREATE TABLE syntax";
            return std::nullopt;
        }
        CreateTableStatement stmt;
        stmt.table_name = trim(cleaned.substr(std::string("CREATE TABLE").size(), open_paren - std::string("CREATE TABLE").size()));
        for (const auto &spec : split_csv_like(cleaned.substr(open_paren + 1, close_paren - open_paren - 1))) {
            std::istringstream stream(spec);
            std::string name;
            std::string type_name;
            stream >> name >> type_name;
            if (name.empty() || type_name.empty()) {
                error = "invalid column definition: " + spec;
                return std::nullopt;
            }
            auto type = parse_data_type(type_name);
            if (!type) {
                error = "unknown data type: " + type_name;
                return std::nullopt;
            }
            ColumnDef column{name, *type, false, false};
            std::string token;
            while (stream >> token) {
                const auto normalized = to_upper(token);
                if (normalized == "PRIMARY") {
                    std::string next;
                    stream >> next;
                    if (to_upper(next) != "KEY") {
                        error = "expected KEY after PRIMARY";
                        return std::nullopt;
                    }
                    column.primary_key = true;
                    column.not_null = true;
                } else if (normalized == "NOT") {
                    std::string next;
                    stream >> next;
                    if (to_upper(next) != "NULL") {
                        error = "expected NULL after NOT";
                        return std::nullopt;
                    }
                    column.not_null = true;
                }
            }
            stmt.columns.push_back(column);
        }
        if (!stmt.columns.empty()) {
            bool has_pk = false;
            for (const auto &column : stmt.columns) {
                if (column.primary_key) {
                    has_pk = true;
                    break;
                }
            }
            if (!has_pk) {
                stmt.columns.front().primary_key = true;
                stmt.columns.front().not_null = true;
            }
        }
        return stmt;
    }

    if (starts_with_icase(cleaned, "INSERT INTO")) {
        const auto values_pos = upper.find(" VALUES");
        const auto open_paren = cleaned.find('(', values_pos);
        const auto close_paren = cleaned.rfind(')');
        if (values_pos == std::string::npos || open_paren == std::string::npos || close_paren == std::string::npos) {
            error = "invalid INSERT syntax";
            return std::nullopt;
        }
        InsertStatement stmt;
        stmt.table_name = trim(cleaned.substr(std::string("INSERT INTO").size(), values_pos - std::string("INSERT INTO").size()));
        for (auto value : split_csv_like(cleaned.substr(open_paren + 1, close_paren - open_paren - 1))) {
            stmt.values.push_back(strip_quotes(value));
        }
        const auto suffix = trim(cleaned.substr(close_paren + 1));
        if (!suffix.empty()) {
            if (starts_with_icase(suffix, "TTL")) {
                const auto ttl = parse_integer(trim(suffix.substr(3)));
                if (!ttl) {
                    error = "invalid TTL value";
                    return std::nullopt;
                }
                const auto now = static_cast<std::int64_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
                stmt.expires_at = now + *ttl;
            } else if (starts_with_icase(suffix, "EXPIRES")) {
                auto timestamp = trim(suffix.substr(std::string("EXPIRES").size()));
                if (starts_with_icase(timestamp, "AT")) {
                    timestamp = trim(timestamp.substr(2));
                }
                stmt.expires_at = parse_datetime_to_epoch(strip_quotes(timestamp));
                if (!stmt.expires_at) {
                    error = "invalid expiration timestamp";
                    return std::nullopt;
                }
            } else {
                error = "unsupported INSERT suffix";
                return std::nullopt;
            }
        }
        return stmt;
    }

    if (starts_with_icase(cleaned, "SELECT")) {
        SelectStatement stmt;
        const auto from_pos = upper.find(" FROM ");
        if (from_pos == std::string::npos) {
            error = "missing FROM clause";
            return std::nullopt;
        }
        stmt.columns = split_csv_like(trim(cleaned.substr(std::string("SELECT").size(), from_pos - std::string("SELECT").size())));
        const auto join_pos = upper.find(" INNER JOIN ", from_pos);
        const auto where_pos = upper.find(" WHERE ", from_pos);

        if (join_pos != std::string::npos) {
            stmt.table_name = trim(cleaned.substr(from_pos + 6, join_pos - (from_pos + 6)));
            const auto on_pos = upper.find(" ON ", join_pos);
            if (on_pos == std::string::npos) {
                error = "missing ON clause";
                return std::nullopt;
            }
            JoinClause join;
            join.table_name = trim(cleaned.substr(join_pos + std::string(" INNER JOIN ").size(),
                                                   on_pos - (join_pos + std::string(" INNER JOIN ").size())));
            const auto condition_end = where_pos == std::string::npos ? cleaned.size() : where_pos;
            auto join_condition = parse_condition_text(trim(cleaned.substr(on_pos + 4, condition_end - (on_pos + 4))));
            if (!join_condition || join_condition->op != "=") {
                error = "INNER JOIN supports equality conditions only";
                return std::nullopt;
            }
            join.left_column = join_condition->lhs;
            join.right_column = join_condition->rhs;
            stmt.join = join;
        } else {
            const auto table_end = where_pos == std::string::npos ? cleaned.size() : where_pos;
            stmt.table_name = trim(cleaned.substr(from_pos + 6, table_end - (from_pos + 6)));
        }

        if (where_pos != std::string::npos) {
            stmt.where = parse_condition_text(trim(cleaned.substr(where_pos + 7)));
            if (!stmt.where) {
                error = "invalid WHERE clause";
                return std::nullopt;
            }
        }
        return stmt;
    }

    error = "unsupported SQL statement";
    return std::nullopt;
}

}  // namespace flexql
