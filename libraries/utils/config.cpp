#include "config.h"

#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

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

	short name_to_color(const std::string& name, short fallback)
	{
		static const std::unordered_map<std::string, short> map = {
			{"black",   C_BLACK},
			{"red",     C_RED},
			{"green",   C_GREEN},
			{"yellow",  C_YELLOW},
			{"blue",    C_BLUE},
			{"magenta", C_MAGENTA},
			{"cyan",    C_CYAN},
			{"white",   C_WHITE}
		};
		auto it = map.find(name);
		return (it == map.end()) ? fallback : it->second;
	}

	const char* color_to_name(short c)
	{
		switch (c)
		{
			case C_BLACK:   return "black";
			case C_RED:     return "red";
			case C_GREEN:   return "green";
			case C_YELLOW:  return "yellow";
			case C_BLUE:    return "blue";
			case C_MAGENTA: return "magenta";
			case C_CYAN:    return "cyan";
			case C_WHITE:   return "white";
		}
		return "white";
	}

	Config make_defaults()
	{
		// Turbo C++ inspired palette.
		Config c;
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

	void write_pair(pt::ptree& parent, const std::string& key, const ColorPair& cp)
	{
		pt::ptree node;
		node.put("fg", color_to_name(cp.fg));
		node.put("bg", color_to_name(cp.bg));
		parent.add_child(key, node);
	}

	void read_pair(const pt::ptree& parent, const std::string& key, ColorPair& cp)
	{
		auto sub = parent.get_child_optional(key);
		if (!sub)
			return;
		if (auto fg = sub->get_optional<std::string>("fg"))
			cp.fg = name_to_color(*fg, cp.fg);
		if (auto bg = sub->get_optional<std::string>("bg"))
			cp.bg = name_to_color(*bg, cp.bg);
	}

	void write_default_config(const path& file, const Config& cfg)
	{
		pt::ptree root, colors;
		write_pair(colors, "text",            cfg.text);
		write_pair(colors, "menu",            cfg.menu);
		write_pair(colors, "menu_title",      cfg.menu_title);
		write_pair(colors, "menu_hotkey",     cfg.menu_hotkey);
		write_pair(colors, "selection",       cfg.selection);
		write_pair(colors, "dialog",          cfg.dialog);
		write_pair(colors, "dialog_input",    cfg.dialog_input);
		write_pair(colors, "button_normal",   cfg.button_normal);
		write_pair(colors, "button_focused",  cfg.button_focused);
		write_pair(colors, "shadow",          cfg.shadow);
		write_pair(colors, "target",          cfg.target);
		write_pair(colors, "active_target",   cfg.active_target);
		write_pair(colors, "syntax_type",      cfg.syntax_type);
		write_pair(colors, "syntax_function",  cfg.syntax_function);
		write_pair(colors, "syntax_macro",     cfg.syntax_macro);
		write_pair(colors, "syntax_keyword",   cfg.syntax_keyword);
		write_pair(colors, "syntax_namespace", cfg.syntax_namespace);
		write_pair(colors, "syntax_member",    cfg.syntax_member);
		write_pair(colors, "syntax_comment",   cfg.syntax_comment);
		write_pair(colors, "syntax_string",    cfg.syntax_string);
		write_pair(colors, "syntax_number",    cfg.syntax_number);
		root.add_child("colors", colors);
		root.put("change_debounce_ms", cfg.change_debounce_ms);
		pt::write_json(file.string(), root);
	}

	Config load_or_create()
	{
		Config cfg = make_defaults();
		path file = get_config_file();
		if (!std::filesystem::exists(file))
		{
			try { write_default_config(file, cfg); }
			catch (...) { /* best-effort write; keep defaults in memory */ }
			return cfg;
		}
		try
		{
			pt::ptree root;
			pt::read_json(file.string(), root);
			if (auto colors = root.get_child_optional("colors"))
			{
				read_pair(*colors, "text",            cfg.text);
				read_pair(*colors, "menu",            cfg.menu);
				read_pair(*colors, "menu_title",      cfg.menu_title);
				read_pair(*colors, "menu_hotkey",     cfg.menu_hotkey);
				read_pair(*colors, "selection",       cfg.selection);
				read_pair(*colors, "dialog",          cfg.dialog);
				read_pair(*colors, "dialog_input",    cfg.dialog_input);
				read_pair(*colors, "button_normal",   cfg.button_normal);
				read_pair(*colors, "button_focused",  cfg.button_focused);
				read_pair(*colors, "shadow",          cfg.shadow);
				read_pair(*colors, "target",          cfg.target);
				read_pair(*colors, "active_target",   cfg.active_target);
				read_pair(*colors, "syntax_type",      cfg.syntax_type);
				read_pair(*colors, "syntax_function",  cfg.syntax_function);
				read_pair(*colors, "syntax_macro",     cfg.syntax_macro);
				read_pair(*colors, "syntax_keyword",   cfg.syntax_keyword);
				read_pair(*colors, "syntax_namespace", cfg.syntax_namespace);
				read_pair(*colors, "syntax_member",    cfg.syntax_member);
				read_pair(*colors, "syntax_comment",   cfg.syntax_comment);
				read_pair(*colors, "syntax_string",    cfg.syntax_string);
				read_pair(*colors, "syntax_number",    cfg.syntax_number);
			}
			if (auto v = root.get_optional<int>("change_debounce_ms"))
				cfg.change_debounce_ms = *v;
		}
		catch (...)
		{
			// On parse error, silently fall back to defaults.
		}
		return cfg;
	}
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
	static const Config cfg = load_or_create();
	return cfg;
}

namespace
{
	// Cache of the JSON file for shortcut lookups. Re-read on first use.
	pt::ptree& shortcuts_root()
	{
		static pt::ptree root;
		static bool loaded = false;
		if (!loaded)
		{
			loaded = true;
			path file = get_config_file();
			if (std::filesystem::exists(file))
			{
				try { pt::read_json(file.string(), root); }
				catch (...) { root.clear(); }
			}
		}
		return root;
	}
}

xstring config_shortcut(const std::string& id, const xstring& fallback)
{
	auto& root = shortcuts_root();
	auto sub = root.get_child_optional("shortcuts");
	if (!sub) return fallback;
	auto v = sub->get_optional<std::string>(id);
	return v ? xstring(*v) : fallback;
}
