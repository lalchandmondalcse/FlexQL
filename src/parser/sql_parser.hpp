#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace flexql {

enum class DataType {
    Int,
    Decimal,
    Varchar,
    Datetime
};

struct ColumnDef {
    std::string name;
    DataType type;
    bool primary_key = false;
    bool not_null = false;
};

struct Condition {
    std::string lhs;
    std::string op;
    std::string rhs;
    bool rhs_is_column = false;
};

struct JoinClause {
    std::string table_name;
    std::string left_column;
    std::string right_column;
};

struct CreateTableStatement {
    std::string table_name;
    std::vector<ColumnDef> columns;
};

struct InsertStatement {
    std::string table_name;
    std::vector<std::string> values;
    std::optional<std::int64_t> expires_at;
};

struct SelectStatement {
    std::vector<std::string> columns;
    std::string table_name;
    std::optional<JoinClause> join;
    std::optional<Condition> where;
};

using Statement = std::variant<CreateTableStatement, InsertStatement, SelectStatement>;

std::optional<DataType> parse_data_type(const std::string &value);
std::string data_type_to_string(DataType value);
std::optional<Statement> parse_sql(const std::string &sql, std::string &error);

}  // namespace flexql
