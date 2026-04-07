#pragma once

#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace flexql {

class QueryCache {
  public:
    using Rows = std::vector<std::vector<std::string>>;

    struct Entry {
        std::vector<std::string> columns;
        Rows rows;
    };

    explicit QueryCache(std::size_t capacity);
    std::optional<Entry> get(const std::string &key);
    void put(const std::string &key, Entry entry);
    void invalidate_table(const std::string &table_name);
    void clear();

  private:
    struct Node {
        std::string key;
        Entry entry;
        std::string table_name;
    };

    std::size_t capacity_;
    std::list<Node> nodes_;
    std::unordered_map<std::string, std::list<Node>::iterator> index_;
    std::mutex mutex_;
};

}  // namespace flexql
