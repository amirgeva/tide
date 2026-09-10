#include "config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>

namespace pt = boost::property_tree;

namespace
{
	// ncurses basic 8-color values, replicated here to keep config.h free of
	// the ncurses include.
	constexpr short C_BLACK   = 0;
	constexpr short C_RED     = 1;
	constexpr short C_GREEN   = 2;
	constexpr short C_YELLOW  = 3;
	constexpr short C_BLUE    = 4;
	constexpr short C_MAGENTA = 5;
	constexpr short C_CYAN    = 6;
	constexpr short C_WHITE   = 7;

	void write_palette(pt::ptree& root, const Config& cfg)
	{
		// Written as an ordered array so slot order (and therefore which
		// terminal colour a slot degrades to on 8/16-colour terminals) is
		// preserved exactly.
		pt::ptree arr;
		for (const auto& slot : cfg.palette)
		{
			pt::ptree node;
			node.put("name", slot.name);
			node.put("index", slot.index);
			arr.push_back({"", node});
		}
		root.erase("palette");
		root.add_child("palette", arr);
	}

	void read_palette(const pt::ptree& root, Config& cfg)
	{
		auto arr = root.get_child_optional("palette");
		if (!arr) return;
		// Two phases: take every well-formed name first, then resolve
		// duplicates. Checking uniqueness while reading would wrongly reject
		// a file that merely swaps two default names.
		size_t i = 0;
		for (const auto& item : *arr)
		{
			if (i >= cfg.palette.size()) break;
			if (auto name = item.second.get_optional<std::string>("name"))
				if (valid_slot_name(Config{}, short(i), *name)) // format only
					cfg.palette[i].name = *name;
			if (auto index = item.second.get_optional<int>("index"))
				cfg.palette[i].index = short(std::clamp(*index, 0, PALETTE_MAX_INDEX));
			++i;
		}
		// Earlier slots keep their name; a later duplicate gets a neutral one.
		for (size_t a = 1; a < cfg.palette.size(); ++a)
			for (size_t b = 0; b < a; ++b)
				if (slot_from_name(cfg, cfg.palette[a].name, -1) == short(b))
				{
					cfg.palette[a].name = "slot" + std::to_string(a);
					break;
				}
	}

	void write_colors(pt::ptree& root, const Config& cfg)
	{
		pt::ptree colors;
		for (const auto& e : color_entries())
		{
			const ColorPair& cp = cfg.*(e.member);
			pt::ptree node;
			node.put("fg", slot_name(cfg, cp.fg));
			node.put("bg", slot_name(cfg, cp.bg));
			colors.add_child(e.key, node);
		}
		root.erase("colors");
		root.add_child("colors", colors);
	}

	// Must run after read_palette so names resolve against the user's slots.
	void read_colors(const pt::ptree& root, Config& cfg)
	{
		auto colors = root.get_child_optional("colors");
		if (!colors) return;
		for (const auto& e : color_entries())
		{
			auto sub = colors->get_child_optional(e.key);
			if (!sub) continue;
			ColorPair& cp = cfg.*(e.member);
			if (auto fg = sub->get_optional<std::string>("fg"))
				cp.fg = slot_from_name(cfg, *fg, cp.fg);
			if (auto bg = sub->get_optional<std::string>("bg"))
				cp.bg = slot_from_name(cfg, *bg, cp.bg);
		}
	}

	void write_default_config(const path& file, const Config& cfg)
	{
		pt::ptree root;
		write_palette(root, cfg);
		write_colors(root, cfg);
		root.put("change_debounce_ms", cfg.change_debounce_ms);
		pt::write_json(file.string(), root);
	}

	Config load_or_create()
	{
		path file = get_config_file();
		if (!std::filesystem::exists(file))
		{
			Config cfg = default_config();
			try { write_default_config(file, cfg); }
			catch (...) { /* best-effort write; keep defaults in memory */ }
			return cfg;
		}
		return parse_config_file(file);
	}

	Config& cached_config()
	{
		static Config cfg = load_or_create();
		return cfg;
	}
}

Config parse_config_file(const path& file)
{
	Config cfg = default_config();
	try
	{
		pt::ptree root;
		pt::read_json(file.string(), root);
		read_palette(root, cfg);
		read_colors(root, cfg);
		if (auto v = root.get_optional<int>("change_debounce_ms"))
			cfg.change_debounce_ms = *v;
	}
	catch (...)
	{
		// On parse error, silently fall back to defaults.
	}
	return cfg;
}

const std::vector<ColorEntry>& color_entries()
{
	static const std::vector<ColorEntry> entries = {
		{"text",             PAIR_TEXT,             &Config::text,             "Editor text"},
		{"selection",        PAIR_SELECTION,        &Config::selection,        "Editor selection"},
		{"menu",             PAIR_MENU,             &Config::menu,             "Menu items"},
		{"menu_title",       PAIR_MENU_TITLE,       &Config::menu_title,       "Active menu / highlighted item"},
		{"menu_hotkey",      PAIR_MENU_HOTKEY,      &Config::menu_hotkey,      "Menu hotkey letter"},
		{"dialog",           PAIR_DIALOG,           &Config::dialog,           "Dialog body"},
		{"dialog_input",     PAIR_DIALOG_INPUT,     &Config::dialog_input,     "Dialog input field / list"},
		{"button_normal",    PAIR_BUTTON_NORMAL,    &Config::button_normal,    "Button"},
		{"button_focused",   PAIR_BUTTON_FOCUSED,   &Config::button_focused,   "Focused button"},
		{"shadow",           PAIR_SHADOW,           &Config::shadow,           "Dialog drop shadow"},
		{"target",           PAIR_TARGET,           &Config::target,           "Project pane: build target"},
		{"active_target",    PAIR_ACTIVE_TARGET,    &Config::active_target,    "Project pane: active target"},
		{"syntax_type",      PAIR_SYNTAX_TYPE,      &Config::syntax_type,      "Syntax: type / class / enum"},
		{"syntax_function",  PAIR_SYNTAX_FUNCTION,  &Config::syntax_function,  "Syntax: function / method"},
		{"syntax_macro",     PAIR_SYNTAX_MACRO,     &Config::syntax_macro,     "Syntax: macro"},
		{"syntax_keyword",   PAIR_SYNTAX_KEYWORD,   &Config::syntax_keyword,   "Syntax: keyword"},
		{"syntax_namespace", PAIR_SYNTAX_NAMESPACE, &Config::syntax_namespace, "Syntax: namespace"},
		{"syntax_member",    PAIR_SYNTAX_MEMBER,    &Config::syntax_member,    "Syntax: member / enum value"},
		{"syntax_comment",   PAIR_SYNTAX_COMMENT,   &Config::syntax_comment,   "Syntax: comment"},
		{"syntax_string",    PAIR_SYNTAX_STRING,    &Config::syntax_string,    "Syntax: string literal"},
		{"syntax_number",    PAIR_SYNTAX_NUMBER,    &Config::syntax_number,    "Syntax: number literal"},
	};
	return entries;
}

const std::vector<PaletteSlot>& default_palette()
{
	static const std::vector<PaletteSlot> slots = {
		{"black", 0}, {"red", 1}, {"green", 2}, {"yellow", 3},
		{"blue", 4}, {"magenta", 5}, {"cyan", 6}, {"white", 7},
		{"bright_black", 8}, {"bright_red", 9}, {"bright_green", 10}, {"bright_yellow", 11},
		{"bright_blue", 12}, {"bright_magenta", 13}, {"bright_cyan", 14}, {"bright_white", 15},
	};
	return slots;
}

namespace
{
	bool iequals(const std::string& a, const std::string& b)
	{
		if (a.size() != b.size()) return false;
		for (size_t i = 0; i < a.size(); ++i)
			if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
				return false;
		return true;
	}

	bool slot_in_range(short slot) { return slot >= 0 && slot < PALETTE_SIZE; }
}

const std::string& slot_name(const Config& cfg, short slot)
{
	if (slot_in_range(slot) && size_t(slot) < cfg.palette.size())
		return cfg.palette[size_t(slot)].name;
	return default_palette()[size_t(std::clamp<int>(slot, 0, PALETTE_SIZE - 1))].name;
}

short slot_from_name(const Config& cfg, const std::string& name, short fallback)
{
	for (size_t i = 0; i < cfg.palette.size() && i < size_t(PALETTE_SIZE); ++i)
		if (iequals(cfg.palette[i].name, name)) return short(i);
	// Legacy / default names still resolve after a slot has been renamed.
	const auto& defaults = default_palette();
	for (size_t i = 0; i < defaults.size(); ++i)
		if (iequals(defaults[i].name, name)) return short(i);
	if (!name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isdigit(c); }))
	{
		const int n = std::atoi(name.c_str());
		if (n >= 0 && n < PALETTE_SIZE) return short(n);
	}
	return fallback;
}

short resolve_terminal_color(const Config& cfg, short slot, int terminal_colors)
{
	if (!slot_in_range(slot)) slot = 0;
	if (terminal_colors >= 256 && size_t(slot) < cfg.palette.size())
		return short(std::clamp<int>(cfg.palette[size_t(slot)].index, 0, PALETTE_MAX_INDEX));
	if (terminal_colors >= PALETTE_SIZE) return slot;
	return short(slot % 8);
}

bool valid_slot_name(const Config& cfg, short slot, const std::string& name)
{
	if (name.empty() || name.size() > PALETTE_NAME_MAX) return false;
	for (unsigned char c : name)
		if (!std::isalnum(c) && c != '_' && c != '-') return false;
	for (size_t i = 0; i < cfg.palette.size(); ++i)
		if (short(i) != slot && iequals(cfg.palette[i].name, name)) return false;
	return true;
}

Config default_config()
{
	// Turbo C++ inspired palette.
	Config c;
	c.palette = default_palette();
	c.text          = { C_YELLOW, C_BLUE  };  // editor: yellow on blue
	c.menu          = { C_BLACK,  C_WHITE };  // menu items: black on light gray
	c.menu_title    = { C_BLACK,  C_GREEN };  // active menu / highlighted item: black on green
	c.menu_hotkey   = { C_RED,    C_WHITE };  // hotkey letter: red on light gray
	c.selection     = { C_WHITE,  C_CYAN  };  // editor selection: white on cyan
	c.dialog        = { C_BLACK,  C_WHITE };  // dialog body: black on light gray
	c.dialog_input  = { C_WHITE,  C_BLUE  };  // input field: white on blue
	c.button_normal = { C_BLACK,  C_WHITE };  // unfocused button: black on light gray
	c.button_focused= { C_WHITE,  C_GREEN };  // focused button: white on green
	c.shadow        = { C_BLACK,  C_BLACK };  // drop shadow: solid black block
	c.target        = { C_CYAN,   C_BLUE  };  // project pane: target name
	c.active_target = { C_YELLOW, C_RED   };  // active build target highlight
	c.syntax_type      = { C_GREEN,   C_BLUE };  // type / class / struct / enum
	c.syntax_function  = { C_WHITE,   C_BLUE };  // function / method
	c.syntax_macro     = { C_MAGENTA, C_BLUE };  // preprocessor macro
	c.syntax_keyword   = { C_WHITE,   C_BLUE };  // language keywords
	c.syntax_namespace = { C_GREEN,   C_BLUE };  // namespaces (treat like types)
	c.syntax_member    = { C_YELLOW,  C_BLUE };  // struct/class members blend with vars
	c.syntax_comment   = { C_BLACK,   C_BLUE };  // muted comments
	c.syntax_string    = { C_GREEN,   C_BLUE };  // string / char literals
	c.syntax_number    = { C_RED,     C_BLUE };  // numeric literals
	return c;
}

path get_config_directory()
{
	// HOME may legitimately be unset (cron, sandboxes); constructing a path
	// from nullptr is undefined behaviour, so degrade to a writable fallback.
	static const path home_dir = std::getenv("HOME") ? std::getenv("HOME") : "/tmp";
	static const path config_dir = home_dir / ".config" / "tide";
	std::filesystem::create_directories(config_dir);
	return config_dir;
}

path get_config_file()
{
	return get_config_directory() / "config.json";
}

int tab_size()
{
	return 4; // Default tab size
}

const Config& get_config()
{
	return cached_config();
}

bool save_colors(const Config& cfg)
{
	pt::ptree root;
	path file = get_config_file();
	if (std::filesystem::exists(file))
	{
		try { pt::read_json(file.string(), root); }
		catch (...) { root.clear(); }
	}
	write_palette(root, cfg);
	write_colors(root, cfg);
	if (!root.get_optional<int>("change_debounce_ms"))
		root.put("change_debounce_ms", cfg.change_debounce_ms);
	try
	{
		pt::write_json(file.string(), root);
	}
	catch (...)
	{
		return false;
	}
	Config& cached = cached_config();
	cached.palette = cfg.palette;
	for (const auto& e : color_entries())
		cached.*(e.member) = cfg.*(e.member);
	return true;
}

namespace
{
	pt::ptree read_config_tree()
	{
		pt::ptree root;
		path file = get_config_file();
		if (std::filesystem::exists(file))
		{
			try { pt::read_json(file.string(), root); }
			catch (...) { root.clear(); }
		}
		return root;
	}

	// Cache of the JSON file for shortcut lookups. Re-read on first use and
	// replaced wholesale by save_shortcuts().
	pt::ptree& shortcuts_root()
	{
		static pt::ptree root;
		static bool loaded = false;
		if (!loaded)
		{
			loaded = true;
			root = read_config_tree();
		}
		return root;
	}

	// ptree treats '.' as a path separator, which would split "file.new"
	// into nested nodes. Use '/' as the separator so the id is one literal key.
	pt::ptree::path_type shortcut_path(const std::string& id)
	{
		return pt::ptree::path_type(id, '/');
	}
}

xstring config_shortcut(const std::string& id, const xstring& fallback)
{
	auto& root = shortcuts_root();
	auto sub = root.get_child_optional("shortcuts");
	if (!sub) return fallback;
	auto v = sub->get_optional<std::string>(shortcut_path(id));
	return v ? xstring(*v) : fallback;
}

bool save_shortcuts(const std::map<std::string, xstring>& shortcuts)
{
	pt::ptree root = read_config_tree();
	root.erase("shortcuts");
	pt::ptree sub;
	for (const auto& [id, display] : shortcuts)
		sub.put(shortcut_path(id), std::string(display));
	root.add_child("shortcuts", sub);
	try
	{
		pt::write_json(get_config_file().string(), root);
	}
	catch (...)
	{
		return false;
	}
	shortcuts_root() = root;
	return true;
}
