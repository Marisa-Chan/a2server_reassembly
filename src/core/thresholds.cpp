#include "core/thresholds.h"

#include <fstream>
#include <sstream>
#include <stack>

#include "core/parse_util.h"

namespace thresholds {

Thresholds thresholds;

namespace {

ServerIDType ServerType(const std::string& value) {
    if (value == "EASY") {
        return EASY;
    } else if (value == "KIDS") {
        return KIDS;
    } else if (value == "NIVAL") {
        return NIVAL;
    } else if (value == "MEDIUM") {
        return MEDIUM;
    } else if (value == "HARD") {
        return HARD;
    } else if (value == "NIGHTMARE") {
        return NIGHTMARE;
    } else if (value == "QUEST_T1") {
        return QUEST_T1;
    } else if (value == "QUEST_T2") {
        return QUEST_T2;
    } else if (value == "QUEST_T3") {
        return QUEST_T3;
    } else if (value == "QUEST_T4") {
        return QUEST_T4;
    }
    return UNDEFINED;
}

} // namespace

void Thresholds::LoadFromContent(std::string content) {
    std::istringstream stream(content);
    this->LoadFromStream(stream);
}

void Thresholds::LoadFromFile(std::string file_name) {
    std::ifstream fin(file_name);
    if (!fin) {
        throw ParseException("failed to open file '" + file_name + "'");
    }

    this->LoadFromStream(fin);
}

void Thresholds::LoadFromStream(std::istream& stream) {
    std::string line;
    int32_t line_number = 0;

    std::stack<std::shared_ptr<Node>> stack;
    auto parsed_root = std::make_shared<Node>();
    stack.push(parsed_root);

    while (std::getline(stream, line)) {
        ++line_number;

        size_t comment = line.find("//");
        if (comment != std::string::npos) {
            line = line.substr(0, comment);
        }

        line = Trim(line);
        if (line.empty()) {
            continue;
        }

        if (line.back() == '{') {
            std::string section_name = Trim(line.substr(0, line.length() - 1));

            auto node = std::make_shared<Node>();
            for (std::string alias : Explode(section_name, "|")) {
                alias = Trim(alias);

                ServerIDType server_id = ServerType(alias);
                if (server_id != UNDEFINED) {
                    stack.top()->by_server[server_id] = node;
                } else {
                    stack.top()->children[alias] = node;
                }

                if (!stack.top()->children.empty() && !stack.top()->by_server.empty()) {
                    throw ParseException("line " + std::to_string(line_number)
                        + ": section contains a mix of subsection types");
                }
            }
            stack.push(node);
        } else if (line.back() == '}') {
            if (stack.empty()) {
                throw ParseException("line " + std::to_string(line_number)
                    + ": invalid syntax: too many closing brackets");
            }

            stack.pop();
        } else {
            size_t equals = line.find('=');

            if (equals == std::string::npos) {
                throw ParseException("line " + std::to_string(line_number)
                    + ": invalid syntax: '" + line + "' is not a section or a key-value pair");
            }

            std::string key = Trim(line.substr(0, equals));

            // Parse the value.
            std::string value = Trim(line.substr(equals + 1));
            uint32_t multiplier = 1;

            if (!value.empty() && value.back() == 'k') {
                multiplier = 1000;
                value.pop_back();
            } else if (!value.empty() && value.back() == 'm') {
                multiplier = 1000 * 1000;
                value.pop_back();
            }

            if (value.empty() || !CheckInt(value)) {
                throw ParseException("line " + std::to_string(line_number)
                    + ": invalid syntax: '" + value + "' is not a number");
            }

            uint32_t number = static_cast<uint32_t>(StrToUInt(value)) * multiplier;

            auto& node = stack.top();

            // Parse the key type: regular child, server_id mapping, or mob mapping.
            ServerIDType server = ServerType(key);
            if (server != UNDEFINED) {
                node->by_server[server] = std::make_shared<Node>(number);
            } else if (!key.empty() && CheckInt(key)) {
                uint16_t mob_id = static_cast<uint16_t>(StrToUInt(key));
                node->mobs[mob_id] = static_cast<int32_t>(number);
            } else {
                node->children[key] = std::make_shared<Node>(number);
            }

            if (node->children.empty() + node->by_server.empty() + node->mobs.empty() != 2) {
                throw ParseException("line " + std::to_string(line_number)
                    + ": section contains a mix of key types");
            }
        }
    }

    if (stack.size() != 1) {
        throw ParseException("line " + std::to_string(line_number)
            + ": invalid syntax: section was not closed");
    }

    {
        std::unique_lock<std::shared_mutex> lock(this->mutex);
        this->root = std::move(parsed_root);
        this->loaded_at = std::chrono::steady_clock::now();
    }
}

bool Thresholds::MaybeReload(const std::string& file_name, std::string* error_out) {
    auto now = std::chrono::steady_clock::now();

    {
        std::shared_lock<std::shared_mutex> lock(this->mutex);
        if (this->root && (now - this->loaded_at) <= std::chrono::minutes(1)) {
            return false;
        }
    }

    std::lock_guard<std::mutex> reload_lock(this->reload_mutex);
    now = std::chrono::steady_clock::now();
    {
        std::shared_lock<std::shared_mutex> lock(this->mutex);
        if (this->root && (now - this->loaded_at) <= std::chrono::minutes(1)) {
            return false;
        }
    }

    try {
        this->LoadFromFile(file_name);
    } catch (const ParseException& error) {
        if (error_out != nullptr) {
            *error_out = error.what();
        }
    }
    return true;
}

uint32_t Thresholds::Value(const std::string& key, const CharacterTraits& traits) const {
    std::shared_lock<std::shared_mutex> lock(this->mutex);
    const Node* node = this->Descend(this->Path(this->root.get(), key), traits);
    return node ? node->number : 0;
}

std::optional<std::unordered_map<uint16_t, int>> Thresholds::Mobs(const std::string& key, const CharacterTraits& traits) const {
    std::shared_lock<std::shared_mutex> lock(this->mutex);
    const Node* node = this->Descend(this->Path(this->root.get(), key), traits);
    if (!node) {
        return std::nullopt;
    }
    return node->mobs;
}

const Node* Thresholds::Path(const Node* root_node, const std::string& key) const {
    const Node* node = root_node;
    if (!node) {
        return nullptr;
    }

    for (const std::string& part : Explode(key, ".")) {
        auto it = node->children.find(part);
        if (it == node->children.end() || !it->second) {
            return nullptr;
        }
        node = it->second.get();
    }

    return node;
}

const Node* Thresholds::Descend(const Node* at, const CharacterTraits& traits) const {
    if (!at) {
        return nullptr;
    }

    // First descend by character kind.
    if (!at->children.empty()) {
        if (traits.is_female) {
            auto it = at->children.find("female");
            if (it != at->children.end()) {
                return this->Descend(it->second.get(), traits);
            }
        }

        if (traits.is_hell) {
            auto it = at->children.find("hell");
            if (it != at->children.end()) {
                return this->Descend(it->second.get(), traits);
            }
        }

        if (traits.is_legend) {
            auto it = at->children.find("legend");
            if (it != at->children.end()) {
                return this->Descend(it->second.get(), traits);
            }
        }

        if (traits.is_ironman) {
            auto it = at->children.find("ironman");
            if (it != at->children.end()) {
                return this->Descend(it->second.get(), traits);
            }
        }

        if (traits.is_hardcore) {
            auto it = at->children.find("hardcore");
            if (it != at->children.end()) {
                return this->Descend(it->second.get(), traits);
            }
        }

        auto it = at->children.find("default");
        if (it != at->children.end()) {
            return this->Descend(it->second.get(), traits);
        }
    }

    // Then descend by server ID.
    if (!at->by_server.empty()) {
        auto it = at->by_server.find(traits.server_id);
        if (it == at->by_server.end()) {
            // Intentional. If settings aren't filled for the server ID, there are no thresholds.
            return nullptr;
        }
        return this->Descend(it->second.get(), traits);
    }

    return at;
}

} // namespace thresholds
