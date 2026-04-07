#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace flexql {

std::string trim(const std::string &value);
std::string to_upper(std::string value);
bool starts_with_icase(const std::string &text, const std::string &prefix);
bool icontains(const std::string &haystack, const std::string &needle);
std::vector<std::string> split_csv_like(const std::string &input);
std::vector<std::string> split_escaped(const std::string &input, char delimiter);
std::string escape_field(const std::string &input);
std::string unescape_field(const std::string &input);
std::string join_escaped(const std::vector<std::string> &fields, char delimiter);
std::optional<std::int64_t> parse_integer(const std::string &value);
std::optional<double> parse_decimal(const std::string &value);
std::optional<std::int64_t> parse_datetime_to_epoch(const std::string &value);
std::string epoch_to_datetime(std::int64_t value);

}  // namespace flexql
