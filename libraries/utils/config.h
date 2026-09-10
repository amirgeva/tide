#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "xstring.h"

using std::filesystem::path;

path get_config_directory();
path get_config_file();
int tab_size();

// fg/bg are *palette slots* (0..PALETTE_SIZE-1), not terminal colours. The
// slot's terminal colour comes from Config::palette at draw time.
struct ColorPair
{
	short fg;
	short bg;
};

constexpr int PALETTE_SIZE = 16;
constexpr int PALETTE_MAX_INDEX = 255;   // xterm-256color
constexpr size_t PALETTE_NAME_MAX = 16;  // characters

// One user-nameable colour: the name referenced by "colors" entries in
// config.json and the xterm-256 index it maps to.
struct PaletteSlot
{
	std::string name;
	short       index;

	bool operator==(const PaletteSlot& o) const { return name == o.name && index == o.index; }
	bool operator!=(const PaletteSlot& o) const { return !(*this == o); }
};

struct Config
{
	std::vector<PaletteSlot> palette; // always PALETTE_SIZE entries

	ColorPair text;
	ColorPair menu;
	ColorPair menu_title;
	ColorPair menu_hotkey;
	ColorPair selection;
	ColorPair dialog;
	ColorPair dialog_input;
	ColorPair button_normal;
	ColorPair button_focused;
	ColorPair shadow;
	ColorPair target;
	ColorPair active_target;
	ColorPair syntax_type;
	ColorPair syntax_function;
	ColorPair syntax_macro;
	ColorPair syntax_keyword;
	ColorPair syntax_namespace;
	ColorPair syntax_member;
	ColorPair syntax_comment;
	ColorPair syntax_string;
	ColorPair syntax_number;

	// Milliseconds of inactivity after a keystroke before the LSP textDocument/didChange
	// notification fires. Higher values reduce server churn at the cost of
	// staler diagnostics/highlighting.
	int       change_debounce_ms{1000};
};

// Color pair indices used throughout the application. The values map to
// ncurses color pairs initialised in Screen::initialize().
enum ColorPairIndex : short
{
	PAIR_TEXT            = 1,
	PAIR_SELECTION       = 2,
	PAIR_MENU_TITLE      = 3,
	PAIR_MENU            = 4,
	PAIR_MENU_HOTKEY     = 5,
	PAIR_DIALOG          = 6,
	PAIR_DIALOG_INPUT    = 7,
	PAIR_BUTTON_NORMAL   = 8,
	PAIR_BUTTON_FOCUSED  = 9,
	PAIR_SHADOW          = 10,
	PAIR_TARGET          = 11,
	PAIR_ACTIVE_TARGET   = 12,
	PAIR_SYNTAX_TYPE     = 13,
	PAIR_SYNTAX_FUNCTION = 14,
	PAIR_SYNTAX_MACRO    = 15,
	PAIR_SYNTAX_KEYWORD  = 16,
	PAIR_SYNTAX_NAMESPACE= 17,
	PAIR_SYNTAX_MEMBER   = 18,
	PAIR_SYNTAX_COMMENT  = 19,
	PAIR_SYNTAX_STRING   = 20,
	PAIR_SYNTAX_NUMBER   = 21,

	// PALETTE_SIZE consecutive pairs whose background is the corresponding
	// palette slot; used by Settings > Palette to draw swatches.
	PAIR_PALETTE_SWATCH_BASE = 32
};

// One configurable colour pair: its JSON key under "colors", the ncurses pair
// it initialises, the Config member holding it and a short description for
// the Settings > Colors dialog.
struct ColorEntry
{
	const char*        key;
	ColorPairIndex     pair;
	ColorPair Config::*member;
	const char*        description;
};

// Every configurable colour pair, in display order.
const std::vector<ColorEntry>& color_entries();

// The built-in palette: the 16 conventional terminal colour names mapped to
// xterm indices 0..15 (so the defaults render exactly like an 8/16-colour
// terminal would).
const std::vector<PaletteSlot>& default_palette();

// Slot name lookups against a specific palette. Names compare
// case-insensitively; slot_from_name also accepts the legacy 8/16 default
// names and a plain slot number, so older config files keep loading after a
// slot has been renamed.
const std::string& slot_name(const Config& cfg, short slot);
short slot_from_name(const Config& cfg, const std::string& name, short fallback);

// Terminal colour to pass to init_pair for `slot`, given how many colours the
// terminal supports: 256 -> the palette index, 16 -> the slot itself, 8 ->
// the slot's basic counterpart (bright_red -> red).
short resolve_terminal_color(const Config& cfg, short slot, int terminal_colors);

// Is `name` acceptable as a slot name: 1..PALETTE_NAME_MAX chars of
// [A-Za-z0-9_-] and not already used by another slot (case-insensitive).
bool valid_slot_name(const Config& cfg, short slot, const std::string& name);

// The built-in Turbo C++ inspired colour scheme (including default_palette()).
Config default_config();

// Load (and lazily cache) the user config. If ~/.config/tide/config.json does
// not exist, a default file is written before returning.
const Config& get_config();

// Parse `file` on top of default_config(); unreadable or malformed input
// yields the defaults. Exposed so loading rules can be tested directly.
Config parse_config_file(const path& file);

// Replace the "palette" and "colors" blocks of config.json from `cfg` (other
// settings preserved) and update the cached config returned by get_config().
// Both are written together because "colors" entries reference palette slots
// by their current names. Returns false if the file could not be written.
bool save_colors(const Config& cfg);

// Return the user-configured shortcut display string (e.g. "Ctrl+O") for the
// given dotted action id, or `fallback` if none is configured.
xstring config_shortcut(const std::string& id, const xstring& fallback);

// Replace the "shortcuts" block of config.json with `shortcuts` (action id ->
// display string; an empty display persists "no shortcut"). Other settings
// in the file are preserved. Subsequent config_shortcut() calls see the new
// values. Returns false if the file could not be written.
bool save_shortcuts(const std::map<std::string, xstring>& shortcuts);
