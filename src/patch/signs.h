#pragma once

#include <cstdint>

class MainWindow;

// Signs dialogs in multiplayer.
//
// How to use:
// 1. Select a message number. Positive integer, don't use 250--255, they have special meaning in single-player.
// 2. Add an entry for that message number in signs.txt: `data/locale/<lang>/signs.txt` (see below).
// 3. In ALM: add a logic instance "Send message" with a corresponding message number.
// 4. In ALM: put a "Usable pointer X" building with special property of the instance and "instance on" checked.
// Make sure that the building is neutral or allied with the player, otherwise they won't be able to trigger the message.
//
// Signs.txt format:
// ```
// [1] Title of the message
// The body follows until the next header or end of file.
// Every line is a new paragraph. Blank lines are ignored.
// Message number must start at the beginning of the line. Lines before the first message are ignored.
// [2] Title of the next message
// Next message text. And so on.
// ```
namespace tangar_signs {

// Load locale\<lang>\signs.txt from the resource tree (no-op if missing).
void LoadSigns();

// Release loaded sign entries at shutdown.
void FreeSigns();

// Check whether event_id exists in signs.txt.
bool IsSignEvent(int32_t event_id);

// If event_id exists in signs.txt, show it in a scrollable VisMessageBoxWithList
// popup and return true. Otherwise return false so the caller can fall back.
bool ShowSignDialog(MainWindow* wnd, int32_t event_id);

} // namespace tangar_signs
