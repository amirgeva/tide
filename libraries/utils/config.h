#pragma once

#include <filesystem>
#include <string>
#include "xstring.h"

using std::filesystem::path;

path get_config_directory();
path get_config_file();
int tab_size();

struct ColorPair
{
	short fg;
	short bg;
};

struct Config
{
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
	PAIR_SYNTAX_NUMBER   = 21
};

// Load (and lazily cache) the user config. If ~/.config/tide/config.json does
// not exist, a default file is written before returning.
const Config& get_config();

// Return the user-configured shortcut display string (e.g. "Ctrl+O") for the
// given dotted action id, or `fallback` if none is configured.
xstring config_shortcut(const std::string& id, const xstring& fallback);
