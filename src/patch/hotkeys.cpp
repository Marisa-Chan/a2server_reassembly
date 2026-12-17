// Tangar custom hotkeys, ported from a2mgr hotkey.cpp (see hotkeys.h for the
// feature summary). Queries MainWindow / VisPlayingArea / CGameSession directly
// rather than caching pointers or parse buffers from hook sites.

#include "hotkeys.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include "../game_app.h"
#include "../gfx.h"
#include "../gameobj.h"
#include "../main_window.h"
#include "../mouse.h"
#include "../vis_inventory.h"
#include "../vis_playing_area.h"
#include "client_config.h"

namespace tangar_hotkeys {

namespace {

// Each action is the retail virtual key whose switch case in MainWindow::OnKeyDown
// or VisPlayingArea::OnKeyDown implements it.
enum class Action : uint32_t {
    NONE = 0,

    // Top-level actions (MainWindow::OnKeyDown).
    HELP = VK_F1,
    DIPLOMACY = VK_F3, // diplomacy in MP, load game in SP

    // Unit order actions (VisPlayingArea::OnKeyDown, no Ctrl).
    // CAST, STAND_STILL, and STAND_GROUND also double as Ctrl+<key> global toggles.
    ATTACK = 'A',
    CAST = 'C',         // Ctrl+C: toggle message colors
    DEFEND = 'D',
    GUARD = 'G',
    STAND_STILL = 'L',  // do not attack; Ctrl+L: toggle flying damage
    MOVE = 'M',
    PICKUP_SACKS = 'P', // pick up all sacks (heroes only)
    RETREAT = 'R',
    SWARM = 'S',        // move & attack
    STAND_GROUND = 'T', // Ctrl+T: toggle network statistics

    // Global actions (VisPlayingArea::OnKeyDown).
    TOGGLE_SPELLBOOK = 'B',
    SELECT_ALL_UNITS = 'E',
    CYCLE_FORMATION = 'F',           // Ctrl+F: change formation mode
    TOGGLE_HEALTH = 'H',             // Ctrl+H: show health on/off
    TOGGLE_INVENTORY = 'I',
    TOGGLE_CLAN_NAMES = 'K',         // Ctrl+K: show player names and clans on/off
    TOGGLE_DAY_NIGHT = 'N',          // Ctrl+N: day/night changes on/off
    TOGGLE_SMOOTHING = 'O',          // Ctrl+O: smoothing on/off
    HURT_SELF_OR_AUTOCAST = 'U',     // U: hurt self; Ctrl+U: change autocasting mode
    QUEST_LOG_OR_RETREAT_MODE = 'W', // W: quest log; Ctrl+W: change retreat (wimpy) mode
};

// Minimal byte-buffer stream (the used subset of a2mgr lib/serialize.hpp).
class BinaryStream {
public:
    bool LoadFromFile(const std::string& filename) {
        FILE* f = fopen(filename.c_str(), "rb");
        if (f == nullptr) {
            return false;
        }
        fseek(f, 0, SEEK_END);
        long len = ftell(f);
        fseek(f, 0, SEEK_SET);
        buffer.resize((size_t)len);
        if (len != 0 && fread(&buffer[0], 1, (size_t)len, f) != (size_t)len) {
            fclose(f);
            buffer.clear();
            return false;
        }
        fclose(f);
        pos = 0;
        return true;
    }

    bool SaveToFile(const std::string& filename) {
        FILE* f = fopen(filename.c_str(), "wb");
        if (f == nullptr) {
            return false;
        }
        bool ok = buffer.empty() || fwrite(&buffer[0], 1, buffer.size(), f) == buffer.size();
        fclose(f);
        return ok;
    }

    bool EndOfStream() {
        return pos >= buffer.size();
    }

    uint32_t ReadUInt32() {
        uint32_t v = 0;
        ReadData(&v, sizeof(v));
        return v;
    }

    int32_t ReadInt32() {
        return (int32_t)ReadUInt32();
    }

    void ReadData(void* where, uint32_t size) {
        if (pos >= buffer.size()) {
            return;
        }
        uint32_t avail = (uint32_t)buffer.size() - pos;
        if (size > avail) {
            size = avail;
        }
        if (size > 0) {
            memcpy(where, &buffer[pos], size);
            pos += size;
        }
    }

    void WriteUInt32(uint32_t v) {
        const uint8_t* p = (const uint8_t*)&v;
        buffer.insert(buffer.end(), p, p + sizeof(v));
    }

    void WriteData(const void* what, uint32_t size) {
        const uint8_t* p = (const uint8_t*)what;
        buffer.insert(buffer.end(), p, p + size);
    }

private:
    std::vector<uint8_t> buffer;
    uint32_t pos = 0;
};

std::unordered_map<int, std::string> CreateLabels() {
    std::unordered_map<int, std::string> result{
        {VK_BACK, "BACK"},
        {VK_TAB, "TAB"},
        {VK_INSERT, "INS"},
        {VK_DELETE, "DEL"},
        {VK_HOME, "HOME"},
        {VK_END, "END"},
        {VK_OEM_PLUS, "="},
        {VK_OEM_MINUS, "-"},
        {VK_OEM_COMMA, ","},
        {VK_OEM_PERIOD, "."},
        {VK_OEM_1, ";"},
        {VK_OEM_2, "/"},
        {VK_OEM_3, "~~"},
        {VK_OEM_4, "["},
        {VK_OEM_5, "\\"},
        {VK_OEM_6, "]"},
        {VK_OEM_7, "\""},
        {VK_MULTIPLY, "NUM *"},
        {VK_ADD, "NUM +"},
        {VK_SUBTRACT, "NUM -"},
        {VK_DECIMAL, "NUM ."},
        {VK_DIVIDE, "NUM /"},
    };

    for (int key = VK_F1; key <= VK_F24; ++key) {
        result[key] = "F" + std::to_string(key - VK_F1 + 1);
    }

    for (char key = 'A'; key <= 'Z'; ++key) {
        result[key] = std::string(1, key);
    }

    for (char key = VK_NUMPAD0; key <= VK_NUMPAD9; ++key) {
        result[key] = "NUM " + std::to_string(key - VK_NUMPAD0);
    }

    // Numbers are not supported on purpose: setting a number hotkey would need to
    // remove the corresponding control-group mapping first.

    return result;
}

const std::map<std::string, Action> alias_names = {
    {"help", Action::HELP},
    {"diplomacy", Action::DIPLOMACY},
    {"a", Action::ATTACK},
    {"c", Action::CAST},
    {"d", Action::DEFEND},
    {"g", Action::GUARD},
    {"l", Action::STAND_STILL},
    {"m", Action::MOVE},
    {"p", Action::PICKUP_SACKS},
    {"r", Action::RETREAT},
    {"s", Action::SWARM},
    {"t", Action::STAND_GROUND},
    {"b", Action::TOGGLE_SPELLBOOK},
    {"e", Action::SELECT_ALL_UNITS},
    {"f", Action::CYCLE_FORMATION},
    {"h", Action::TOGGLE_HEALTH},
    {"i", Action::TOGGLE_INVENTORY},
    {"k", Action::TOGGLE_CLAN_NAMES},
    {"n", Action::TOGGLE_DAY_NIGHT},
    {"o", Action::TOGGLE_SMOOTHING},
    {"u", Action::HURT_SELF_OR_AUTOCAST},
    {"w", Action::QUEST_LOG_OR_RETREAT_MODE},
};

int KeyFromName(const std::string& name) {
    if (name.length() == 1 && 'a' <= name[0] && name[0] <= 'z') {
        return toupper((unsigned char)name[0]);
    }
    if (name[0] == 'f') {
        int f_key = atoi(&name[1]);
        if (1 <= f_key && f_key <= 24) {
            return VK_F1 + f_key - 1;
        }
    } else if (name == "backspace") {
        return VK_BACK;
    } else if (name == "tab") {
        return VK_TAB;
    } else if (name == "ins" || name == "insert") {
        return VK_INSERT;
    } else if (name == "del" || name == "delete") {
        return VK_DELETE;
    } else if (name == "home") {
        return VK_HOME;
    } else if (name == "end") {
        return VK_END;
    } else if (name.length() == 4 && name.compare(0, 3, "num") == 0) {
        if ('0' <= name[3] && name[3] <= '9') {
            return VK_NUMPAD0 + name[3] - '0';
        }
        switch (name[3]) {
            case '*':
                return VK_MULTIPLY;
            case '+':
                return VK_ADD;
            case '-':
                return VK_SUBTRACT;
            case '.':
                return VK_DECIMAL;
            case '/':
                return VK_DIVIDE;
        }
    } else if (name.length() == 1) {
        switch (name[0]) {
            case '=':
                return VK_OEM_PLUS;
            case '-':
                return VK_OEM_MINUS;
            case ',':
                return VK_OEM_COMMA;
            case '.':
                return VK_OEM_PERIOD;
            case ';':
            case ':':
                return VK_OEM_1;
            case '/':
                return VK_OEM_2;
            case '`':
            case '~':
                return VK_OEM_3;
            case '[':
            case '{':
                return VK_OEM_4;
            case '\\':
                return VK_OEM_5;
            case ']':
            case '}':
                return VK_OEM_6;
            case '"':
            case '\'':
                return VK_OEM_7;
            case '+':
                return VK_ADD; // `+` means `num+`
        }
    }
    return 0;
}

bool LoadHotkeysFile(BinaryStream& stream, std::unordered_map<int, std::unique_ptr<UserShortcut>>& new_hotkeys) {
    if (stream.ReadUInt32() != 0xCC795074) {
        return false;
    }

    uint32_t total_hotkeys = stream.ReadUInt32();

    // 2560 bytes is overkill (a shortcut is 8 bytes + payload, at most 13 magic
    // properties), but the retail client allocates this much, so keep it.
    uint8_t buffer[2560];

    for (uint32_t i = 0; i < total_hotkeys; ++i) {
        if (stream.EndOfStream()) {
            return false;
        }

        int32_t key = stream.ReadInt32();
        uint32_t size = stream.ReadUInt32();
        if (size > sizeof(buffer)) {
            return false;
        }
        memset(buffer, 0, sizeof(buffer));
        stream.ReadData(buffer, size);

        new_hotkeys[key].reset(new UserShortcut());
        uint8_t* buf = buffer;
        new_hotkeys[key]->LoadFromBuffer(&buf);
    }

    return true;
}

std::unordered_map<int, std::string> labels = CreateLabels();
std::map<int, Action> aliases;
std::unordered_map<int, std::unique_ptr<UserShortcut>> custom_hotkeys;
std::optional<uint32_t> custom_hotkeys_loaded_for;

uint32_t GetCurrentCharacterId() {
    MainWindow* wnd = GetMainWindow();
    if (wnd == nullptr || wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        return 0;
    }
    return (uint32_t)wnd->m_GameSession.sessionKeyPart1;
}

void LoadCustomHotkeys() {
    uint32_t id1 = GetCurrentCharacterId();
    if (custom_hotkeys_loaded_for.has_value() && *custom_hotkeys_loaded_for == id1) {
        return;
    }

    BinaryStream stream;
    char filename[64];
    sprintf(filename, "hotkey.%u.a2key", id1);

    if (!stream.LoadFromFile(filename)) {
        // File doesn't exist, so no hotkeys are defined.
        custom_hotkeys.clear();
        custom_hotkeys_loaded_for = id1;
        return;
    }

    std::unordered_map<int, std::unique_ptr<UserShortcut>> new_hotkeys;
    if (!LoadHotkeysFile(stream, new_hotkeys)) {
        LogMessage("Failed to load hotkeys!");
        custom_hotkeys.clear();
        custom_hotkeys_loaded_for = id1;
        return;
    }

    custom_hotkeys = std::move(new_hotkeys);
    custom_hotkeys_loaded_for = id1;
}

void SaveCustomHotkeys() {
    // Signature (4), hotkey count (4), then per hotkey: key (4), serialized
    // shortcut size (4), serialized shortcut bytes (retail UserShortcut format).
    BinaryStream stream;

    stream.WriteUInt32(0xCC795074);
    stream.WriteUInt32((uint32_t)custom_hotkeys.size());

    uint8_t buffer[2560];

    for (auto it = custom_hotkeys.begin(); it != custom_hotkeys.end(); ++it) {
        stream.WriteUInt32((uint32_t)it->first);
        uint8_t* buf = buffer;
        uint32_t size = (uint32_t)it->second->ToBuffer(&buf);
        stream.WriteUInt32(size);
        stream.WriteData(buffer, size);
    }

    uint32_t id1 = GetCurrentCharacterId();
    char filename[64];
    sprintf(filename, "hotkey.%u.a2key", id1);

    if (!stream.SaveToFile(filename)) {
        LogMessage("Failed to save hotkeys!");
    }
}

bool IsTyping() {
    MainWindow* wnd = GetMainWindow();
    return wnd != nullptr && wnd->console_active != 0;
}

bool AllowedWhileTyping(int key) {
    return (VK_F1 <= key && key <= VK_F24) || key == VK_INSERT || key == VK_DELETE || key == VK_HOME || key == VK_END;
}

bool HotkeysAvailable() {
    MainWindow* wnd = GetMainWindow();
    return wnd != nullptr && wnd->vis_map_context != nullptr
        && wnd->dialogsMask == DIALOG_MASK_INGAME
        && wnd->vis_map_context->scenario != nullptr;
}

bool IsUnitSelected() {
    MainWindow* wnd = GetMainWindow();
    if (wnd == nullptr || wnd->vis_map_context == nullptr) {
        return false;
    }
    VisPlayingArea* map = wnd->vis_map_context;
    return g_kbControlState == 0 && map->selected_object_count != 0
        && (map->selection_flags & VisPlayingArea::SEL_NON_CONTROLLABLE) == 0;
}

bool IsTopLevelAction(Action action) {
    return action == Action::DIPLOMACY || action == Action::HELP;
}

bool MaybeUnitAction(Action action) {
    return action == Action::ATTACK || action == Action::CAST || action == Action::DEFEND
        || action == Action::GUARD || action == Action::STAND_STILL || action == Action::MOVE
        || action == Action::PICKUP_SACKS || action == Action::RETREAT || action == Action::SWARM
        || action == Action::STAND_GROUND;
}

bool MaybeGlobalAction(Action action) {
    // CAST ('C'), STAND_STILL ('L'), and STAND_GROUND ('T') also act as global
    // Ctrl+<key> toggles when no controllable unit order applies.
    return action == Action::TOGGLE_SPELLBOOK || action == Action::CAST || action == Action::SELECT_ALL_UNITS
        || action == Action::CYCLE_FORMATION || action == Action::TOGGLE_HEALTH || action == Action::TOGGLE_INVENTORY
        || action == Action::TOGGLE_CLAN_NAMES || action == Action::STAND_STILL || action == Action::TOGGLE_DAY_NIGHT
        || action == Action::TOGGLE_SMOOTHING || action == Action::STAND_GROUND || action == Action::HURT_SELF_OR_AUTOCAST
        || action == Action::QUEST_LOG_OR_RETREAT_MODE;
}

bool SpellBookOpen() {
    MainWindow* wnd = GetMainWindow();
    return wnd != nullptr && wnd->vis_map_context != nullptr && wnd->vis_map_context->IsBookOpen() != 0;
}

bool SpellHighlighted() {
    MainWindow* wnd = GetMainWindow();
    return wnd != nullptr && wnd->vis_spellbook != nullptr && wnd->vis_spellbook->pressed >= 0;
}

bool MouseOverMagic() {
    MainWindow* wnd = GetMainWindow();
    if (wnd == nullptr || wnd->vis_spellbook == nullptr) {
        return false;
    }

    Point cursor = g_mousept.pos;
    return wnd->vis_spellbook->HitTestSpellCell(&cursor) >= 0;
}

bool InventoryOpen() {
    MainWindow* wnd = GetMainWindow();
    return wnd != nullptr && wnd->vis_map_context != nullptr && wnd->vis_map_context->IsBagOpen() != 0;
}

bool MouseOverItem() {
    MainWindow* wnd = GetMainWindow();
    if (wnd == nullptr || wnd->vis_invtype1 == nullptr) {
        return false;
    }

    VisBagInventory* inv = wnd->vis_invtype1;
    Rect screen_rect = inv->ClientRectToScreen(inv->rect);
    if (!screen_rect.PtInRect(g_mousept.pos)) {
        return false;
    }

    return inv->GetSlotAt({g_mousept.pos.x, -g_mousept.pos.y}) >= 0;
}

UserShortcut* NewCustomHotkey(int key) {
    custom_hotkeys[key].reset(new UserShortcut());
    return custom_hotkeys[key].get();
}

} // namespace

void ParseAlias(const std::string& name, const std::string& action) {
    if (name.empty()) {
        return;
    }

    int key = KeyFromName(name);
    if (key == 0) {
        return;
    }

    auto it = alias_names.find(action);
    if (it == alias_names.end()) {
        return;
    }
    aliases[key] = it->second;
}

const char* Label(int key) {
    auto it = labels.find(key);
    if (it != labels.end()) {
        return it->second.c_str();
    }
    return "";
}

UserShortcut* LookupHotkey(int key) {
    if (labels.count(key) == 0 || GetMainWindow() == nullptr) {
        return nullptr;
    }

    if (IsTyping() && !AllowedWhileTyping(key)) {
        return nullptr;
    }

    LoadCustomHotkeys();

    auto it = custom_hotkeys.find(key);
    if (it != custom_hotkeys.end() && it->second->kind != 0) {
        return it->second.get();
    }

    return nullptr;
}

bool ShouldHandleHotkey(int key) {
    if (labels.count(key) == 0 || !HotkeysAvailable()) {
        return false;
    }

    if (g_kbShiftState != 0 || g_kbControlState != 0) {
        if (IsTyping() && !AllowedWhileTyping(key)) {
            return false;
        }

        if (g_kbControlState != 0) {
            // Bind to the spell under the cursor / highlighted spell.
            return SpellBookOpen() && (SpellHighlighted() || MouseOverMagic()) && key != 'A';
        }
        // Bind to the item under the cursor.
        return InventoryOpen() && MouseOverItem();
    }

    return LookupHotkey(key) != nullptr;
}

int HandleAliasKey(int key) {
    auto it = aliases.find(key);
    if (it == aliases.end() || it->second == Action::NONE) {
        return 0;
    }

    if (!HotkeysAvailable() || (IsTyping() && !AllowedWhileTyping(key))) {
        return 0;
    }

    if (IsUnitSelected() && MaybeUnitAction(it->second)) {
        return (int)it->second;
    }

    if (MaybeGlobalAction(it->second)) {
        return (int)it->second;
    }

    return 0;
}

void ItemHotkeySet(int key, TokenEntry* entry) {
    LoadCustomHotkeys();

    UserShortcut* hotkey = LookupHotkey(key);
    if (hotkey == nullptr) {
        hotkey = NewCustomHotkey(key);
    }

    if (hotkey->MatchesItem(entry) != 0) {
        // Same item: pressing the key again clears the binding.
        custom_hotkeys.erase(key);
    } else {
        hotkey->SetItem(entry);

        std::vector<int> drop;
        for (auto it = custom_hotkeys.begin(); it != custom_hotkeys.end(); ++it) {
            if (it->first == key) {
                continue;
            }
            if (it->second != nullptr && it->second->MatchesItem(entry) != 0) {
                drop.push_back(it->first);
            }
        }
        for (size_t i = 0; i < drop.size(); ++i) {
            custom_hotkeys.erase(drop[i]);
        }
    }

    SaveCustomHotkeys();
}

void SpellHotkeySet(int key, short spell_number) {
    LoadCustomHotkeys();

    UserShortcut* hotkey = LookupHotkey(key);
    if (hotkey == nullptr) {
        hotkey = NewCustomHotkey(key);
    }

    // Same encoding as UserShortcut::SetSpell (41E323).
    hotkey->kind = 1;
    hotkey->item_id = (uint16_t)spell_number;

    std::vector<int> drop;
    for (auto it = custom_hotkeys.begin(); it != custom_hotkeys.end(); ++it) {
        if (it->first == key) {
            continue;
        }
        if (it->second != nullptr && it->second->kind == 1 && it->second->item_id == (uint16_t)spell_number) {
            drop.push_back(it->first);
        }
    }
    for (size_t i = 0; i < drop.size(); ++i) {
        custom_hotkeys.erase(drop[i]);
    }

    SaveCustomHotkeys();
}

void DrawItemHotkeyLabels(int x1, int y, int bag_position, TokenEntry* entry) {
    LoadCustomHotkeys();

    for (auto it = custom_hotkeys.begin(); it != custom_hotkeys.end(); ++it) {
        UserShortcut* hotkey = it->second.get();
        if (hotkey != nullptr && hotkey->kind == 2 && hotkey->MatchesItem(entry) != 0) {
            g_font2->DrawTextWithShadow(x1 + 35 + bag_position * 80, y + 8, Label(it->first), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
        }
    }
}

void DrawSpellHotkeyLabel(int x1, int y, int spell_number, int pressed) {
    LoadCustomHotkeys();

    for (auto it = custom_hotkeys.begin(); it != custom_hotkeys.end(); ++it) {
        UserShortcut* hotkey = it->second.get();
        if (hotkey != nullptr && hotkey->kind == 1 && hotkey->item_id == (uint16_t)spell_number) {
            int32_t offset = (pressed == spell_number) ? 2 : 0;
            g_font2->DrawTextWithShadow(x1 + 8 + offset + (spell_number % 0xC) * 0x26,
                y + 8 + offset + (spell_number / 0xC) * 0x26, Label(it->first), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
        }
    }
}

int32_t TopLevelKeyDispatch(int key) {
    if (ShouldHandleHotkey(key)) {
        return -1; // forward into the standard in-game key handler
    }

    auto it = aliases.find(key);
    if (it != aliases.end() && it->second != Action::NONE && !IsTopLevelAction(it->second)) {
        return -1;
    }

    if (it != aliases.end() && IsTopLevelAction(it->second)
        && (AllowedWhileTyping(key) || !IsTyping())) {
        return (int32_t)it->second; // HELP or DIPLOMACY, dispatched directly
    }

    return 0; // normal flow
}

} // namespace tangar_hotkeys
