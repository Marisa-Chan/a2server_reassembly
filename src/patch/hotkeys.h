#pragma once

// Tangar custom hotkeys, ported from a2mgr hotkey.{h,cpp}: any key can be bound
// to an item/spell (persisted per character in hotkey.<id1>.a2key, same
// serialization as the retail F4-F12 shortcuts). Bound item/spell keys take
// precedence over the configurable action bindings (key_bindings.h).

#include <cstdint>
#include <string>

class UserShortcut;
class TokenEntry;

namespace tangar_hotkeys {

// Custom item/spell hotkeys (hotkey.<id1>.a2key).
UserShortcut* LookupHotkey(int key); // custom hotkeys only, nullptr if unset

// Key label for the on-screen hotkey markers ("F5", "Q", "NUM 7", ...).
const char* Label(int key);

// Key-intercept entry point used from MainWindow::OnKeyDown / VisPlayingArea::OnKeyDown.
bool ShouldHandleHotkey(int key);   // custom item/spell hotkey handles this key

// Hotkey-map mutation (item / spell binding).
void ItemHotkeySet(int key, TokenEntry* entry);
void SpellHotkeySet(int key, short spell_number);

// On-screen labels for bound items and spells.
void DrawItemHotkeyLabels(int x1, int y, int bag_position, TokenEntry* entry);
void DrawSpellHotkeyLabel(int x1, int y, int spell_number, int pressed);

} // namespace tangar_hotkeys
