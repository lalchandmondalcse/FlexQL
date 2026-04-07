#include "lru_cache.hpp"

#include "../utils/string_utils.hpp"

namespace flexql {

QueryCache::QueryCache(std::size_t capacity) : capacity_(capacity) {}

std::optional<QueryCache::Entry> QueryCache::get(const std::string &key) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = index_.find(key);
    if (it == index_.end()) {
        return std::nullopt;
    }
    nodes_.splice(nodes_.begin(), nodes_, it->second);
    return it->second->entry;
}

void QueryCache::put(const std::string &key, Entry entry) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto existing = index_.find(key);
    if (existing != index_.end()) {
        existing->second->entry = std::move(entry);
        nodes_.splice(nodes_.begin(), nodes_, existing->second);
        return;
    }

    const auto normalized = to_upper(key);
    std::string table_name = normalized;
    const auto from_pos = normalized.find(" FROM ");
    if (from_pos != std::string::npos) {
        const auto suffix = trim(normalized.substr(from_pos + 6));
        const auto first_space = suffix.find(' ');
        table_name = first_space == std::string::npos ? suffix : suffix.substr(0, first_space);
    }
    nodes_.push_front(Node{key, std::move(entry), table_name});
    index_[key] = nodes_.begin();
    if (index_.size() > capacity_) {
        index_.erase(nodes_.back().key);
        nodes_.pop_back();
    }
}

void QueryCache::invalidate_table(const std::string &table_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = to_upper(table_name);
    for (auto it = nodes_.begin(); it != nodes_.end();) {
        if (it->table_name == normalized || icontains(it->key, normalized)) {
            index_.erase(it->key);
            it = nodes_.erase(it);
        } else {
            ++it;
        }
    }
}

void QueryCache::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    nodes_.clear();
    index_.clear();
}

}  // namespace flexql
