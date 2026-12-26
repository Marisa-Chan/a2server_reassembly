#pragma once

#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>

inline constexpr const char* kSettingsFileName = "settings.conf";

// Portable key=value configuration store backed by a UTF-8/ASCII text file
// (settings.conf in the current working directory).
// String values escape backslashes, control characters, and non-ASCII bytes
// (\xHH) so arbitrary byte payloads (such as XorRegString-obfuscated fields)
// round-trip losslessly and survive editing in any text editor.
class SettingsStore {
public:
    bool Empty() const {
        return this->values.empty();
    }

    bool Has(const char* key) const {
        if (key == nullptr) {
            return false;
        }
        return this->values.find(key) != this->values.end();
    }

    void Remove(const char* key) {
        if (key == nullptr) {
            return;
        }
        this->values.erase(key);
    }

    void RemovePrefix(const char* prefix) {
        if (prefix == nullptr || prefix[0] == '\0') {
            return;
        }
        size_t len = std::strlen(prefix);
        for (auto it = this->values.begin(); it != this->values.end(); ) {
            if (it->first.compare(0, len, prefix) == 0) {
                it = this->values.erase(it);
            } else {
                ++it;
            }
        }
    }

    template <typename Fn>
    void ForEachPrefix(const char* prefix, Fn&& fn) const {
        if (prefix == nullptr) {
            return;
        }
        size_t len = std::strlen(prefix);
        for (auto it = this->values.begin(); it != this->values.end(); ++it) {
            if (it->first.compare(0, len, prefix) == 0) {
                fn(it->first.substr(len), it->second);
            }
        }
    }

    bool LoadFile(const char* path) {
        if (path == nullptr || path[0] == '\0') {
            return false;
        }

        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) {
            return false;
        }

        this->values.clear();
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            size_t first_non_ws = 0;
            while (first_non_ws < line.size() && (line[first_non_ws] == ' ' || line[first_non_ws] == '\t')) {
                first_non_ws++;
            }
            if (first_non_ws >= line.size() || line[first_non_ws] == '#' || line[first_non_ws] == ';') {
                continue;
            }

            size_t eq_pos = line.find('=', first_non_ws);
            if (eq_pos == std::string::npos) {
                continue;
            }

            size_t key_end = eq_pos;
            while (key_end > first_non_ws && (line[key_end - 1] == ' ' || line[key_end - 1] == '\t')) {
                key_end--;
            }
            if (key_end <= first_non_ws) {
                continue;
            }

            std::string key = line.substr(first_non_ws, key_end - first_non_ws);
            std::string val = UnescapeValue(line.substr(eq_pos + 1));
            this->values[key] = val;
        }
        return true;
    }

    bool SaveFile(const char* path) const {
        if (path == nullptr || path[0] == '\0') {
            return false;
        }

        std::string tmp_path = std::string(path) + ".tmp";
        {
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                return false;
            }
            this->WriteContents(out);
            out.flush();
            if (!out.good()) {
                return false;
            }
        }

        std::error_code ec;
        std::filesystem::rename(tmp_path, path, ec);
        if (ec) {
            std::error_code rm_ec;
            std::filesystem::remove(tmp_path, rm_ec);

            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                return false;
            }
            this->WriteContents(out);
            out.flush();
            return out.good();
        }
        return true;
    }

    bool GetInt32(const char* key, int32_t& out) const {
        int64_t parsed = 0;
        if (!this->GetInt64(key, parsed)) {
            return false;
        }
        out = static_cast<int32_t>(parsed);
        return true;
    }

    bool GetUInt32(const char* key, uint32_t& out) const {
        int64_t parsed = 0;
        if (!this->GetInt64(key, parsed)) {
            return false;
        }
        out = static_cast<uint32_t>(parsed);
        return true;
    }

    bool GetBool(const char* key, bool& out) const {
        std::string val;
        if (!this->GetString(key, val) || val.empty()) {
            return false;
        }
        std::string low;
        low.reserve(val.size());
        for (size_t i = 0; i < val.size(); i++) {
            unsigned char ch = static_cast<unsigned char>(val[i]);
            if (ch >= 'A' && ch <= 'Z') {
                low.push_back(static_cast<char>(ch - 'A' + 'a'));
            } else {
                low.push_back(static_cast<char>(ch));
            }
        }
        if (low == "1" || low == "true" || low == "yes" || low == "on") {
            out = true;
            return true;
        }
        if (low == "0" || low == "false" || low == "no" || low == "off") {
            out = false;
            return true;
        }
        return false;
    }

    bool GetString(const char* key, std::string& out) const {
        if (key == nullptr) {
            return false;
        }
        auto it = this->values.find(key);
        if (it == this->values.end()) {
            return false;
        }
        out = it->second;
        return true;
    }

    bool GetStringBuf(const char* key, char* buf, size_t buf_size) const {
        if (key == nullptr || buf == nullptr || buf_size == 0) {
            return false;
        }
        auto it = this->values.find(key);
        if (it == this->values.end()) {
            return false;
        }
        size_t copy_len = it->second.size();
        if (copy_len >= buf_size) {
            copy_len = buf_size - 1;
        }
        if (copy_len > 0) {
            std::memcpy(buf, it->second.data(), copy_len);
        }
        buf[copy_len] = '\0';
        return true;
    }

    bool GetBinary(const char* key, void* out, size_t expected_size) const {
        if (key == nullptr || out == nullptr) {
            return false;
        }
        auto it = this->values.find(key);
        if (it == this->values.end()) {
            return false;
        }
        const std::string& hex = it->second;
        if (hex.size() != expected_size * 2) {
            return false;
        }

        uint8_t* dst = static_cast<uint8_t*>(out);
        for (size_t i = 0; i < expected_size; i++) {
            int32_t hi = HexDigit(hex[i * 2]);
            int32_t lo = HexDigit(hex[i * 2 + 1]);
            if (hi < 0 || lo < 0) {
                return false;
            }
            dst[i] = static_cast<uint8_t>((hi << 4) | lo);
        }
        return true;
    }

    void SetInt32(const char* key, int32_t val) {
        if (key != nullptr) {
            this->values[key] = std::to_string(val);
        }
    }

    void SetUInt32(const char* key, uint32_t val) {
        if (key != nullptr) {
            this->values[key] = std::to_string(val);
        }
    }

    void SetBool(const char* key, bool val) {
        if (key != nullptr) {
            this->values[key] = val ? "1" : "0";
        }
    }

    void SetString(const char* key, const std::string& val) {
        if (key != nullptr) {
            this->values[key] = val;
        }
    }

    void SetString(const char* key, const char* val) {
        if (key != nullptr) {
            this->values[key] = (val != nullptr) ? val : "";
        }
    }

    void SetBinary(const char* key, const void* data, size_t size) {
        if (key == nullptr || (data == nullptr && size > 0)) {
            return;
        }
        static const char kHex[] = "0123456789ABCDEF";
        const uint8_t* src = static_cast<const uint8_t*>(data);
        std::string hex;
        hex.reserve(size * 2);
        for (size_t i = 0; i < size; i++) {
            hex.push_back(kHex[(src[i] >> 4) & 0x0F]);
            hex.push_back(kHex[src[i] & 0x0F]);
        }
        this->values[key] = hex;
    }

private:
    bool GetInt64(const char* key, int64_t& out) const {
        if (key == nullptr) {
            return false;
        }
        auto it = this->values.find(key);
        if (it == this->values.end() || it->second.empty()) {
            return false;
        }
        char* end = nullptr;
        long long parsed = std::strtoll(it->second.c_str(), &end, 10);
        if (end == it->second.c_str() || *end != '\0') {
            return false;
        }
        if (parsed < static_cast<long long>(INT32_MIN) || parsed > static_cast<long long>(UINT32_MAX)) {
            return false;
        }
        out = static_cast<int64_t>(parsed);
        return true;
    }

    void WriteContents(std::ofstream& out) const {
        out << "# Allods 2 settings\n";
        for (auto it = this->values.begin(); it != this->values.end(); ++it) {
            out << it->first << '=' << EscapeValue(it->second) << '\n';
        }
    }

    static int32_t HexDigit(char c) {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return 10 + (c - 'a');
        }
        if (c >= 'A' && c <= 'F') {
            return 10 + (c - 'A');
        }
        return -1;
    }

    static std::string EscapeValue(const std::string& raw) {
        static const char kHex[] = "0123456789ABCDEF";
        std::string out;
        out.reserve(raw.size());
        for (size_t i = 0; i < raw.size(); i++) {
            uint8_t c = static_cast<uint8_t>(raw[i]);
            if (c == '\\') {
                out.append("\\\\");
            } else if (c == '\n') {
                out.append("\\n");
            } else if (c == '\r') {
                out.append("\\r");
            } else if (c == '\t') {
                out.append("\\t");
            } else if (c < 0x20 || c >= 0x7F) {
                out.append("\\x");
                out.push_back(kHex[(c >> 4) & 0x0F]);
                out.push_back(kHex[c & 0x0F]);
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return out;
    }

    static std::string UnescapeValue(const std::string& enc) {
        std::string out;
        out.reserve(enc.size());
        for (size_t i = 0; i < enc.size(); i++) {
            if (enc[i] == '\\' && i + 1 < enc.size()) {
                char next = enc[i + 1];
                if (next == '\\') {
                    out.push_back('\\');
                    i++;
                    continue;
                }
                if (next == 'n') {
                    out.push_back('\n');
                    i++;
                    continue;
                }
                if (next == 'r') {
                    out.push_back('\r');
                    i++;
                    continue;
                }
                if (next == 't') {
                    out.push_back('\t');
                    i++;
                    continue;
                }
                if (next == 'x' && i + 3 < enc.size()) {
                    int32_t hi = HexDigit(enc[i + 2]);
                    int32_t lo = HexDigit(enc[i + 3]);
                    if (hi >= 0 && lo >= 0) {
                        out.push_back(static_cast<char>((hi << 4) | lo));
                        i += 3;
                        continue;
                    }
                }
            }
            out.push_back(enc[i]);
        }
        return out;
    }

    std::map<std::string, std::string> values;
};
