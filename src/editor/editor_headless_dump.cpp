#include "editor/editor_headless_dump.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <direct.h>
#include <string>
#include <vector>

#include "editor/editor_assets.h"
#include "editor/editor_gfx.h"
#include "editor/editor_mapdata.h"
#include "editor/editor_objects.h"
#include "editor/editor_templates.h"
#include "file.h"
#include "patch/build_version.h"

namespace {

// ============================================================================
// SHA-256
// ============================================================================

const uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t RotateRight(uint32_t value, uint32_t bits) {
    return (value >> bits) | (value << (32u - bits));
}

class Sha256 {
public:
    Sha256() {
        this->state[0] = 0x6a09e667u;
        this->state[1] = 0xbb67ae85u;
        this->state[2] = 0x3c6ef372u;
        this->state[3] = 0xa54ff53au;
        this->state[4] = 0x510e527fu;
        this->state[5] = 0x9b05688cu;
        this->state[6] = 0x1f83d9abu;
        this->state[7] = 0x5be0cd19u;
        this->block_fill = 0;
        this->total = 0;
    }

    void Update(const void* data, size_t size) {
        const uint8_t* src = static_cast<const uint8_t*>(data);
        this->total += size;
        while (size > 0) {
            size_t chunk = (std::min)(size, static_cast<size_t>(64u - this->block_fill));
            memcpy(this->block + this->block_fill, src, chunk);
            this->block_fill += static_cast<uint32_t>(chunk);
            src += chunk;
            size -= chunk;
            if (this->block_fill == 64u) {
                this->Compress();
                this->block_fill = 0;
            }
        }
    }

    void Finish(uint8_t digest[32]) {
        uint64_t bit_total = this->total * 8u;
        uint8_t pad = 0x80;
        this->Update(&pad, 1);
        uint8_t zero = 0;
        while (this->block_fill != 56u) {
            this->Update(&zero, 1);
        }
        uint8_t length_bytes[8];
        for (uint32_t i = 0; i < 8; i++) {
            length_bytes[i] = static_cast<uint8_t>(bit_total >> (56u - i * 8u));
        }
        this->Update(length_bytes, 8);
        for (uint32_t i = 0; i < 8; i++) {
            uint32_t word = this->state[i];
            digest[i * 4u] = static_cast<uint8_t>(word >> 24);
            digest[i * 4u + 1u] = static_cast<uint8_t>(word >> 16);
            digest[i * 4u + 2u] = static_cast<uint8_t>(word >> 8);
            digest[i * 4u + 3u] = static_cast<uint8_t>(word);
        }
    }

private:
    void Compress() {
        uint32_t w[64];
        for (uint32_t i = 0; i < 16u; i++) {
            w[i] = (static_cast<uint32_t>(this->block[i * 4u]) << 24) |
                   (static_cast<uint32_t>(this->block[i * 4u + 1u]) << 16) |
                   (static_cast<uint32_t>(this->block[i * 4u + 2u]) << 8) |
                   static_cast<uint32_t>(this->block[i * 4u + 3u]);
        }
        for (uint32_t i = 16; i < 64u; i++) {
            uint32_t s0 = RotateRight(w[i - 15u], 7u) ^ RotateRight(w[i - 15u], 18u) ^ (w[i - 15u] >> 3);
            uint32_t s1 = RotateRight(w[i - 2u], 17u) ^ RotateRight(w[i - 2u], 19u) ^ (w[i - 2u] >> 10);
            w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
        }

        uint32_t a = this->state[0];
        uint32_t b = this->state[1];
        uint32_t c = this->state[2];
        uint32_t d = this->state[3];
        uint32_t e = this->state[4];
        uint32_t f = this->state[5];
        uint32_t g = this->state[6];
        uint32_t h = this->state[7];

        for (uint32_t i = 0; i < 64u; i++) {
            uint32_t big_s1 = RotateRight(e, 6u) ^ RotateRight(e, 11u) ^ RotateRight(e, 25u);
            uint32_t choose = (e & f) ^ (~e & g);
            uint32_t t1 = h + big_s1 + choose + kSha256K[i] + w[i];
            uint32_t big_s0 = RotateRight(a, 2u) ^ RotateRight(a, 13u) ^ RotateRight(a, 22u);
            uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = big_s0 + majority;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }

        this->state[0] += a;
        this->state[1] += b;
        this->state[2] += c;
        this->state[3] += d;
        this->state[4] += e;
        this->state[5] += f;
        this->state[6] += g;
        this->state[7] += h;
    }

    uint32_t state[8];
    uint8_t block[64];
    uint32_t block_fill;
    uint64_t total;
};

// ============================================================================
// JSON writer
// ============================================================================

class JsonWriter {
public:
    void BeginObject() {
        this->Prefix();
        this->out += '{';
        this->need_comma.push_back(false);
    }

    void EndObject() {
        this->out += '}';
        this->EndContainer();
    }

    void BeginArray() {
        this->Prefix();
        this->out += '[';
        this->need_comma.push_back(false);
    }

    void EndArray() {
        this->out += ']';
        this->EndContainer();
    }

    void Key(const char* key) {
        this->Prefix();
        this->WriteEscaped(key, strlen(key));
        this->out += ':';
        if (!this->need_comma.empty()) {
            this->need_comma.back() = false;
        }
    }

    void Null() {
        this->Prefix();
        this->out += "null";
        this->ValueDone();
    }

    void Num(int64_t value) {
        this->Prefix();
        this->out += std::to_string(value);
        this->ValueDone();
    }

    void Bool(bool value) {
        this->Prefix();
        this->out += value ? "true" : "false";
        this->ValueDone();
    }

    // NUL-terminated string.
    void Str(const char* value) {
        if (value == nullptr) {
            this->Null();
            return;
        }
        this->Prefix();
        this->WriteEscaped(value, strlen(value));
        this->ValueDone();
    }

    // Fixed-size field that may be unterminated or never filled.
    void StrN(const char* value, size_t cap) {
        if (value == nullptr) {
            this->Null();
            return;
        }
        this->Str(std::string(value, strnlen(value, cap)).c_str());
    }

    void Hex(const void* data, size_t size) {
        static const char* kDigits = "0123456789abcdef";
        this->Prefix();
        this->out += '"';
        const uint8_t* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < size; i++) {
            this->out += kDigits[bytes[i] >> 4];
            this->out += kDigits[bytes[i] & 0xFu];
        }
        this->out += '"';
        this->ValueDone();
    }

    const std::string& Text() const {
        return this->out;
    }

private:
    void Prefix() {
        if (!this->need_comma.empty() && this->need_comma.back()) {
            this->out += ',';
        }
    }

    void EndContainer() {
        this->need_comma.pop_back();
        this->ValueDone();
    }

    void ValueDone() {
        if (!this->need_comma.empty()) {
            this->need_comma.back() = true;
        }
    }

    // Emits pure ASCII: bytes above 0x7E become \u00XX (latin-1), so the
    // single-byte game text survives the trip untouched.
    void WriteEscaped(const char* text, size_t size) {
        static const char* kDigits = "0123456789abcdef";
        this->out += '"';
        for (size_t i = 0; i < size; i++) {
            uint8_t ch = static_cast<uint8_t>(text[i]);
            if (ch == '"') {
                this->out += "\\\"";
            } else if (ch == '\\') {
                this->out += "\\\\";
            } else if (ch >= 0x20u && ch < 0x7Fu) {
                this->out += static_cast<char>(ch);
            } else {
                this->out += "\\u00";
                this->out += kDigits[ch >> 4];
                this->out += kDigits[ch & 0xFu];
            }
        }
        this->out += '"';
    }

    std::string out;
    std::vector<bool> need_comma;
};

// ============================================================================
// Helpers
// ============================================================================

bool ReadResource(const char* res_path, std::vector<uint8_t>& out) {
    ResArchiveFile file;
    CFileException error;
    if (!file.Open(res_path, CFile::modeRead, &error)) {
        return false;
    }
    ULONGLONG length = file.GetLength();
    out.resize(static_cast<size_t>(length));
    UINT got = 0;
    if (length > 0) {
        got = file.Read(out.data(), static_cast<UINT>(length));
    }
    file.Close();
    out.resize(got);
    return true;
}

// count followed by count * 256 RGB565 entries, exactly what GetPalette indexes.
std::vector<uint8_t> EncodePalette(const CGamePalette* palette) {
    std::vector<uint8_t> bytes;
    if (palette == nullptr || palette->colors == nullptr) {
        return bytes;
    }
    const uint8_t* colors = reinterpret_cast<const uint8_t*>(palette->colors);
    size_t color_bytes = static_cast<size_t>(palette->count) * 256u * 2u;
    uint32_t count = palette->count;
    const uint8_t* count_bytes = reinterpret_cast<const uint8_t*>(&count);
    bytes.insert(bytes.end(), count_bytes, count_bytes + 4);
    bytes.insert(bytes.end(), colors, colors + color_bytes);
    return bytes;
}

bool EndsWith256(const std::string& name) {
    if (name.size() < 4) {
        return false;
    }
    return _stricmp(name.c_str() + name.size() - 4, ".256") == 0;
}

// Collects every .256 below disk_dir, recording it as a resource path.
void CollectSpriteFiles(const std::string& disk_dir, const std::string& res_dir, std::vector<std::string>& out) {
    WIN32_FIND_DATAA find_data;
    HANDLE find = ::FindFirstFileA((disk_dir + "\\*").c_str(), &find_data);
    if (find == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        std::string name = find_data.cFileName;
        if (name == "." || name == "..") {
            continue;
        }
        if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            CollectSpriteFiles(disk_dir + "\\" + name, res_dir + "\\" + name, out);
        } else if (EndsWith256(name)) {
            out.push_back(res_dir + "\\" + name);
        }
    } while (::FindNextFileA(find, &find_data) != FALSE);
    ::FindClose(find);
}

// ============================================================================
// Map snapshot
// ============================================================================

// Object class tags of the snapshot.
enum SnapshotObjectTag : uint8_t {
    kTagBackpack = 1,
    kTagStructure = 2,
    kTagVerticalBridge = 3,
    kTagHorizontalBridge = 4,
    kTagUnit = 5,
    kTagAirUnit = 6,
    kTagGenericBridge = 7,
};

class SnapshotWriter {
public:
    explicit SnapshotWriter(std::vector<uint8_t>& out) : data(out) {}

    void U8(uint8_t value) {
        this->data.push_back(value);
    }

    void U16(uint16_t value) {
        this->Raw(&value, 2);
    }

    void U32(uint32_t value) {
        this->Raw(&value, 4);
    }

    void I8(int8_t value) {
        this->U8(static_cast<uint8_t>(value));
    }

    void I16(int16_t value) {
        this->U16(static_cast<uint16_t>(value));
    }

    void I32(int32_t value) {
        this->U32(static_cast<uint32_t>(value));
    }

    void F32(float value) {
        uint32_t bits = 0;
        memcpy(&bits, &value, 4);
        this->U32(bits);
    }

    void Raw(const void* bytes, size_t size) {
        const uint8_t* src = static_cast<const uint8_t*>(bytes);
        this->data.insert(this->data.end(), src, src + size);
    }

    // String as length + bytes before the NUL. Whatever the editor leaves
    // behind the NUL is not state the other side could reproduce.
    void Str(const char* text, size_t cap) {
        size_t length = strnlen(text, cap);
        this->U32(static_cast<uint32_t>(length));
        this->Raw(text, length);
    }

private:
    std::vector<uint8_t>& data;
};

uint32_t PlayerRef(const MapData& map, const CPlayer* player) {
    if (player == nullptr) {
        return 0;
    }
    for (int32_t i = 0; i < map.players.GetSize(); i++) {
        if (map.players[i] == player) {
            return static_cast<uint32_t>(i + 1);
        }
    }
    return 0;
}

int32_t SackIndex(const MapData& map, const SackData* sack) {
    if (sack == nullptr) {
        return -1;
    }
    for (int32_t i = 0; i < map.sacks.GetSize(); i++) {
        if (map.sacks[i] == sack) {
            return i;
        }
    }
    return -1;
}

void PutEditorItem(SnapshotWriter& w, const EditorItem* item) {
    if (item == nullptr) {
        w.U8(0);
        return;
    }
    w.U8(1);
    w.U16(item->item_id);
    w.U16(item->count);
    w.U8(item->flags_08);
    w.U8(item->flags_09);
    w.Raw(item->pad_0a, sizeof(item->pad_0a));
    w.U32(item->price);
    w.U32(item->effect1);
    w.U32(item->effect2);
}

void PutGameObject(SnapshotWriter& w, const MapData& map, CGameObject* object, bool view_state_valid) {
    w.U16(object->id);
    w.I32(object->x);
    w.I32(object->y);
    w.I32(object->z);
    w.U32(PlayerRef(map, object->player));
    w.I32(object->available_spell_mask);
    w.I32(object->spells);
    w.I32(object->active_spell_effect_mask);
    w.I32(object->type_id);
    // Only units ever get a face; on the others the field is never written.
    w.I32(object->IsKindOf(RUNTIME_CLASS(CUnit)) ? object->face : 0);
    w.I32(object->draw_x);
    w.I32(object->draw_y);
    w.I32(object->walk_cycle_index);

    // Fourteen fields written by UpdateScreenCoords.
    if (view_state_valid) {
        w.I32(object->tile_x);
        w.I32(object->tile_y);
        w.I32(object->grid_min_x);
        w.I32(object->grid_min_y);
        w.I32(object->grid_max_x);
        w.I32(object->grid_max_y);
        w.I32(object->visible);
        w.I32(object->screen_x);
        w.I32(object->screen_y);
        w.I32(object->center_world_x);
        w.I32(object->center_world_y);
        w.I32(object->screen_center_x);
        w.I32(object->screen_center_y);
        w.I32(object->altitude);
    } else {
        for (int32_t i = 0; i < 14; i++) {
            w.I32(0);
        }
    }

    w.I32(object->angle);
    w.I32(object->anim_frame);
    w.I32(object->state);
    w.I32(object->is_blocked);
    w.I32(object->is_selected);
    w.I32(object->group_id);
    w.I32(object->control_group_mask);
    w.U8(object->action);
    w.U8(object->action_dir);
    w.U16(object->action_target);
    w.I32(object->action_x);
    w.I32(object->action_y);
    w.I32(object->action_z);
    w.I32(object->action_phase);
    w.I32(object->move_accum_x);
    w.I32(object->move_accum_y);
    w.I32(object->action_segments);
    w.I32(object->action_spell);
    w.U32(static_cast<uint32_t>(object->word_array.GetSize()));
    for (int32_t i = 0; i < object->word_array.GetSize(); i++) {
        w.U16(object->word_array[i]);
    }
    w.I32(object->turn_angle);
    w.U32(static_cast<uint32_t>(object->items.GetSize()));
    for (int32_t i = 0; i < object->items.GetSize(); i++) {
        PutEditorItem(w, object->items[i]);
    }
    w.I32(object->sack_idx);
    w.Str(object->unit_name, sizeof(object->unit_name));
    w.Str(object->clan_name, sizeof(object->clan_name));
    w.I16(object->hp);
    w.I16(object->hp_regen);
    w.I16(object->max_hp);
    w.I16(object->scan_range);
    w.I16(object->speed);
    w.I16(object->carrying_weight_100g);
    w.I32(object->dirty);
    w.U8(object->active_spell);
}

void PutUnit(SnapshotWriter& w, const CUnit* unit) {
    w.U8(unit->body);
    w.U8(unit->reaction);
    w.U8(unit->mind);
    w.U8(unit->spirit);
    w.I16(unit->mana);
    w.I16(unit->max_mana);
    w.I16(unit->mana_regen);
    w.U8(unit->absorb);
    w.I16(unit->defence);
    w.I16(unit->attack);
    w.U8(unit->damage_min);
    w.U8(unit->damage_spread);
    w.U8(unit->special_stat_kind);
    w.Raw(unit->skill_levels, sizeof(unit->skill_levels));
    w.Raw(unit->magic_protect, sizeof(unit->magic_protect));
    w.U8(unit->unused_133);
    w.U8(unit->unused_134);
    w.I16(unit->unused_135);
    w.U8(unit->corpse_state);
    for (int32_t i = 0; i < 12; i++) {
        PutEditorItem(w, unit->equipment[i]);
    }
    w.U32(unit->unit_flags);
    w.I32(unit->quest_flags);
    w.I32(unit->server_id);
    w.U8(unit->custom_sprites != nullptr ? 1u : 0u);
    w.U8(unit->custom_spritesb != nullptr ? 1u : 0u);
    w.Str(unit->hero_picture, sizeof(unit->hero_picture));
    w.I32(unit->hero_armor_material);
    w.U16(unit->legacy_server_id);
    w.I32(unit->view_range);
}

void PutObject(SnapshotWriter& w, const MapData& map, CGameObject* object, bool view_state_valid) {
    uint8_t tag = kTagStructure;
    if (object->IsKindOf(RUNTIME_CLASS(CBackPack))) {
        tag = kTagBackpack;
    } else if (object->IsKindOf(RUNTIME_CLASS(CVerticalWoodenBridge))) {
        tag = kTagVerticalBridge;
    } else if (object->IsKindOf(RUNTIME_CLASS(CHorisontalWoodenBridge))) {
        tag = kTagHorizontalBridge;
    } else if (object->IsKindOf(RUNTIME_CLASS(CBridge))) {
        tag = kTagGenericBridge;
    } else if (object->IsKindOf(RUNTIME_CLASS(CAirUnit))) {
        tag = kTagAirUnit;
    } else if (object->IsKindOf(RUNTIME_CLASS(CUnit))) {
        tag = kTagUnit;
    }
    w.U8(tag);
    PutGameObject(w, map, object, view_state_valid);

    if (object->IsKindOf(RUNTIME_CLASS(CBridge))) {
        CBridge* bridge = static_cast<CBridge*>(object);
        w.I32(bridge->bridge_width);
        w.I32(bridge->bridge_height);
    }
    if (object->IsKindOf(RUNTIME_CLASS(CUnit))) {
        PutUnit(w, static_cast<CUnit*>(object));
    }
}

void PutLogicItem(SnapshotWriter& w, const LogicItem& item) {
    w.Str(item.name, sizeof(item.name));
    w.I32(item.type_id);
    w.I32(item.id);
    for (int32_t i = 0; i < 10; i++) {
        w.I32(item.values[i]);
    }
    for (int32_t i = 0; i < 10; i++) {
        w.I32(item.param_types[i]);
    }
    for (int32_t i = 0; i < 10; i++) {
        w.Str(item.param_names[i], sizeof(item.param_names[i]));
    }
    w.I32(item.run_once);
}

void PutTextTable(JsonWriter& json, const char* key, const EditorTextFile& table) {
    json.Key(key);
    json.BeginObject();
    json.Key("count");
    json.Num(table.count);
    json.Key("base_idx");
    json.Num(table.base_idx);
    json.Key("lines");
    json.BeginArray();
    for (int32_t i = 0; i < table.count; i++) {
        int32_t line_idx = table.base_idx + i;
        if (table.data != nullptr && line_idx >= 0 && line_idx < g_TextLines.GetSize()) {
            json.Str(g_TextLines[line_idx]);
        } else {
            json.Null();
        }
    }
    json.EndArray();
    json.EndObject();
}

// with_id is false for the script templates, whose id the INI loader never sets.
void PutLogicItemJson(JsonWriter& json, const LogicItem& item, bool with_id) {
    json.BeginObject();
    json.Key("name");
    json.StrN(item.name, sizeof(item.name));
    json.Key("type_id");
    json.Num(item.type_id);
    if (with_id) {
        json.Key("id");
        json.Num(item.id);
    }
    json.Key("values");
    json.BeginArray();
    for (int32_t i = 0; i < 10; i++) {
        json.Num(item.values[i]);
    }
    json.EndArray();
    json.Key("param_types");
    json.BeginArray();
    for (int32_t i = 0; i < 10; i++) {
        json.Num(item.param_types[i]);
    }
    json.EndArray();
    json.Key("param_names");
    json.BeginArray();
    for (int32_t i = 0; i < 10; i++) {
        json.StrN(item.param_names[i], sizeof(item.param_names[i]));
    }
    json.EndArray();
    json.Key("run_once");
    json.Num(item.run_once);
    json.EndObject();
}

} // namespace

// ============================================================================
// Public helpers
// ============================================================================

void Sha256Digest(const void* data, size_t size, uint8_t digest[32]) {
    Sha256 sha;
    sha.Update(data, size);
    sha.Finish(digest);
}

std::string Sha256Hex(const void* data, size_t size) {
    static const char* kDigits = "0123456789abcdef";
    uint8_t digest[32];
    Sha256Digest(data, size, digest);
    std::string hex;
    for (uint32_t i = 0; i < 32u; i++) {
        hex += kDigits[digest[i] >> 4];
        hex += kDigits[digest[i] & 0xFu];
    }
    return hex;
}

bool WriteFileBytes(const char* path, const void* data, size_t size) {
    FILE* file = fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }
    bool ok = true;
    if (size > 0) {
        ok = fwrite(data, 1, size, file) == size;
    }
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

void MakeDirectories(const std::string& path) {
    std::string current;
    for (size_t i = 0; i < path.size(); i++) {
        char ch = path[i];
        if (ch == '/' || ch == '\\') {
            bool is_drive_root = (i == 2 && path[1] == ':');
            bool is_unc_start = (i < 2 && ch == '\\');
            if (current.size() > 0 && !is_drive_root && !is_unc_start) {
                _mkdir(current.c_str());
            }
        }
        current += ch;
    }
    if (current.size() > 0) {
        _mkdir(current.c_str());
    }
}

void BuildMapSnapshot(MapData* map, bool view_state_valid, std::vector<uint8_t>& out) {
    out.clear();
    SnapshotWriter w(out);
    w.Raw("A2MD", 4);
    w.U32(1);
    w.U32(view_state_valid ? 1u : 0u);
    if (map == nullptr) {
        return;
    }

    w.U32(static_cast<uint32_t>(map->version));
    w.I32(map->width);
    w.I32(map->height);
    w.F32(map->sun_angle);
    w.I32(map->time_in_minutes);
    w.I32(map->darkness);
    w.I32(map->contrast);
    w.U32(map->use_tiles);
    w.Str(map->map_name, sizeof(map->map_name));
    w.I32(map->rec_players);
    w.I32(map->level);
    w.I32(map->map_flags);
    w.I32(map->id0_unk2);
    w.Str(map->author, sizeof(map->author));
    w.U32(map->next_id);
    w.U32(map->max_group_id);
    w.I32(map->light_dirty);
    w.U32(PlayerRef(*map, map->self_player));

    int32_t count = map->width * map->height;
    bool has_planes = (map->tiles != nullptr) && (map->heights != nullptr) && (map->objects != nullptr) &&
                     (map->light_map != nullptr) && (map->dyn_light_map != nullptr) && count > 0;
    w.U8(has_planes ? 1u : 0u);
    if (has_planes) {
        w.Raw(map->tiles, static_cast<size_t>(count) * 2u);
        w.Raw(map->heights, static_cast<size_t>(count));
        w.Raw(map->objects, static_cast<size_t>(count));
        w.Raw(map->light_map, static_cast<size_t>(count));
        w.Raw(map->dyn_light_map, static_cast<size_t>(count));
    }

    w.U32(static_cast<uint32_t>(map->players.GetSize()));
    for (int32_t i = 0; i < map->players.GetSize(); i++) {
        CPlayer* player = map->players[i];
        w.I32(player->id);
        w.I32(player->color_idx);
        w.I32(player->money);
        w.Str(player->name, sizeof(player->name));
        w.I32(player->flags);
        // Only the first sixteen entries exist on disk; the array holds
        // thirty-two and the rest are never written.
        w.U32(16);
        for (int32_t d = 0; d < 16; d++) {
            w.U16(d < player->diplomacy.GetSize() ? player->diplomacy[d] : 0);
        }
    }

    std::vector<std::pair<uint16_t, CGameObject*>> objects;
    POSITION it = map->objects_by_id.GetStartPosition();
    while (it != nullptr) {
        uint16_t key = 0;
        CGameObject* object = nullptr;
        map->objects_by_id.GetNextAssoc(it, key, object);
        if (object != nullptr) {
            objects.push_back(std::make_pair(key, object));
        }
    }
    std::sort(objects.begin(), objects.end(),
              [](const std::pair<uint16_t, CGameObject*>& a, const std::pair<uint16_t, CGameObject*>& b) {
                  return a.first < b.first;
              });
    w.U32(static_cast<uint32_t>(objects.size()));
    for (size_t i = 0; i < objects.size(); i++) {
        PutObject(w, *map, objects[i].second, view_state_valid);
    }

    w.U32(static_cast<uint32_t>(map->sacks.GetSize()));
    for (int32_t i = 0; i < map->sacks.GetSize(); i++) {
        SackData* sack = map->sacks[i];
        w.U32(static_cast<uint32_t>(sack->item_ids.GetSize()));
        for (int32_t k = 0; k < sack->item_ids.GetSize(); k++) {
            w.U32(sack->item_ids[k]);
        }
        for (int32_t k = 0; k < sack->effect_indices.GetSize(); k++) {
            w.U32(sack->effect_indices[k]);
        }
        for (int32_t k = 0; k < sack->item_flags.GetSize(); k++) {
            w.U16(sack->item_flags[k]);
        }
        w.U32(sack->owner_id);
        w.I32(sack->x);
        w.I32(sack->y);
        w.I32(sack->money);
    }

    w.U32(static_cast<uint32_t>(map->effects.GetSize()));
    for (int32_t i = 0; i < map->effects.GetSize(); i++) {
        EffectData* effect = map->effects[i];
        w.U32(effect->item_idx);
        w.I32(SackIndex(*map, effect->sack_ptr));
        w.I32(effect->x);
        w.I32(effect->y);
        w.U16(effect->type);
        w.U32(effect->target_id);
        w.U16(effect->spell_id);
        w.U16(effect->spell_strength);
        w.U32(static_cast<uint32_t>(effect->sub_items.GetSize()));
        for (int32_t k = 0; k < effect->sub_items.GetSize(); k++) {
            w.Raw(&effect->sub_items[k], sizeof(EffectSubItem));
        }
    }

    w.U32(static_cast<uint32_t>(map->groups.GetSize()));
    for (int32_t i = 0; i < map->groups.GetSize(); i++) {
        GroupData* group = map->groups[i];
        w.I32(group->group_id);
        w.I32(group->repop_time);
        w.I32(group->flags);
        w.I32(group->instance_id);
    }

    w.U32(static_cast<uint32_t>(map->inns.GetSize()));
    for (int32_t i = 0; i < map->inns.GetSize(); i++) {
        w.U32(map->inns[i]->struct_id);
        w.I32(map->inns[i]->flags);
        w.I32(map->inns[i]->delivery_item_id);
    }

    w.U32(static_cast<uint32_t>(map->shops.GetSize()));
    for (int32_t i = 0; i < map->shops.GetSize(); i++) {
        w.U32(map->shops[i]->struct_id);
        for (int32_t k = 0; k < 20; k++) {
            w.I32(map->shops[i]->data[k]);
        }
    }

    w.U32(static_cast<uint32_t>(map->pointers.GetSize()));
    for (int32_t i = 0; i < map->pointers.GetSize(); i++) {
        w.U32(map->pointers[i]->struct_id);
        w.I32(map->pointers[i]->flags);
        w.I32(map->pointers[i]->instance_id);
    }

    for (int32_t i = 0; i < 7; i++) {
        w.I32(map->global_music[i]);
    }
    w.U32(static_cast<uint32_t>(map->music.GetSize()));
    for (int32_t i = 0; i < map->music.GetSize(); i++) {
        for (int32_t k = 0; k < 7; k++) {
            w.I32(map->music[i]->data[k]);
        }
    }

    w.U32(static_cast<uint32_t>(map->checks.GetCount()));
    for (POSITION it = map->checks.GetHeadPosition(); it != nullptr;) {
        LogicItem* item = map->checks.GetNext(it);
        PutLogicItem(w, *item);
    }
    w.U32(static_cast<uint32_t>(map->instances.GetCount()));
    for (POSITION it = map->instances.GetHeadPosition(); it != nullptr;) {
        LogicItem* item = map->instances.GetNext(it);
        PutLogicItem(w, *item);
    }

    w.U32(static_cast<uint32_t>(map->triggers.GetSize()));
    for (int32_t i = 0; i < map->triggers.GetSize(); i++) {
        TriggerEntry& trigger = map->triggers[i];
        w.Raw(trigger.name, sizeof(trigger.name));
        w.I32(trigger.check1_a);
        w.I32(trigger.check1_b);
        w.I32(trigger.check2_a);
        w.I32(trigger.check2_b);
        w.I32(trigger.check3_a);
        w.I32(trigger.check3_b);
        for (int32_t k = 0; k < 4; k++) {
            w.I32(trigger.inst_ids[k]);
        }
        w.I32(trigger.op1);
        w.I32(trigger.op2);
        w.I32(trigger.op3);
        w.I32(trigger.run_once);
    }
}

// ============================================================================
// Table dumps
// ============================================================================

void DumpGfxTables(const OracleEmitFn& emit) {
    {
        char text[2048];
        int32_t length = snprintf(text, sizeof(text),
                                  "RBitMask=%u\nGBitMask=%u\nBBitMask=%u\nRBitShift=%u\nGBitShift=%u\n"
                                  "BBitShift=%u\nRBits=%u\nGBits=%u\nBBits=%u\nHalfMask=%u\nisLowMemory=%u\n"
                                  "BrightStride=%u\nDeltaR=%u\nDeltaG=%u\nDeltaB=%u\nAmbientLight=%d\n"
                                  "SunLight=%d\nShadowLevel=%d\nShadowLevelB=%d\nSunAngle=%016llx\n"
                                  "ShowTimeOfDay=%d\n",
                                  g_RBitMask, g_GBitMask, g_BBitMask, g_RBitShift, g_GBitShift, g_BBitShift,
                                  g_RBits, g_GBits, g_BBits, g_HalfMask, g_isLowMemory, g_BrightStride,
                                  g_DeltaR, g_DeltaG, g_DeltaB, g_AmbientLight, g_SunLight, g_ShadowLevel,
                                  g_ShadowLevelB, *reinterpret_cast<const unsigned long long*>(&g_SunAngle),
                                  g_ShowTimeOfDay);
        emit("pixel_format.txt", text, static_cast<size_t>(length));
    }
    if (g_BrightLut != nullptr) {
        emit("bright_lut.bin", g_BrightLut, static_cast<size_t>(g_BrightStride) * 17u * 2u);
    }
    emit("slope_table.bin", g_SlopeTable, sizeof(g_SlopeTable));
    emit("rgb565_to32.bin", g_Rgb565To32, sizeof(g_Rgb565To32));
    {
        const uint16_t* ramps[13] = {
            clrsh_Black, clrsh_ShockingBlack, clrsh_TechBlack, clrsh_DullGold, clrsh_CoralRed,
            clrsh_ScreaminGreen, clrsh_Oxley, clrsh_GoldenFizz, clrsh_LuxorGold, clrsh_Cumin,
            clrsh_CharlieBrown, clrsh_CreteToRed, clrsh_ScreamGreenToRed,
        };
        uint16_t colors[13 * 16];
        for (uint32_t r = 0; r < 13u; r++) {
            for (uint32_t i = 0; i < 16u; i++) {
                colors[r * 16u + i] = ramps[r][i];
            }
        }
        emit("font_colors.bin", colors, sizeof(colors));
    }
    emit("human_pal.bin", g_HumanPalData, sizeof(g_HumanPalData));

    char name[64];
    for (int32_t i = 0; i < 32; i++) {
        std::vector<uint8_t> bytes = EncodePalette(g_TerrainPalettes[i]);
        if (!bytes.empty()) {
            snprintf(name, sizeof(name), "terrain_%d.pal", i);
            emit(name, bytes.data(), bytes.size());
        }
    }
    for (int32_t i = 0; i < g_PlayerPalettes.GetSize(); i++) {
        std::vector<uint8_t> bytes = EncodePalette(g_PlayerPalettes[i]);
        if (!bytes.empty()) {
            snprintf(name, sizeof(name), "player_%d.pal", i);
            emit(name, bytes.data(), bytes.size());
        }
    }
    const CGamePalette* ui_palettes[5] = { g_pal_gold, g_pal_paris_daisy, g_pal_black, g_pal_brown_derby,
                                           g_pal_tawny_port };
    const char* ui_names[5] = { "ui_gold", "ui_paris_daisy", "ui_black", "ui_brown_derby", "ui_tawny_port" };
    for (int32_t i = 0; i < 5; i++) {
        std::vector<uint8_t> bytes = EncodePalette(ui_palettes[i]);
        if (!bytes.empty()) {
            snprintf(name, sizeof(name), "%s.pal", ui_names[i]);
            emit(name, bytes.data(), bytes.size());
        }
    }
    {
        std::vector<uint8_t> bytes = EncodePalette(&g_BackpackSprites->palette);
        if (!bytes.empty()) {
            emit("backpack.pal", bytes.data(), bytes.size());
        }
        bytes = EncodePalette(&g_BackpackSpritesB->palette);
        if (!bytes.empty()) {
            emit("backpackb.pal", bytes.data(), bytes.size());
        }
        bytes = EncodePalette(&g_TestIvaBmp->palette);
        if (!bytes.empty()) {
            emit("testiva.pal", bytes.data(), bytes.size());
        }
    }
    // Sheets that are loaded carry their palette table; loadsheet loads more.
    for (int32_t i = 0; i < g_ObjectSpriteFiles.GetSize(); i++) {
        ObjectSpriteFile* sheet_file = g_ObjectSpriteFiles[i];
        if (sheet_file == nullptr || sheet_file->loaded == 0 ||
            sheet_file->sprites == nullptr || sheet_file->spritesb == nullptr) {
            continue;
        }
        snprintf(name, sizeof(name), "object_%d.pal", i);
        std::vector<uint8_t> bytes = EncodePalette(&sheet_file->sprites->palette);
        if (!bytes.empty()) {
            emit(name, bytes.data(), bytes.size());
        }
        bytes = EncodePalette(&sheet_file->spritesb->palette);
        if (!bytes.empty()) {
            snprintf(name, sizeof(name), "object_%db.pal", i);
            emit(name, bytes.data(), bytes.size());
        }
    }
    for (int32_t i = 0; i < g_StructureInfos.GetSize(); i++) {
        StructureInfo* info = g_StructureInfos[i];
        if (info == nullptr || info->loaded == 0) {
            continue;
        }
        snprintf(name, sizeof(name), "struct_%d.pal", i);
        std::vector<uint8_t> bytes = EncodePalette(&info->sprites->palette);
        if (!bytes.empty()) {
            emit(name, bytes.data(), bytes.size());
        }
        bytes = EncodePalette(&info->spritesb->palette);
        if (!bytes.empty()) {
            snprintf(name, sizeof(name), "struct_%db.pal", i);
            emit(name, bytes.data(), bytes.size());
        }
    }
    // Unit palettes are built on first draw (CUnit::Draw); build them the same
    // way so the tables exist without a render.
    for (int32_t i = 0; i < g_UnitInfos.GetSize(); i++) {
        UnitInfo* info = g_UnitInfos[i];
        if (info == nullptr) {
            continue;
        }
        for (int32_t p = 0; p < info->palette_count && p < 8; p++) {
            if (info->palettes[p] == nullptr || info->raw_palettes[p] == nullptr) {
                continue;
            }
            if (info->palettes[p]->colors == nullptr) {
                info->palettes[p]->SetPalette(info->raw_palettes[p], 16, 2, 1);
            }
            snprintf(name, sizeof(name), "unit_%d_p%d.pal", i, p);
            std::vector<uint8_t> bytes = EncodePalette(info->palettes[p]);
            if (!bytes.empty()) {
                emit(name, bytes.data(), bytes.size());
            }
            snprintf(name, sizeof(name), "unit_%d_raw%d.pal", i, p);
            emit(name, info->raw_palettes[p], 0x400);
        }
    }

    // Font metrics: the width tables are the raw .dat resources of LoadFonts.
    const char* font_bases[4] = { "graphics\\font1\\font1", "graphics\\font2\\font2",
                                  "graphics\\font3\\font3", "graphics\\font4\\font4" };
    CGameFont* fonts[4] = { g_font1, g_font2, g_font3, g_font4 };
    std::string font_text;
    std::vector<uint8_t> bytes;
    for (int32_t i = 0; i < 4; i++) {
        snprintf(name, sizeof(name), "%s.dat", font_bases[i]);
        if (ReadResource(name, bytes) && !bytes.empty()) {
            snprintf(name, sizeof(name), "font%d_widths.dat", i + 1);
            emit(name, bytes.data(), bytes.size());
        }
        char line[128];
        snprintf(line, sizeof(line), "font%d space=%d frames=%d\n", i + 1, fonts[i]->space,
                 fonts[i]->bitmap->GetFrameCount());
        font_text += line;
    }
    emit("fonts.txt", font_text.data(), font_text.size());
}

void PutU32ArrayJson(JsonWriter& json, const CArray<uint32_t>& values) {
    json.BeginArray();
    for (int32_t i = 0; i < values.GetSize(); i++) {
        json.Num(values[i]);
    }
    json.EndArray();
}

void DumpAssets(const OracleEmitFn& emit) {
    JsonWriter json;
    json.BeginObject();
    json.Key("build");
    json.Str(g_BuildVersion);

    // Terrain group -> four bitmaps of sixteen 32x32 sub-tiles each.
    json.Key("terrain");
    json.BeginArray();
    for (int32_t i = 0; i < 32; i++) {
        if (g_TerrainTiles[i][0] == nullptr) {
            json.Null();
            continue;
        }
        json.BeginArray();
        for (int32_t v = 0; v < 4; v++) {
            CBmp256* bitmap = g_TerrainTiles[i][v];
            if (bitmap == nullptr) {
                json.Null();
            } else {
                json.BeginArray();
                json.Num(bitmap->GetWidth(0));
                json.Num(bitmap->GetHeight(0));
                json.EndArray();
            }
        }
        json.EndArray();
    }
    json.EndArray();

    json.Key("object_files");
    json.BeginArray();
    for (int32_t i = 0; i < g_ObjectSpriteFiles.GetSize(); i++) {
        json.Str(static_cast<const char*>(g_ObjectSpriteFiles[i]->base_path));
    }
    json.EndArray();

    json.Key("objects");
    json.BeginArray();
    for (int32_t i = 0; i < g_ObjectInfos.GetSize(); i++) {
        ObjectInfo* info = g_ObjectInfos[i];
        if (info == nullptr) {
            json.Null();
            continue;
        }
        json.BeginObject();
        json.Key("index");
        json.Num(i);
        json.Key("id");
        json.Num(info->id);
        json.Key("index_in_array");
        json.Num(info->index_in_array);
        json.Key("file_idx");
        json.Num(info->file_idx);
        json.Key("sprite_idx");
        json.Num(info->sprite_idx);
        json.Key("phases");
        json.Num(info->phases);
        json.Key("width");
        json.Num(info->width);
        json.Key("height");
        json.Num(info->height);
        json.Key("center_x");
        json.Num(info->center_x);
        json.Key("center_y");
        json.Num(info->center_y);
        json.Key("anim_frames");
        PutU32ArrayJson(json, info->anim_frames);
        json.Key("anim_length");
        json.Num(info->anim_length);
        json.Key("fire_object");
        json.Num(info->fire_object);
        json.Key("dead_object");
        json.Num(info->dead_object);
        json.Key("in_map_editor");
        json.Num(info->in_map_editor);
        json.Key("desc_text");
        json.StrN(info->desc_text, sizeof(info->desc_text));
        json.EndObject();
    }
    json.EndArray();

    json.Key("unit_files");
    json.BeginArray();
    for (int32_t i = 0; i < g_UnitSpriteFiles.GetSize(); i++) {
        json.Str(static_cast<const char*>(g_UnitSpriteFiles[i]->base_path));
    }
    json.EndArray();

    // Indexed by unit id, so the array keeps the gaps.
    json.Key("units");
    json.BeginArray();
    for (int32_t i = 0; i < g_UnitInfos.GetSize(); i++) {
        UnitInfo* info = g_UnitInfos[i];
        if (info == nullptr) {
            json.Null();
            continue;
        }
        json.BeginObject();
        json.Key("index");
        json.Num(i);
        json.Key("id");
        json.Num(info->id);
        json.Key("index_in_reg");
        json.Num(info->index_in_reg);
        json.Key("file_idx");
        json.Num(info->file_idx);
        json.Key("sprite_idx");
        json.Num(info->sprite_idx);
        json.Key("move_phases");
        json.Num(info->move_phases);
        json.Key("move_begin_phases");
        json.Num(info->move_begin_phases);
        json.Key("attack_phases");
        json.Num(info->attack_phases);
        json.Key("dying_phases");
        json.Num(info->dying_phases);
        json.Key("bone_phases");
        json.Num(info->bone_phases);
        json.Key("idle_phases");
        json.Num(info->idle_phases);
        json.Key("width");
        json.Num(info->width);
        json.Key("height");
        json.Num(info->height);
        json.Key("center_x");
        json.Num(info->center_x);
        json.Key("center_y");
        json.Num(info->center_y);
        json.Key("move_anim_frames");
        PutU32ArrayJson(json, info->move_anim_frames);
        json.Key("move_anim_length");
        json.Num(info->move_anim_length);
        json.Key("attack_anim_frames");
        PutU32ArrayJson(json, info->attack_anim_frames);
        json.Key("attack_anim_length");
        json.Num(info->attack_anim_length);
        json.Key("idle_anim_frames");
        PutU32ArrayJson(json, info->idle_anim_frames);
        json.Key("idle_anim_length");
        json.Num(info->idle_anim_length);
        json.Key("selection_x1");
        json.Num(info->selection_x1);
        json.Key("selection_y1");
        json.Num(info->selection_y1);
        json.Key("selection_x2");
        json.Num(info->selection_x2);
        json.Key("selection_y2");
        json.Num(info->selection_y2);
        json.Key("dying");
        json.Num(info->dying);
        json.Key("palette_count");
        json.Num(info->palette_count);
        json.Key("raw_palettes");
        json.BeginArray();
        for (int32_t p = 0; p < info->palette_count && p < 8; p++) {
            if (info->raw_palettes[p] == nullptr) {
                json.Null();
            } else {
                json.Hex(info->raw_palettes[p], 0x400);
            }
        }
        json.EndArray();
        json.Key("sounds");
        PutU32ArrayJson(json, info->sounds);
        json.Key("tile_size");
        json.Num(info->tile_size);
        json.Key("projectile");
        json.Num(info->projectile);
        json.Key("info_picture");
        json.StrN(info->info_picture, sizeof(info->info_picture));
        json.Key("shoot_offset");
        PutU32ArrayJson(json, info->shoot_offset);
        json.Key("shoot_delay");
        json.Num(info->shoot_delay);
        json.Key("attack_delay");
        json.Num(info->attack_delay);
        json.Key("z_height");
        json.Num(info->z_height);
        json.Key("flip");
        json.Num(info->flip);
        json.Key("desc_text");
        json.StrN(info->desc_text, sizeof(info->desc_text));
        json.EndObject();
    }
    json.EndArray();

    json.Key("player_palette_count");
    json.Num(g_PlayerPalettes.GetSize());

    // Indexed by structure id, gaps kept.
    json.Key("structures");
    json.BeginArray();
    for (int32_t i = 0; i < g_StructureInfos.GetSize(); i++) {
        StructureInfo* info = g_StructureInfos[i];
        if (info == nullptr) {
            json.Null();
            continue;
        }
        json.BeginObject();
        json.Key("index");
        json.Num(i);
        json.Key("id");
        json.Num(info->id);
        json.Key("tile_width");
        json.Num(info->tile_width);
        json.Key("tile_height");
        json.Num(info->tile_height);
        json.Key("full_height");
        json.Num(info->full_height);
        json.Key("phases");
        json.Num(info->phases);
        json.Key("selection_x1");
        json.Num(info->selection_x1);
        json.Key("selection_y1");
        json.Num(info->selection_y1);
        json.Key("selection_x2");
        json.Num(info->selection_x2);
        json.Key("selection_y2");
        json.Num(info->selection_y2);
        json.Key("shadow_y");
        json.Num(info->shadow_y);
        json.Key("anim_mask");
        json.Str(info->anim_mask);
        json.Key("anim_mask_count");
        json.Num(info->anim_mask_count);
        json.Key("anim_length");
        json.Num(info->anim_length);
        json.Key("anim_frames");
        PutU32ArrayJson(json, info->anim_frames);
        json.Key("picture");
        json.StrN(info->picture, sizeof(info->picture));
        json.Key("indestructible");
        json.Num(info->indestructible);
        json.Key("desc_text");
        json.StrN(info->desc_text, sizeof(info->desc_text));
        json.Key("variable_size");
        json.Num(info->variable_size);
        json.Key("usable");
        json.Num(info->usable);
        json.Key("flat");
        json.Num(info->flat);
        json.Key("light_radius");
        json.Num(info->light_radius);
        json.Key("light_pulse");
        json.Num(info->light_pulse);
        json.Key("base_path");
        json.Str(static_cast<const char*>(info->base_path));
        json.EndObject();
    }
    json.EndArray();

    json.Key("human_templates");
    json.BeginArray();
    for (int32_t i = 0; i < g_HumanTemplates.GetSize(); i++) {
        HumanTemplate* tmpl = g_HumanTemplates[i];
        json.BeginObject();
        json.Key("name");
        json.Str(static_cast<const char*>(tmpl->name));
        json.Key("body");
        json.Num(tmpl->body);
        json.Key("reaction");
        json.Num(tmpl->reaction);
        json.Key("mind");
        json.Num(tmpl->mind);
        json.Key("spirit");
        json.Num(tmpl->spirit);
        json.Key("health_max");
        json.Num(tmpl->health_max);
        json.Key("mana_max");
        json.Num(tmpl->mana_max);
        json.Key("speed");
        json.Num(tmpl->speed);
        json.Key("rotation_speed");
        json.Num(tmpl->rotation_speed);
        json.Key("scan_range");
        json.Num(tmpl->scan_range);
        json.Key("defence");
        json.Num(tmpl->defence);
        json.Key("skill_unarmed");
        json.Num(tmpl->skill_unarmed);
        json.Key("skills");
        json.BeginArray();
        for (int32_t k = 0; k < 5; k++) {
            json.Num(tmpl->skills[k]);
        }
        json.EndArray();
        json.Key("type_id");
        json.Num(tmpl->type_id);
        json.Key("face");
        json.Num(tmpl->face);
        json.Key("gender");
        json.Num(tmpl->gender);
        json.Key("charge");
        json.Num(tmpl->charge);
        json.Key("relax");
        json.Num(tmpl->relax);
        json.Key("token_size");
        json.Num(tmpl->token_size);
        json.Key("movement_type");
        json.Num(tmpl->movement_type);
        json.Key("dying_time");
        json.Num(tmpl->dying_time);
        json.Key("server_id");
        json.Num(tmpl->server_id);
        json.Key("known_spells");
        json.Str(static_cast<const char*>(tmpl->known_spells));
        json.Key("equipped_items");
        json.Str(static_cast<const char*>(tmpl->equipped_items));
        json.EndObject();
    }
    json.EndArray();

    json.Key("monster_templates");
    json.BeginArray();
    for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); i++) {
        MonsterTemplate* tmpl = g_MonsterTemplates[i];
        json.BeginObject();
        json.Key("name");
        json.Str(static_cast<const char*>(tmpl->name));
        json.Key("body");
        json.Num(tmpl->body);
        json.Key("reaction");
        json.Num(tmpl->reaction);
        json.Key("mind");
        json.Num(tmpl->mind);
        json.Key("spirit");
        json.Num(tmpl->spirit);
        json.Key("health_max");
        json.Num(tmpl->health_max);
        json.Key("health_regeneration");
        json.Num(tmpl->health_regeneration);
        json.Key("mana_max");
        json.Num(tmpl->mana_max);
        json.Key("mana_regeneration");
        json.Num(tmpl->mana_regeneration);
        json.Key("speed");
        json.Num(tmpl->speed);
        json.Key("rotation_speed");
        json.Num(tmpl->rotation_speed);
        json.Key("vision");
        json.Num(tmpl->vision);
        json.Key("physical_min");
        json.Num(tmpl->physical_min);
        json.Key("physical_max");
        json.Num(tmpl->physical_max);
        json.Key("attack_type");
        json.Str(static_cast<const char*>(tmpl->attack_type));
        json.Key("attack");
        json.Num(tmpl->attack);
        json.Key("defence");
        json.Num(tmpl->defence);
        json.Key("absorption");
        json.Num(tmpl->absorption);
        json.Key("charge");
        json.Num(tmpl->charge);
        json.Key("relax");
        json.Num(tmpl->relax);
        json.Key("protection_magic");
        json.BeginArray();
        for (int32_t k = 0; k < 5; k++) {
            json.Num(tmpl->protection_magic[k]);
        }
        json.EndArray();
        json.Key("protection_physical");
        json.BeginArray();
        for (int32_t k = 0; k < 5; k++) {
            json.Num(tmpl->protection_physical[k]);
        }
        json.EndArray();
        json.Key("type_id");
        json.Num(tmpl->type_id);
        json.Key("face");
        json.Num(tmpl->face);
        json.Key("token_size");
        json.Num(tmpl->token_size);
        json.Key("movement_type");
        json.Num(tmpl->movement_type);
        json.Key("dying_time");
        json.Num(tmpl->dying_time);
        json.Key("withdraw");
        json.Num(tmpl->withdraw);
        json.Key("wimpy");
        json.Num(tmpl->wimpy);
        json.Key("see_invisible");
        json.Num(tmpl->see_invisible);
        json.Key("experience");
        json.Num(tmpl->experience);
        json.Key("treasure_gold");
        json.Num(tmpl->treasure_gold);
        json.Key("treasure_gold_min");
        json.Num(tmpl->treasure_gold_min);
        json.Key("treasure_gold_max");
        json.Num(tmpl->treasure_gold_max);
        json.Key("treasure_item");
        json.Num(tmpl->treasure_item);
        json.Key("treasure_item_min");
        json.Num(tmpl->treasure_item_min);
        json.Key("treasure_item_max");
        json.Num(tmpl->treasure_item_max);
        json.Key("treasure_item_mask");
        json.Num(tmpl->treasure_item_mask);
        json.Key("not_used_0");
        json.Num(tmpl->not_used_0);
        json.Key("not_used_1");
        json.Num(tmpl->not_used_1);
        json.Key("power");
        json.Num(tmpl->power);
        json.Key("spell1_name");
        json.Str(static_cast<const char*>(tmpl->spell1_name));
        json.Key("spell_probability1");
        json.Num(tmpl->spell_probability1);
        json.Key("spell2_name");
        json.Str(static_cast<const char*>(tmpl->spell2_name));
        json.Key("spell_probability2");
        json.Num(tmpl->spell_probability2);
        json.Key("spell3_name");
        json.Str(static_cast<const char*>(tmpl->spell3_name));
        json.Key("spell_probability3");
        json.Num(tmpl->spell_probability3);
        json.Key("spell_power");
        json.Num(tmpl->spell_power);
        json.Key("server_id");
        json.Num(tmpl->server_id);
        json.Key("known_spells");
        json.Str(static_cast<const char*>(tmpl->known_spells));
        json.Key("skill_fire");
        json.Num(tmpl->skill_fire);
        json.Key("skill_water");
        json.Num(tmpl->skill_water);
        json.Key("skill_air");
        json.Num(tmpl->skill_air);
        json.Key("skill_earth");
        json.Num(tmpl->skill_earth);
        json.Key("skill_astral");
        json.Num(tmpl->skill_astral);
        json.Key("equipped_items");
        json.Str(static_cast<const char*>(tmpl->equipped_items));
        json.EndObject();
    }
    json.EndArray();

    json.Key("instant_templates");
    json.BeginArray();
    for (int32_t i = 0; i < g_InstantTemplates.GetSize(); i++) {
        PutLogicItemJson(json, *g_InstantTemplates[i], false);
    }
    json.EndArray();
    json.Key("check_templates");
    json.BeginArray();
    for (int32_t i = 0; i < g_CheckTemplates.GetSize(); i++) {
        PutLogicItemJson(json, *g_CheckTemplates[i], false);
    }
    json.EndArray();

    json.Key("defaults");
    json.BeginObject();
    json.Key("inn");
    json.BeginObject();
    json.Key("struct_id");
    json.Num(g_DefaultInn.struct_id);
    json.Key("flags");
    json.Num(g_DefaultInn.flags);
    json.Key("delivery_item_id");
    json.Num(g_DefaultInn.delivery_item_id);
    json.EndObject();
    json.Key("pointer");
    json.BeginObject();
    json.Key("struct_id");
    json.Num(g_DefaultPointer.struct_id);
    json.Key("flags");
    json.Num(g_DefaultPointer.flags);
    json.Key("instance_id");
    json.Num(g_DefaultPointer.instance_id);
    json.EndObject();
    json.Key("shop");
    json.BeginObject();
    json.Key("struct_id");
    json.Num(g_DefaultShop.struct_id);
    json.Key("data");
    json.BeginArray();
    for (int32_t k = 0; k < 20; k++) {
        json.Num(g_DefaultShop.data[k]);
    }
    json.EndArray();
    json.EndObject();
    json.EndObject();

    // Sorted by id: the MFC map iterates in hash order.
    struct ItemNameRow {
        uint16_t id;
        const char* server_name;
        const char* display_name;
    };
    std::vector<ItemNameRow> item_rows;
    POSITION it = g_ItemNameMap.GetStartPosition();
    while (it != nullptr) {
        uint16_t id = 0;
        void* server_name = nullptr;
        g_ItemNameMap.GetNextAssoc(it, id, server_name);
        void* display_name = nullptr;
        g_ItemDisplayNameMap.Lookup(id, display_name);
        item_rows.push_back(ItemNameRow{ id, static_cast<const char*>(server_name),
                                         static_cast<const char*>(display_name) });
    }
    std::sort(item_rows.begin(), item_rows.end(),
              [](const ItemNameRow& a, const ItemNameRow& b) { return a.id < b.id; });
    json.Key("item_names");
    json.BeginArray();
    for (size_t i = 0; i < item_rows.size(); i++) {
        json.BeginArray();
        json.Num(item_rows[i].id);
        json.Str(item_rows[i].server_name);
        json.Str(item_rows[i].display_name);
        json.EndArray();
    }
    json.EndArray();

    json.Key("text_tables");
    json.BeginObject();
    PutTextTable(json, "main", g_MainText);
    PutTextTable(json, "heropicture", g_HeroPictureText);
    PutTextTable(json, "itemserv", g_ItemNameText);
    PutTextTable(json, "itemname", g_ItemDisplayNameText);
    json.EndObject();

    json.EndObject();
    emit("assets.json", json.Text().data(), json.Text().size());
}

void DumpSpriteTables(const OracleEmitFn& emit) {
    JsonWriter json;
    json.BeginObject();
    json.Key("root");
    json.Str("data\\graphics");

    std::vector<std::string> files;
    if (::GetFileAttributesA("data\\graphics") != INVALID_FILE_ATTRIBUTES) {
        CollectSpriteFiles("data\\graphics", "graphics", files);
    }
    std::sort(files.begin(), files.end());
    json.Key("file_count");
    json.Num(static_cast<int64_t>(files.size()));

    json.Key("files");
    json.BeginArray();
    std::vector<uint8_t> bytes;
    for (size_t f = 0; f < files.size(); f++) {
        std::string path = files[f];
        for (size_t i = 0; i < path.size(); i++) {
            if (path[i] == '\\') {
                path[i] = '/';
            }
        }

        json.BeginObject();
        json.Key("path");
        json.Str(path.c_str());
        if (!ReadResource(files[f].c_str(), bytes) || bytes.size() < 4) {
            json.Key("read_ok");
            json.Bool(false);
            json.EndObject();
            continue;
        }

        // Same walk as the CSprite256 constructor: the optional 1024-byte
        // palette comes first, then {u32 width, u32 height, u32 datasize} + data
        // per frame. The constructor does not bounds check; this does.
        size_t size = bytes.size();
        uint32_t trailer = static_cast<uint32_t>(bytes[size - 4]) |
                           (static_cast<uint32_t>(bytes[size - 3]) << 8) |
                           (static_cast<uint32_t>(bytes[size - 2]) << 16) |
                           (static_cast<uint32_t>(bytes[size - 1]) << 24);
        bool has_palette = (trailer & 0x80000000u) != 0;
        uint32_t frame_count = trailer & 0x7FFFFFFFu;
        size_t pos = has_palette ? 0x400 : 0;
        bool walk_ok = true;

        json.Key("read_ok");
        json.Bool(true);
        json.Key("size");
        json.Num(static_cast<int64_t>(size));
        json.Key("palette");
        json.Bool(has_palette);
        json.Key("frames_count");
        json.Num(frame_count);
        json.Key("frames");
        json.BeginArray();
        for (uint32_t i = 0; i < frame_count; i++) {
            if (!walk_ok || pos + 12 > size) {
                walk_ok = false;
                break;
            }
            uint32_t frame[3];
            for (uint32_t k = 0; k < 3; k++) {
                size_t at = pos + k * 4;
                frame[k] = static_cast<uint32_t>(bytes[at]) | (static_cast<uint32_t>(bytes[at + 1]) << 8) |
                           (static_cast<uint32_t>(bytes[at + 2]) << 16) |
                           (static_cast<uint32_t>(bytes[at + 3]) << 24);
            }
            json.BeginArray();
            json.Num(frame[0]);
            json.Num(frame[1]);
            json.Num(frame[2]);
            json.EndArray();
            pos += 12 + static_cast<size_t>(frame[2]);
            if (pos > size) {
                walk_ok = false;
            }
        }
        json.EndArray();
        json.Key("walk_ok");
        json.Bool(walk_ok);
        json.Key("trailing_bytes");
        json.Num(walk_ok ? static_cast<int64_t>(size - pos) : -1);
        json.EndObject();
    }
    json.EndArray();
    json.EndObject();
    emit("sprite_tables.json", json.Text().data(), json.Text().size());
}
