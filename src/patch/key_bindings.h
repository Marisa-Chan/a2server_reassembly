#pragma once

// Configurable key bindings for the client. Every keyboard action that used to be
// hardcoded in MainWindow::OnKeyDown / VisPlayingArea::OnKeyDown (unit orders,
// panel toggles, Ctrl+<key> switches, F1-F3, game speed, ...) is a KeyAction with
// up to two key combos. Bindings are edited in the Controls tab of the settings
// window and persisted in settings.conf as "key.<action>=<combo> <combo>"; only
// actions that differ from the defaults are written, an empty value means unbound.
//
// Not configurable on purpose: Esc (menus/cancel), the number row (unit groups,
// with Ctrl/Shift/Alt variants) and Alt+<key> combos (screenshot, broadcasts).

#include <cstdint>
#include <string>

class CVisualObject;
class SettingsStore;

namespace tangar_keys {

enum class KeyAction : int32_t {
    NONE = 0,

    // Top-level actions, handled by MainWindow in every screen.
    HELP = 1,
    SAVE_GAME,         // save game (single player) / quest objectives
    DIPLOMACY,         // diplomacy (multiplayer) / load game (single player)
    SPEED_UP,
    SPEED_DOWN,
    PAUSE,

    // Unit orders, need a controllable selection.
    ORDER_ATTACK,
    ORDER_MOVE,
    ORDER_SWARM,       // move & attack
    ORDER_DEFEND,
    ORDER_GUARD,
    ORDER_STAND,       // stand ground
    ORDER_RETREAT,
    ORDER_CAST,
    ORDER_STOP,        // do not attack
    ORDER_PICKUP,      // pick up all sacks

    // In-game interface.
    TOGGLE_INVENTORY,
    TOGGLE_SPELLBOOK,
    TOGGLE_PANELS,     // inventory + spellbook
    RESPAWN,           // respawn when dead (may share a key with an in-game action)
    SELECT_ALL,
    QUEST_LOG,
    HURT_SELF,
    OPEN_CHAT,
    CLEAR_MESSAGES,
    SCROLL_LEFT,
    SCROLL_RIGHT,
    SCROLL_UP,
    SCROLL_DOWN,

    // In-game switches (retail Ctrl+<key>).
    CYCLE_FORMATION,
    CYCLE_RETREAT,
    CYCLE_AUTOCAST,
    TOGGLE_HEALTH,
    TOGGLE_FLYING_HP,
    TOGGLE_CLAN_NAMES,
    TOGGLE_DAY_NIGHT,
    TOGGLE_SMOOTHING,
    TOGGLE_MSG_COLORS,
    TOGGLE_NET_STATS,

    COUNT, // one past the last action (real actions are 1..COUNT-1)
};

constexpr int32_t kActionCount = static_cast<int32_t>(KeyAction::COUNT) - 1;
constexpr int32_t kSlotsPerAction = 2;

constexpr int32_t ActionIndex(KeyAction action) {
    return static_cast<int32_t>(action) - 1;
}

constexpr KeyAction ActionFromIndex(int32_t index) {
    return (index >= 0 && index < kActionCount)
        ? static_cast<KeyAction>(index + 1)
        : KeyAction::NONE;
}

enum KeyMod : uint8_t {
    KEYMOD_NONE = 0,
    KEYMOD_CTRL = 1,
    KEYMOD_SHIFT = 2,
};

struct KeyCombo {
    uint16_t vk = 0; // 0 = unbound
    uint8_t mods = KEYMOD_NONE;

    bool IsEmpty() const {
        return this->vk == 0;
    }
    bool operator==(const KeyCombo& other) const {
        return this->vk == other.vk && this->mods == other.mods;
    }
    bool operator!=(const KeyCombo& other) const {
        return !(*this == other);
    }
};

struct KeyBindings {
    KeyCombo slots[kActionCount][kSlotsPerAction];

    static KeyBindings Defaults();

    // Action bound to exactly this combo, NONE if unbound. When prefer_respawn
    // is true, RESPAWN wins over any in-game action sharing the same combo.
    KeyAction Find(KeyCombo combo, bool prefer_respawn = false) const;

    // Bind combo to action/slot. The combo is removed from wherever else it was
    // bound; the first action that lost it is returned (NONE if none).
    KeyAction Assign(KeyAction action, int32_t slot, KeyCombo combo);

    void Clear(KeyAction action, int32_t slot);

    // Restore the default combos of one action (taking them from other actions).
    void ResetAction(KeyAction action);

    bool SameAs(const KeyBindings& other) const;
};

enum class ActionScope : int32_t {
    TOP_LEVEL, // MainWindow, works in any screen
    IN_GAME,   // VisPlayingArea
};

const char* ActionId(KeyAction action);    // settings.conf name, e.g. "cycle_autocast"
const char* ActionLabel(KeyAction action); // localized UI label
ActionScope GetActionScope(KeyAction action);
KeyCombo DefaultCombo(KeyAction action, int32_t slot);

// Active bindings.
const KeyBindings& Current();
void SetCurrent(const KeyBindings& bindings);

// Modifiers currently held (from g_kbControlState / g_kbShiftState).
uint8_t CurrentMods();

// Action for a key pressed with the current modifiers. An exact match wins;
// with Shift held, the combo without Shift is tried next (the retail handlers
// ignored Shift). Set prefer_respawn when the player's hero is dead.
KeyAction LookupPressed(uint32_t vk, bool prefer_respawn = false);

// Keys that still reach bound actions while the chat line is open.
bool AllowedWhileTyping(uint32_t vk);

// Whether vk can be bound at all (has a name and is not reserved).
bool IsBindableKey(uint32_t vk);
// Display name ("Ctrl+U", "Num +", "Space"); empty combo -> "".
std::string ComboLabel(KeyCombo combo);

// settings.conf persistence. Load also converts the legacy "alias.<key>=<action>"
// entries; Save rewrites "key.*" and drops them.
void Load(const SettingsStore& store);
void Save(SettingsStore& store);

// Legacy allods2.cfg "alias:<key> <action>": key <key> acts like the retail key
// <action> (a..z, "help" = F1, "diplomacy" = F3), including its Ctrl variant.
// Applied on top of the current bindings.
void ApplyLegacyAlias(const std::string& key_name, const std::string& action_name);

// Key capture for the settings UI: while active, MainWindow hands every
// non-modifier key press to target->MsgProc(msg, vk, CurrentMods()) instead of
// the normal handlers.
void BeginCapture(CVisualObject* target, uint32_t msg);
void EndCapture(CVisualObject* target);
bool RouteCapture(uint32_t vk); // true = consumed by the capture

} // namespace tangar_keys
