// Tangar custom hotkeys, ported from a2mgr hotkey.cpp (see hotkeys.h for the
// feature summary). Queries MainWindow / VisPlayingArea / CGameSession directly
// rather than caching pointers or parse buffers from hook sites.

#include "hotkeys.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/win_ui_compat.h"

#include "core/byte_stream.h"
#include "../game_app.h"
#include "../gfx.h"
#include "../gameobj.h"
#include "../main_window.h"
#include "../mouse.h"
#include "../vis_inventory.h"
#include "../vis_playing_area.h"
#include "client_config.h"
#include "key_bindings.h"

namespace tangar_hotkeys {

namespace {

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

bool LoadHotkeysFile(ByteStream& stream, std::unordered_map<int, std::unique_ptr<UserShortcut>>& new_hotkeys) {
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
        stream.GetData(buffer, size);

        new_hotkeys[key].reset(new UserShortcut());
        uint8_t* buf = buffer;
        new_hotkeys[key]->LoadFromBuffer(&buf);
    }

    return true;
}

std::unordered_map<int, std::string> labels = CreateLabels();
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

    ByteStream stream;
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
    ByteStream stream;

    stream.WriteUInt32(0xCC795074);
    stream.WriteUInt32((uint32_t)custom_hotkeys.size());

    uint8_t buffer[2560];

    for (auto it = custom_hotkeys.begin(); it != custom_hotkeys.end(); ++it) {
        stream.WriteUInt32((uint32_t)it->first);
        uint8_t* buf = buffer;
        uint32_t size = (uint32_t)it->second->ToBuffer(&buf);
        stream.WriteUInt32(size);
        stream.WriteBytes(buffer, size);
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

bool HotkeysAvailable() {
    MainWindow* wnd = GetMainWindow();
    return wnd != nullptr && wnd->vis_map_context != nullptr
        && wnd->dialogsMask == DIALOG_MASK_INGAME
        && wnd->vis_map_context->scenario != nullptr;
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

    if (IsTyping() && !tangar_keys::AllowedWhileTyping(key)) {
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
        if (IsTyping() && !tangar_keys::AllowedWhileTyping(key)) {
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

} // namespace tangar_hotkeys
