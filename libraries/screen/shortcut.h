#pragma once

#include "xstring.h"

// Parse a shortcut display like "Ctrl+O", "Alt+F4", "F3", "Esc" into the
// ncurses key value Screen::get_key() returns. Returns 0 on failure.
int shortcut_key_from_display(const xstring& display);

// Inverse of shortcut_key_from_display: the canonical display string for a
// key value ("Ctrl+O", "Alt+F", "F3", ...). Empty if the key has no shortcut
// representation.
xstring shortcut_display_from_key(int key);

// True if `key` may be bound as a global shortcut: Ctrl+letter, Alt+letter or
// F1..F12. Bare printable keys and the control codes the terminal shares with
// Tab / Enter / Backspace are rejected so bindings can't hijack editing.
bool is_bindable_shortcut_key(int key);
