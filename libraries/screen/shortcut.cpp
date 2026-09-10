#include "shortcut.h"

#include <cctype>
#include <sstream>
#include <vector>

#include "keys.h"

namespace
{
	constexpr int ALT_BASE = 160; // Alt+A = 161 .. Alt+Z = 186 (see Screen::get_key)
	constexpr int MAX_FKEY = 12;

	int fkey_value(int n)
	{
		Key k = get_key("KEY_F(" + std::to_string(n) + ")");
		return k.is_valid() ? k.value() : 0;
	}
}

int shortcut_key_from_display(const xstring& display)
{
	if (display.empty()) return 0;
	std::string s(display);
	bool ctrl = false, alt = false, shift = false;
	std::string tail;
	std::stringstream ss(s);
	std::string part;
	std::vector<std::string> parts;
	while (std::getline(ss, part, '+'))
		parts.push_back(part);
	if (parts.empty()) return 0;
	for (size_t i = 0; i < parts.size() - 1; ++i)
	{
		std::string p = parts[i];
		for (auto& c : p) c = char(std::tolower(static_cast<unsigned char>(c)));
		if (p == "ctrl")  ctrl = true;
		else if (p == "alt") alt = true;
		else if (p == "shift") shift = true;
	}
	tail = parts.back();
	if (tail.empty()) return 0;
	(void)shift; // not used by terminal control sequences

	// Function keys: "F1" .. "F24" (whatever ncurses recognises).
	if (tail.size() >= 2 && (tail[0] == 'F' || tail[0] == 'f'))
	{
		int n = std::atoi(tail.c_str() + 1);
		if (n > 0)
			return fkey_value(n);
	}

	if (tail.size() == 1)
	{
		char c = char(std::toupper(static_cast<unsigned char>(tail[0])));
		if (alt && c >= 'A' && c <= 'Z')
			return ALT_BASE + (c - 'A' + 1);
		if (ctrl && c >= 'A' && c <= 'Z')
			return c - 'A' + 1; // Ctrl+A=1 .. Ctrl+Z=26
		return c;
	}

	std::string lower = tail;
	for (auto& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
	if (lower == "esc")    return 27;
	if (lower == "tab")    return 9;
	if (lower == "enter" || lower == "return") return 10;
	if (lower == "space")  return ' ';
	return 0;
}

xstring shortcut_display_from_key(int key)
{
	if (key == 27) return "Esc";
	if (key == 9) return "Tab";
	if (key == 10 || key == 13) return "Enter";
	if (key == ' ') return "Space";
	if (key >= 1 && key <= 26)
		return xstring("Ctrl+") + char('A' + key - 1);
	if (key > ALT_BASE && key <= ALT_BASE + 26)
		return xstring("Alt+") + char('A' + key - ALT_BASE - 1);
	if (key > ' ' && key < 127)
		return xstring(1, char(std::toupper(key)));
	for (int n = 1; n <= 24; ++n)
		if (fkey_value(n) == key)
			return xstring("F") + xstring(n);
	return xstring();
}

bool is_bindable_shortcut_key(int key)
{
	// Ctrl+H/I/J/M arrive as Backspace/Tab/LF/CR and would be indistinguishable
	// from those editing keys, so they are excluded.
	if (key >= 1 && key <= 26)
		return key != 8 && key != 9 && key != 10 && key != 13;
	if (key > ALT_BASE && key <= ALT_BASE + 26)
		return true;
	for (int n = 1; n <= MAX_FKEY; ++n)
		if (fkey_value(n) == key)
			return true;
	return false;
}
