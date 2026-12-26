#pragma once

// Tangar custom hotkeys, ported from a2mgr hotkey.{h,cpp} + the alias part of
// config.cpp. Two features layered over the retail UserShortcut F4-F12 system:
//  - any key can be bound to an item/spell (persisted per character in
//    hotkey.<id1>.a2key, same serialization as retail shortcuts);
//  - any key can be aliased to a retail action key (allods2.cfg "alias:<key> <action>").

#include <cstdint>
#include <string>

class UserShortcut;
class TokenEntry;
class SettingsStore;

namespace tangar_hotkeys {

// Config: "alias:<name> <action>" line from allods2.cfg (both already lowercased).
void ParseAlias(const std::string& name, const std::string& action);

// Persist/load aliases in settings.conf ("alias.<name>=<action>").
void ClearAliases();
void LoadAliases(const SettingsStore& store);
void SaveAliases(SettingsStore& store);

// Custom item/spell hotkeys (hotkey.<id1>.a2key).
UserShortcut* LookupHotkey(int key); // custom hotkeys only, nullptr if unset

// Key label for the on-screen hotkey markers ("F5", "Q", "NUM 7", ...).
const char* Label(int key);

// Key-intercept entry points used from MainWindow::OnKeyDown / VisPlayingArea::OnKeyDown.
bool ShouldHandleHotkey(int key);   // custom item/spell hotkey handles this key
int HandleAliasKey(int key);        // aliased retail action key to run instead, 0 = none
// 0 = normal flow, -1 = forward to the standard in-game key handler, else the
// top-level action key (VK_F1/VK_F3) to dispatch directly.
int32_t TopLevelKeyDispatch(int key);

// Hotkey-map mutation (item / spell binding).
void ItemHotkeySet(int key, TokenEntry* entry);
void SpellHotkeySet(int key, short spell_number);

// On-screen labels for bound items and spells.
void DrawItemHotkeyLabels(int x1, int y, int bag_position, TokenEntry* entry);
void DrawSpellHotkeyLabel(int x1, int y, int spell_number, int pressed);

} // namespace tangar_hotkeys
