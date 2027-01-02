// Configurable key bindings (see key_bindings.h).

#include "key_bindings.h"

#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/win_ui_compat.h"

#include "core/settings_store.h"
#include "../game_app.h"
#include "../vis_core.h"
#include "locale.h"

namespace tangar_keys {

namespace {

struct ActionInfo {
    const char* id;
    const char* label;
    KeyCombo defaults[kSlotsPerAction];
    ActionScope scope;
};

constexpr KeyCombo Key(uint16_t vk) {
    return KeyCombo{vk, KEYMOD_NONE};
}

constexpr KeyCombo Ctrl(uint16_t vk) {
    return KeyCombo{vk, KEYMOD_CTRL};
}

constexpr KeyCombo kNoKey{};

// Indexed by ActionIndex(KeyAction); the defaults reproduce the retail hardcoded keys, except
// `~`, which toggles diplomacy instead of the inventory.
const ActionInfo kActions[] = {
    {"help", "Help", {Key(VK_F1), kNoKey}, ActionScope::TOP_LEVEL},
    {"save_game", "Save game / Quest objectives", {Key(VK_F2), kNoKey}, ActionScope::TOP_LEVEL},
    {"diplomacy", "Diplomacy / Load game", {Key(VK_F3), Key(VK_OEM_3)}, ActionScope::TOP_LEVEL},
    {"speed_up", "Increase game speed", {Key(VK_ADD), kNoKey}, ActionScope::TOP_LEVEL},
    {"speed_down", "Decrease game speed", {Key(VK_SUBTRACT), kNoKey}, ActionScope::TOP_LEVEL},
    {"pause", "Pause", {Key(VK_PAUSE), kNoKey}, ActionScope::TOP_LEVEL},

    {"order_attack", "Order: attack", {Key('A'), kNoKey}, ActionScope::IN_GAME},
    {"order_move", "Order: move", {Key('M'), kNoKey}, ActionScope::IN_GAME},
    {"order_swarm", "Order: move and attack", {Key('S'), kNoKey}, ActionScope::IN_GAME},
    {"order_defend", "Order: defend", {Key('D'), kNoKey}, ActionScope::IN_GAME},
    {"order_guard", "Order: guard", {Key('G'), kNoKey}, ActionScope::IN_GAME},
    {"order_stand", "Order: stand ground", {Key('T'), kNoKey}, ActionScope::IN_GAME},
    {"order_retreat", "Order: retreat", {Key('R'), kNoKey}, ActionScope::IN_GAME},
    {"order_cast", "Order: cast spell", {Key('C'), kNoKey}, ActionScope::IN_GAME},
    {"order_stop", "Order: do not attack", {Key('L'), kNoKey}, ActionScope::IN_GAME},
    {"order_pickup", "Order: pick up all sacks", {Key('P'), kNoKey}, ActionScope::IN_GAME},

    {"toggle_inventory", "Inventory", {Key('I'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_spellbook", "Spellbook", {Key('B'), Key('Q')}, ActionScope::IN_GAME},
    {"toggle_panels", "Inventory and spellbook", {Key(VK_SPACE), kNoKey}, ActionScope::IN_GAME},
    {"respawn", "Respawn", {Key(VK_SPACE), kNoKey}, ActionScope::IN_GAME},
    {"select_all", "Select all units", {Key('E'), kNoKey}, ActionScope::IN_GAME},
    {"quest_log", "Quest log", {Key('W'), kNoKey}, ActionScope::IN_GAME},
    {"hurt_self", "Hurt self", {Key('U'), kNoKey}, ActionScope::IN_GAME},
    {"open_chat", "Chat", {Key(VK_RETURN), kNoKey}, ActionScope::IN_GAME},
    {"clear_messages", "Clear messages", {Key(VK_BACK), kNoKey}, ActionScope::IN_GAME},
    {"scroll_left", "Scroll map left", {Key(VK_LEFT), kNoKey}, ActionScope::IN_GAME},
    {"scroll_right", "Scroll map right", {Key(VK_RIGHT), kNoKey}, ActionScope::IN_GAME},
    {"scroll_up", "Scroll map up", {Key(VK_UP), kNoKey}, ActionScope::IN_GAME},
    {"scroll_down", "Scroll map down", {Key(VK_DOWN), kNoKey}, ActionScope::IN_GAME},

    {"cycle_formation", "Change formation", {Ctrl('F'), kNoKey}, ActionScope::IN_GAME},
    {"cycle_retreat", "Change auto-retreat mode", {Ctrl('W'), kNoKey}, ActionScope::IN_GAME},
    {"cycle_autocast", "Change autocast level", {Ctrl('U'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_health", "Show health", {Ctrl('H'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_flying_hp", "Show flying damage", {Ctrl('L'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_clan_names", "Show names and clans", {Ctrl('K'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_day_night", "Day/night changes", {Ctrl('N'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_smoothing", "Smoothing", {Ctrl('O'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_msg_colors", "Message colors", {Ctrl('C'), kNoKey}, ActionScope::IN_GAME},
    {"toggle_net_stats", "Network statistics", {Ctrl('T'), kNoKey}, ActionScope::IN_GAME},
};
static_assert(sizeof(kActions) / sizeof(kActions[0]) == kActionCount, "kActions must match KeyAction");

struct KeyName {
    uint16_t vk;
    const char* config_name; // lowercase, used in settings.conf
    const char* label;       // shown in the UI
};

const std::vector<KeyName>& KeyNames() {
    static const std::vector<KeyName> names = [] {
        static const char* const kLetters[26][2] = {
            {"a", "A"}, {"b", "B"}, {"c", "C"}, {"d", "D"}, {"e", "E"}, {"f", "F"}, {"g", "G"},
            {"h", "H"}, {"i", "I"}, {"j", "J"}, {"k", "K"}, {"l", "L"}, {"m", "M"}, {"n", "N"},
            {"o", "O"}, {"p", "P"}, {"q", "Q"}, {"r", "R"}, {"s", "S"}, {"t", "T"}, {"u", "U"},
            {"v", "V"}, {"w", "W"}, {"x", "X"}, {"y", "Y"}, {"z", "Z"},
        };
        static const char* const kFKeys[12][2] = {
            {"f1", "F1"}, {"f2", "F2"}, {"f3", "F3"}, {"f4", "F4"}, {"f5", "F5"}, {"f6", "F6"},
            {"f7", "F7"}, {"f8", "F8"}, {"f9", "F9"}, {"f10", "F10"}, {"f11", "F11"}, {"f12", "F12"},
        };
        static const char* const kNumpad[10][2] = {
            {"num0", "Num 0"}, {"num1", "Num 1"}, {"num2", "Num 2"}, {"num3", "Num 3"}, {"num4", "Num 4"},
            {"num5", "Num 5"}, {"num6", "Num 6"}, {"num7", "Num 7"}, {"num8", "Num 8"}, {"num9", "Num 9"},
        };

        std::vector<KeyName> result;
        for (int32_t i = 0; i < 26; i++) {
            result.push_back({static_cast<uint16_t>('A' + i), kLetters[i][0], kLetters[i][1]});
        }
        for (int32_t i = 0; i < 12; i++) {
            result.push_back({static_cast<uint16_t>(VK_F1 + i), kFKeys[i][0], kFKeys[i][1]});
        }
        for (int32_t i = 0; i < 10; i++) {
            result.push_back({static_cast<uint16_t>(VK_NUMPAD0 + i), kNumpad[i][0], kNumpad[i][1]});
        }
        const KeyName others[] = {
            {VK_MULTIPLY, "num*", "Num *"},
            {VK_ADD, "num+", "Num +"},
            {VK_SUBTRACT, "num-", "Num -"},
            {VK_DECIMAL, "num.", "Num ."},
            {VK_DIVIDE, "num/", "Num /"},
            {VK_SPACE, "space", "Space"},
            {VK_RETURN, "enter", "Enter"},
            {VK_BACK, "backspace", "Backspace"},
            {VK_TAB, "tab", "Tab"},
            {VK_INSERT, "insert", "Ins"},
            {VK_DELETE, "delete", "Del"},
            {VK_HOME, "home", "Home"},
            {VK_END, "end", "End"},
            {VK_PRIOR, "pageup", "PgUp"},
            {VK_NEXT, "pagedown", "PgDn"},
            {VK_LEFT, "left", "Left"},
            {VK_RIGHT, "right", "Right"},
            {VK_UP, "up", "Up"},
            {VK_DOWN, "down", "Down"},
            {VK_PAUSE, "pause", "Pause"},
            {VK_OEM_MINUS, "-", "Minus"}, // "-" marks unbound slots in the UI
            {VK_OEM_PLUS, "=", "="},
            {VK_OEM_4, "[", "["},
            {VK_OEM_6, "]", "]"},
            {VK_OEM_5, "\\", "\\"},
            {VK_OEM_1, ";", ";"},
            {VK_OEM_7, "'", "'"},
            {VK_OEM_3, "`", "~~"}, // CGameFont escapes a single '~' as underline
            {VK_OEM_COMMA, ",", ","},
            {VK_OEM_PERIOD, ".", "."},
            {VK_OEM_2, "/", "/"},
        };
        for (const KeyName& name : others) {
            result.push_back(name);
        }
        return result;
    }();
    return names;
}

const KeyName* FindKeyName(uint32_t vk) {
    for (const KeyName& name : KeyNames()) {
        if (name.vk == vk) {
            return &name;
        }
    }
    return nullptr;
}

std::string ToLower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// Key name from settings.conf; also accepts the spellings of the legacy
// allods2.cfg "alias:" syntax (a2mgr KeyFromName). 0 if unknown.
uint32_t KeyFromName(const std::string& name) {
    if (name.empty()) {
        return 0;
    }
    for (const KeyName& key_name : KeyNames()) {
        if (name == key_name.config_name) {
            return key_name.vk;
        }
    }
    if (name == "ins") {
        return VK_INSERT;
    }
    if (name == "del") {
        return VK_DELETE;
    }
    if (name == "return") {
        return VK_RETURN;
    }
    if (name.length() == 1) {
        switch (name[0]) {
        case ':':
            return VK_OEM_1;
        case '~':
            return VK_OEM_3;
        case '{':
            return VK_OEM_4;
        case '}':
            return VK_OEM_6;
        case '"':
            return VK_OEM_7;
        case '+':
            return VK_ADD; // legacy: `+` means `num+`
        }
    }
    return 0;
}

std::string ComboConfigName(KeyCombo combo) {
    const KeyName* name = FindKeyName(combo.vk);
    if (name == nullptr) {
        return "";
    }
    std::string result;
    if ((combo.mods & KEYMOD_CTRL) != 0) {
        result += "ctrl+";
    }
    if ((combo.mods & KEYMOD_SHIFT) != 0) {
        result += "shift+";
    }
    result += name->config_name;
    return result;
}

KeyCombo ComboFromConfigName(std::string text) {
    KeyCombo combo;
    uint8_t mods = KEYMOD_NONE;
    for (;;) {
        if (text.compare(0, 5, "ctrl+") == 0 && text.size() > 5) {
            mods |= KEYMOD_CTRL;
            text.erase(0, 5);
        } else if (text.compare(0, 6, "shift+") == 0 && text.size() > 6) {
            mods |= KEYMOD_SHIFT;
            text.erase(0, 6);
        } else {
            break;
        }
    }
    uint32_t vk = KeyFromName(text);
    if (vk != 0 && IsBindableKey(vk)) {
        combo.vk = static_cast<uint16_t>(vk);
        combo.mods = mods;
    }
    return combo;
}

bool ValidAction(KeyAction action) {
    return action > KeyAction::NONE && action < KeyAction::COUNT;
}

bool ValidSlot(int32_t slot) {
    return slot >= 0 && slot < kSlotsPerAction;
}

// RESPAWN only triggers when the hero is dead, so it can share a key with any
// other IN_GAME action (including Space with TOGGLE_PANELS by default), but not
// with TOP_LEVEL actions that intercept keys before VisPlayingArea.
bool ActionsConflict(KeyAction a, KeyAction b) {
    if (a == b) {
        return true;
    }
    if (a == KeyAction::RESPAWN) {
        return GetActionScope(b) == ActionScope::TOP_LEVEL;
    }
    if (b == KeyAction::RESPAWN) {
        return GetActionScope(a) == ActionScope::TOP_LEVEL;
    }
    return true;
}

KeyAction FindActionById(const std::string& id) {
    for (int32_t i = 0; i < kActionCount; i++) {
        if (id == kActions[i].id) {
            return ActionFromIndex(i);
        }
    }
    return KeyAction::NONE;
}

KeyBindings g_bindings = KeyBindings::Defaults();

CVisualObject* g_capture_target = nullptr;
uint32_t g_capture_msg = 0;

} // namespace

KeyBindings KeyBindings::Defaults() {
    KeyBindings result;
    for (int32_t i = 0; i < kActionCount; i++) {
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            result.slots[i][slot] = kActions[i].defaults[slot];
        }
    }
    return result;
}

KeyAction KeyBindings::Find(KeyCombo combo, bool prefer_respawn) const {
    if (combo.IsEmpty()) {
        return KeyAction::NONE;
    }
    const int32_t respawn_idx = ActionIndex(KeyAction::RESPAWN);
    if (prefer_respawn) {
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            if (this->slots[respawn_idx][slot] == combo) {
                return KeyAction::RESPAWN;
            }
        }
    }
    for (int32_t i = 0; i < kActionCount; i++) {
        if (i == respawn_idx) {
            continue;
        }
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            if (this->slots[i][slot] == combo) {
                return ActionFromIndex(i);
            }
        }
    }
    if (!prefer_respawn) {
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            if (this->slots[respawn_idx][slot] == combo) {
                return KeyAction::RESPAWN;
            }
        }
    }
    return KeyAction::NONE;
}

KeyAction KeyBindings::Assign(KeyAction action, int32_t slot, KeyCombo combo) {
    if (!ValidAction(action) || !ValidSlot(slot)) {
        return KeyAction::NONE;
    }
    int32_t target = ActionIndex(action);
    KeyAction displaced = KeyAction::NONE;
    if (!combo.IsEmpty()) {
        for (int32_t i = 0; i < kActionCount; i++) {
            KeyAction other = ActionFromIndex(i);
            if (!ActionsConflict(action, other)) {
                continue;
            }
            for (int32_t s = 0; s < kSlotsPerAction; s++) {
                if ((i != target || s != slot) && this->slots[i][s] == combo) {
                    this->slots[i][s] = KeyCombo{};
                    if (i != target && displaced == KeyAction::NONE) {
                        displaced = other;
                    }
                }
            }
        }
    }
    this->slots[target][slot] = combo;
    return displaced;
}

void KeyBindings::Clear(KeyAction action, int32_t slot) {
    if (ValidAction(action) && ValidSlot(slot)) {
        this->slots[ActionIndex(action)][slot] = KeyCombo{};
    }
}

void KeyBindings::ResetAction(KeyAction action) {
    if (!ValidAction(action)) {
        return;
    }
    int32_t idx = ActionIndex(action);
    const ActionInfo& info = kActions[idx];
    for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
        this->slots[idx][slot] = KeyCombo{};
    }
    for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
        this->Assign(action, slot, info.defaults[slot]);
    }
}

bool KeyBindings::SameAs(const KeyBindings& other) const {
    for (int32_t i = 0; i < kActionCount; i++) {
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            if (this->slots[i][slot] != other.slots[i][slot]) {
                return false;
            }
        }
    }
    return true;
}

const char* ActionId(KeyAction action) {
    return ValidAction(action) ? kActions[ActionIndex(action)].id : "";
}

const char* ActionLabel(KeyAction action) {
    if (!ValidAction(action)) {
        return "";
    }
    const ActionInfo& info = kActions[ActionIndex(action)];
    std::string locale_key = std::string("key_") + info.id;
    return tangar_locale::GetSettingsString(locale_key.c_str(), info.label);
}

ActionScope GetActionScope(KeyAction action) {
    return ValidAction(action) ? kActions[ActionIndex(action)].scope : ActionScope::IN_GAME;
}

KeyCombo DefaultCombo(KeyAction action, int32_t slot) {
    if (!ValidAction(action) || !ValidSlot(slot)) {
        return KeyCombo{};
    }
    return kActions[ActionIndex(action)].defaults[slot];
}

const KeyBindings& Current() {
    return g_bindings;
}

void SetCurrent(const KeyBindings& bindings) {
    g_bindings = bindings;
}

uint8_t CurrentMods() {
    uint8_t mods = KEYMOD_NONE;
    if (g_kbControlState != 0) {
        mods |= KEYMOD_CTRL;
    }
    if (g_kbShiftState != 0) {
        mods |= KEYMOD_SHIFT;
    }
    return mods;
}

KeyAction LookupPressed(uint32_t vk, bool prefer_respawn) {
    if (!IsBindableKey(vk)) {
        return KeyAction::NONE;
    }
    uint8_t mods = CurrentMods();
    KeyAction action = g_bindings.Find(KeyCombo{static_cast<uint16_t>(vk), mods}, prefer_respawn);
    if (action == KeyAction::NONE && (mods & KEYMOD_SHIFT) != 0) {
        uint8_t without_shift = static_cast<uint8_t>(mods & ~KEYMOD_SHIFT);
        action = g_bindings.Find(KeyCombo{static_cast<uint16_t>(vk), without_shift}, prefer_respawn);
    }
    return action;
}

bool AllowedWhileTyping(uint32_t vk) {
    return (VK_F1 <= vk && vk <= VK_F24) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_HOME || vk == VK_END || vk == VK_PAUSE;
}

bool IsBindableKey(uint32_t vk) {
    return FindKeyName(vk) != nullptr;
}

std::string ComboLabel(KeyCombo combo) {
    const KeyName* name = FindKeyName(combo.vk);
    if (name == nullptr) {
        return "";
    }
    std::string result;
    if ((combo.mods & KEYMOD_CTRL) != 0) {
        result += "Ctrl+";
    }
    if ((combo.mods & KEYMOD_SHIFT) != 0) {
        result += "Shift+";
    }
    result += name->label;
    return result;
}

void Load(const SettingsStore& store) {
    KeyBindings loaded = KeyBindings::Defaults();
    bool overridden[kActionCount] = {};

    store.ForEachPrefix("key.", [&](const std::string& id, const std::string& value) {
        KeyAction action = FindActionById(ToLower(id));
        if (action == KeyAction::NONE) {
            return;
        }
        int32_t index = ActionIndex(action);
        overridden[index] = true;
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            loaded.slots[index][slot] = KeyCombo{};
        }

        std::string text = ToLower(value);
        int32_t slot = 0;
        size_t pos = 0;
        while (pos < text.size() && slot < kSlotsPerAction) {
            size_t end = text.find(' ', pos);
            if (end == std::string::npos) {
                end = text.size();
            }
            if (end > pos) {
                KeyCombo combo = ComboFromConfigName(text.substr(pos, end - pos));
                if (!combo.IsEmpty()) {
                    loaded.slots[index][slot++] = combo;
                }
            }
            pos = end + 1;
        }
    });

    // Explicitly configured actions win over defaults that bind the same combo;
    // between two configured actions the first one wins.
    for (int32_t i = 0; i < kActionCount; i++) {
        if (!overridden[i]) {
            continue;
        }
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            KeyCombo combo = loaded.slots[i][slot];
            if (combo.IsEmpty()) {
                continue;
            }
            for (int32_t j = 0; j < kActionCount; j++) {
                if (!ActionsConflict(ActionFromIndex(i), ActionFromIndex(j))) {
                    continue;
                }
                for (int32_t s = 0; s < kSlotsPerAction; s++) {
                    if ((j != i || s != slot) && loaded.slots[j][s] == combo && (j >= i || !overridden[j])) {
                        loaded.slots[j][s] = KeyCombo{};
                    }
                }
            }
        }
    }

    g_bindings = loaded;

    // Legacy "alias.<key>=<action>" entries (converted on the next Save).
    store.ForEachPrefix("alias.", [](const std::string& key_name, const std::string& action_name) {
        ApplyLegacyAlias(key_name, action_name);
    });
}

void Save(SettingsStore& store) {
    store.RemovePrefix("key.");
    store.RemovePrefix("alias.");

    const KeyBindings defaults = KeyBindings::Defaults();
    for (int32_t i = 0; i < kActionCount; i++) {
        bool same = true;
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            if (g_bindings.slots[i][slot] != defaults.slots[i][slot]) {
                same = false;
            }
        }
        if (same) {
            continue;
        }

        std::string value;
        for (int32_t slot = 0; slot < kSlotsPerAction; slot++) {
            std::string name = ComboConfigName(g_bindings.slots[i][slot]);
            if (name.empty()) {
                continue;
            }
            if (!value.empty()) {
                value += ' ';
            }
            value += name;
        }
        std::string key = std::string("key.") + kActions[i].id;
        store.SetString(key.c_str(), value);
    }
}

void ApplyLegacyAlias(const std::string& key_name, const std::string& action_name) {
    uint32_t vk = KeyFromName(ToLower(key_name));
    if (vk == 0 || !IsBindableKey(vk)) {
        return;
    }

    std::string action = ToLower(action_name);
    uint32_t retail_vk = 0;
    if (action == "help") {
        retail_vk = VK_F1;
    } else if (action == "diplomacy") {
        retail_vk = VK_F3;
    } else if (action.length() == 1 && 'a' <= action[0] && action[0] <= 'z') {
        retail_vk = static_cast<uint32_t>(toupper(static_cast<unsigned char>(action[0])));
    }
    if (retail_vk == 0) {
        return;
    }

    // The alias made <key> behave like the retail key, so every action that
    // retail bound to that key (plain or with Ctrl) gains <key> with the same
    // modifiers, taking it away from whatever used it before.
    for (int32_t i = 0; i < kActionCount; i++) {
        for (int32_t d = 0; d < kSlotsPerAction; d++) {
            KeyCombo def = kActions[i].defaults[d];
            if (def.vk != retail_vk) {
                continue;
            }
            KeyCombo combo{static_cast<uint16_t>(vk), def.mods};
            KeyAction action_id = ActionFromIndex(i);
            if (g_bindings.Find(combo) == action_id) {
                continue;
            }
            int32_t slot = kSlotsPerAction - 1;
            for (int32_t s = 0; s < kSlotsPerAction; s++) {
                if (g_bindings.slots[i][s].IsEmpty()) {
                    slot = s;
                    break;
                }
            }
            g_bindings.Assign(action_id, slot, combo);
        }
    }
}

void BeginCapture(CVisualObject* target, uint32_t msg) {
    g_capture_target = target;
    g_capture_msg = msg;
}

void EndCapture(CVisualObject* target) {
    if (g_capture_target == target) {
        g_capture_target = nullptr;
        g_capture_msg = 0;
    }
}

bool RouteCapture(uint32_t vk) {
    if (g_capture_target == nullptr) {
        return false;
    }
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) {
        return false; // let MainWindow track the modifier state
    }
    g_capture_target->MsgProc(g_capture_msg, vk, CurrentMods());
    return true;
}

} // namespace tangar_keys
