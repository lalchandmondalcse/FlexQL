#include "string_utils.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace flexql {

std::string trim(const std::string &value) {
    std::size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start]))) {
        ++start;
    }
    std::size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(start, end - start);
}

std::string to_upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return value;
}

bool starts_with_icase(const std::string &text, const std::string &prefix) {
    return text.size() >= prefix.size() && to_upper(text.substr(0, prefix.size())) == to_upper(prefix);
}

bool icontains(const std::string &haystack, const std::string &needle) {
    return to_upper(haystack).find(to_upper(needle)) != std::string::npos;
}

std::vector<std::string> split_csv_like(const std::string &input) {
    std::vector<std::string> parts;
    std::string current;
    bool in_string = false;
    int depth = 0;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (ch == '\'' && (i == 0 || input[i - 1] != '\\')) {
            in_string = !in_string;
        }
        if (!in_string) {
            if (ch == '(') ++depth;
            if (ch == ')') --depth;
            if (ch == ',' && depth == 0) {
                parts.push_back(trim(current));
                current.clear();
                continue;
            }
        }
        current.push_back(ch);
    }
    if (!current.empty()) {
        parts.push_back(trim(current));
    }
    return parts;
}

std::vector<std::string> split_escaped(const std::string &input, char delimiter) {
    std::vector<std::string> parts;
    std::string current;
    bool escaping = false;
    for (char ch : input) {
        if (escaping) {
            if (ch == 'n') current.push_back('\n');
            else if (ch == 't') current.push_back('\t');
            else current.push_back(ch);
            escaping = false;
            continue;
        }
        if (ch == '\\') {
            escaping = true;
            continue;
        }
        if (ch == delimiter) {
            parts.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(ch);
    }
    parts.push_back(current);
    return parts;
}

std::string escape_field(const std::string &input) {
    std::string out;
    for (char ch : input) {
        if (ch == '\\') out += "\\\\";
        else if (ch == '\n') out += "\\n";
        else if (ch == '\t') out += "\\t";
        else out.push_back(ch);
    }
    return out;
}

std::string unescape_field(const std::string &input) {
    std::string out;
    bool escaping = false;
    for (char ch : input) {
        if (escaping) {
            if (ch == 'n') out.push_back('\n');
            else if (ch == 't') out.push_back('\t');
            else out.push_back(ch);
            escaping = false;
            continue;
        }
        if (ch == '\\') {
            escaping = true;
            continue;
        }
        out.push_back(ch);
    }
    return out;
}

std::string join_escaped(const std::vector<std::string> &fields, char delimiter) {
    std::ostringstream stream;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i != 0) {
            stream << delimiter;
        }
        stream << escape_field(fields[i]);
    }
    return stream.str();
}

std::optional<std::int64_t> parse_integer(const std::string &value) {
    try {
        const auto trimmed = trim(value);
        std::size_t offset = 0;
        const auto parsed = std::stoll(trimmed, &offset);
        if (offset != trimmed.size()) {
            return std::nullopt;
        }
        return parsed;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<double> parse_decimal(const std::string &value) {
    try {
        const auto trimmed = trim(value);
        std::size_t offset = 0;
        const auto parsed = std::stod(trimmed, &offset);
        if (offset != trimmed.size()) {
            return std::nullopt;
        }
        return parsed;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::int64_t> parse_datetime_to_epoch(const std::string &value) {
    std::tm tm{};
    std::istringstream stream(value);
    stream >> std::get_time(&tm, "%Y-%m-%d %H:%M:%S");
    if (stream.fail()) {
        return std::nullopt;
    }
    const auto time_value = std::mktime(&tm);
    if (time_value == -1) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(time_value);
}

std::string epoch_to_datetime(std::int64_t value) {
    const std::time_t time_value = static_cast<std::time_t>(value);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &time_value);
#else
    localtime_r(&time_value, &tm);
#endif
    std::ostringstream stream;
    stream << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    return stream.str();
}

}  // namespace flexql
