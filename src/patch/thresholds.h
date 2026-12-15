#pragma once

// Tangar thresholds configuration, ported from srvmgr thresholds.{h,cpp}.
// A tree-structured config file (thresholds.cfg): sections with `{}`, keys with
// `=`, values with k/m suffixes. A node holds child sections, per-server values
// (EASY/KIDS/.../QUEST_T4) or per-mob kill requirements. Lookups descend by
// character kind (female/hell/legend/ironman/hardcore/default) first, then by
// the current server id.

#include <chrono>
#include <exception>
#include <istream>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "config_new.h"

class Unit;

namespace thresholds {

extern const char* const THRESHOLDS_FILE;
std::string ResolveThresholdsFile();

struct ParseException : std::exception {
    ParseException(std::string what)
        : message(std::move(what)) {
    }

    const char* what() const {
        return message.c_str();
    }

    std::string message;
};

// A node contains either a mapping to children nodes or a leaf value.
// The leaf values can be a number or a mob mapping.
struct Node {
    Node()
        : is_leaf(false)
        , number(0) {
    }

    explicit Node(uint32_t n)
        : is_leaf(true)
        , number(n) {
    }

    std::unordered_map<std::string, std::shared_ptr<Node>> children;
    bool is_leaf;
    uint32_t number;

    std::unordered_map<ServerIDType, std::shared_ptr<Node>> by_server;
    std::unordered_map<uint16_t, int> mobs;
};

class Thresholds {
public:
    void LoadFromContent(std::string content);
    void LoadFromFile(std::string file_name);
    void LoadFromStream(std::istream& stream);

    void MaybeReload(std::string file_name);

    uint32_t Value(std::string key, const Unit* main_unit) const;
    std::optional<std::unordered_map<uint16_t, int>> Mobs(std::string key, const Unit* main_unit) const;

private:
    const Node* Path(const Node* root_node, const std::string& key) const;
    const Node* Descend(const Node* at, const Unit* main_unit) const;

private:
    mutable std::shared_mutex mutex;
    std::mutex reload_mutex;
    std::shared_ptr<Node> root;
    std::chrono::steady_clock::time_point loaded_at;
};

extern Thresholds thresholds;

} // namespace thresholds
