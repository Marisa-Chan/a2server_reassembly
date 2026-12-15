#pragma once

// Shared tree-structured thresholds configuration (thresholds.cfg / thresholds.txt):
// sections with `{}`, keys with `=`, values with k/m suffixes. A node holds child
// sections, per-server values (EASY/KIDS/.../QUEST_T4), or per-mob kill requirements.
// Lookups descend by character kind (female/hell/legend/ironman/hardcore/default)
// first, then by server_id.

#include <chrono>
#include <cstdint>
#include <exception>
#include <istream>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>

#include "core/server_id.h"

namespace thresholds {

struct CharacterTraits {
    bool is_female = false;
    bool is_hell = false;
    bool is_legend = false;
    bool is_ironman = false;
    bool is_hardcore = false;
    ServerIDType server_id = UNDEFINED;
};

struct ParseException : std::exception {
    explicit ParseException(std::string what)
        : message(std::move(what)) {
    }

    const char* what() const noexcept override {
        return this->message.c_str();
    }

    std::string message;
};

// A node contains either a mapping to children nodes or a leaf value.
// Leaf values can be a number or a mob mapping.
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

    // Reloads at most once per minute. Returns true if a reload was attempted
    // (with `error_out` populated on parse/open failure).
    bool MaybeReload(const std::string& file_name, std::string* error_out = nullptr);

    uint32_t Value(const std::string& key, const CharacterTraits& traits) const;
    std::optional<std::unordered_map<uint16_t, int>> Mobs(const std::string& key, const CharacterTraits& traits) const;

private:
    const Node* Path(const Node* root_node, const std::string& key) const;
    const Node* Descend(const Node* at, const CharacterTraits& traits) const;

private:
    mutable std::shared_mutex mutex;
    std::mutex reload_mutex;
    std::shared_ptr<Node> root;
    std::chrono::steady_clock::time_point loaded_at;
};

extern Thresholds thresholds;

} // namespace thresholds
