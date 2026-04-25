#include "menu.h"
#include "screen.h"
#include "config.h"
#include "keys.h"
#include <cctype>
#include <sstream>

namespace
{
	// Parse a shortcut display like "Ctrl+O", "Alt+F4", "F3", "Esc" into the
	// ncurses key value get_key() returns. Returns 0 on failure.
	int parse_shortcut_key(const xstring& display)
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
			{
				std::string name = "KEY_F(" + std::to_string(n) + ")";
				Key k = get_key(name);
				return k.is_valid() ? k.value() : 0;
			}
		}

		if (tail.size() == 1)
		{
			char c = char(std::toupper(static_cast<unsigned char>(tail[0])));
			if (alt && c >= 'A' && c <= 'Z')
				return 160 + (c - 'A' + 1);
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
}

void MenuItem::parse_text(const xstring& text)
{
	auto p = text.find('&');
	if (p==std::string::npos || (p+1)>=text.length())
	{
		m_Prefix = text;
		m_Postfix = "";
		m_Hotkey = 0;
	}
	else
	{
		m_Prefix = text.substr(0, p);
		m_Postfix = text.substr(p + 2);
		m_Hotkey = text[p + 1];
	}
}

MenuItem::MenuItem(const xstring& text, const CallbackFunction& callback)
	: m_Callback(callback)
{
	parse_text(text);
}

MenuItem::MenuItem(const xstring& text, const MenuPtr& submenu)
	: m_Submenu(submenu)
{
	parse_text(text);
}


void MenuItem::draw(ScreenBuffer& buf, const Rect& rect, bool vertical,
	bool draw_submenus, bool highlighted) const
{
	if (rect.y < 0 || rect.x < 0) return;
	const Color text_color   = highlighted ? PAIR_MENU_TITLE : PAIR_MENU;
	const Color hotkey_color = highlighted ? PAIR_MENU_TITLE : PAIR_MENU_HOTKEY;
	int x = rect.x;
	if (!m_Prefix.empty())
	{
		buf.set_text(size_t(rect.y), size_t(x), std::string(m_Prefix), text_color);
		x += int(m_Prefix.length());
	}
	if (m_Hotkey != 0)
	{
		buf.set_text(size_t(rect.y), size_t(x), std::string(1, m_Hotkey), hotkey_color);
		x += 1;
	}
	if (!m_Postfix.empty())
	{
		buf.set_text(size_t(rect.y), size_t(x), std::string(m_Postfix), text_color);
		x += int(m_Postfix.length());
	}
	// Compute right-side reservations: submenu arrow and/or shortcut label.
	int right_reserve = 0;
	if (m_Submenu && vertical) right_reserve += 2;
	int shortcut_w = (vertical && has_shortcut())
		? int(m_ShortcutName.length()) : 0;
	if (shortcut_w > 0) right_reserve += shortcut_w + 2; // 2-col gap on the left

	int pad_end = rect.x + rect.w - right_reserve;
	if (x < pad_end)
		buf.set_text(size_t(rect.y), size_t(x),
			std::string(size_t(pad_end - x), ' '), text_color);
	if (shortcut_w > 0)
	{
		buf.set_text(size_t(rect.y), size_t(pad_end + 2),
			std::string(m_ShortcutName), text_color);
	}
	if (m_Submenu && vertical)
	{
		buf.set_text(size_t(rect.y), size_t(rect.x + rect.w - 2),
			std::string(" >"), text_color);
	}
	else if (!vertical && x < rect.x + rect.w)
	{
		buf.set_text(size_t(rect.y), size_t(x),
			std::string(size_t(rect.x + rect.w - x), ' '), text_color);
	}
	if (draw_submenus && m_Submenu && m_Submenu->is_visible())
	{
		m_Submenu->draw(buf);
	}
}

xstring MenuItem::get_text() const
{
	return m_Prefix + (m_Hotkey != 0 ? xstring(m_Hotkey) : "") + m_Postfix;
}

char MenuItem::get_hotkey() const
{
	return m_Hotkey;
}

void MenuItem::trigger() const
{
	if (m_Callback)
		m_Callback();
}

Size MenuItem::get_size() const
{
	Size res(int(get_text().length()), 1);
	if (m_Submenu)
		res.w += 2; // for submenu indicator
	if (has_shortcut())
		res.w += 4 + int(m_ShortcutName.length()); // gap + display
	return res;
}

void MenuItem::set_shortcut(const xstring& display)
{
	m_ShortcutName = display;
	m_ShortcutKey  = parse_shortcut_key(display);
	if (m_ShortcutKey == 0) m_ShortcutName.clear();
}


void Menu::add_item(const xstring& text, const CallbackFunction& callback)
{
	m_Items.emplace_back(text, callback);
	m_BoundingRect.reset();
}

void Menu::add_item(const MenuItem& item)
{
	m_Items.push_back(item);
	m_BoundingRect.reset();
}

void Menu::calculate_rect(const Point& position)
{
	Size size;
	if (m_IsSubmenu)
	{
		int max_width = 0;
		for (const auto& item : m_Items)
		{
			Size item_size = item.get_size();
			if (item_size.w > max_width)
				max_width = item_size.w;
		}
		max_width += 2; // 1-col padding on each side inside the bounding rect
		size = Size(max_width, int(m_Items.size()));
		int dy = 0;
		for (const auto& item : m_Items)
		{
			if (item.get_submenu())
			{
				item.get_submenu()->calculate_rect(position + Point{size.w, dy});
			}
			++dy;
		}
	}
	else
	{
		int total_width = 0, x=1;
		for (const auto& item : m_Items)
		{
			if (item.get_submenu())
			{
				// Drop submenus to y = position.y + 2 so the menu bar (at y=position.y)
				// remains visible and the submenu's top border sits one row below it.
				item.get_submenu()->calculate_rect(position + Point{x, 2});
			}
			Size item_size = item.get_size();
			total_width += item_size.w; // spacing
			x += item_size.w;
		}
		size=Size(total_width, 1);
	}
	m_BoundingRect = Rect(position, size);
}

void Menu::draw_vertical(ScreenBuffer& buf) const
{
	Rect rect = *m_BoundingRect;
	const Point position = Point{rect.x, rect.y};
	Rect border_rect = rect.grown(Size(1,1));
	// Pre-fill the interior with menu colours so unused padding columns
	// don't bleed through to the background.
	std::string blank(size_t(m_BoundingRect->w), ' ');
	for (int i = 0; i < m_BoundingRect->h; ++i)
		buf.set_text(size_t(position.y + i), size_t(position.x), blank, PAIR_MENU);
	buf.draw_rect(border_rect, PAIR_MENU, 1); // double-line border
	for (size_t i = 0; i < m_Items.size(); ++i)
	{
		Rect item_rect{position.x + 1, position.y + int(i), m_BoundingRect->w - 2, 1};
		bool highlighted = (int(i) == m_ActiveIndex);
		// Paint the row background with the highlight colour first so the
		// padding cells (left/right of the text) are also tinted green.
		if (highlighted)
		{
			buf.set_text(size_t(item_rect.y), size_t(position.x),
				std::string(size_t(m_BoundingRect->w), ' '), PAIR_MENU_TITLE);
		}
		m_Items[i].draw(buf, item_rect, true, true, highlighted);
	}
}

void Menu::set_visible(bool v)
{
	const bool was_visible = m_Visible;
	m_Visible = v;
	if (v && !was_visible)
		m_ActiveIndex = 0;
}

void Menu::reset_visibility()
{
	m_Visible = false;
	m_ActiveIndex = 0;
	for(auto& item : m_Items)
	{
		if (item.get_submenu())
			item.get_submenu()->reset_visibility();
	}
}

bool Menu::any_submenu_visible() const
{
	for (const auto& item : m_Items)
	{
		if (item.get_submenu() && item.get_submenu()->is_visible())
			return true;
	}
	return false;
}

int Menu::visible_submenu_index() const
{
	for (size_t i = 0; i < m_Items.size(); ++i)
	{
		if (m_Items[i].get_submenu() && m_Items[i].get_submenu()->is_visible())
			return int(i);
	}
	return -1;
}

Menu* Menu::deepest_visible_submenu()
{
	int idx = visible_submenu_index();
	if (idx < 0) return nullptr;
	Menu* current = m_Items[size_t(idx)].get_submenu().get();
	while (current)
	{
		int sub_idx = current->visible_submenu_index();
		if (sub_idx < 0) break;
		current = current->m_Items[size_t(sub_idx)].get_submenu().get();
	}
	return current;
}

void Menu::move_active(int delta)
{
	if (m_Items.empty()) return;
	const int n = int(m_Items.size());
	m_ActiveIndex = ((m_ActiveIndex + delta) % n + n) % n;
}

void Menu::activate_current()
{
	if (m_ActiveIndex < 0 || m_ActiveIndex >= int(m_Items.size())) return;
	auto& item = m_Items[size_t(m_ActiveIndex)];
	if (auto sub = item.get_submenu())
	{
		sub->set_visible(true);
	}
	else
	{
		item.trigger();
		m_ActionTriggered = true;
	}
}

void Menu::navigate_menubar_step(int delta)
{
	if (m_Items.empty()) return;
	const int n = int(m_Items.size());
	int cur = visible_submenu_index();
	if (cur < 0) cur = m_ActiveIndex;
	if (cur >= 0 && cur < n)
	{
		if (auto sub = m_Items[size_t(cur)].get_submenu())
			sub->reset_visibility();
	}
	for (int step = 1; step <= n; ++step)
	{
		int next = ((cur + delta * step) % n + n) % n;
		if (m_Items[size_t(next)].get_submenu())
		{
			m_Items[size_t(next)].get_submenu()->set_visible(true);
			m_ActiveIndex = next;
			return;
		}
	}
}

void Menu::clear_action_triggered_recursive()
{
	m_ActionTriggered = false;
	for (auto& item : m_Items)
	{
		if (item.get_submenu())
			item.get_submenu()->clear_action_triggered_recursive();
	}
}

void Menu::draw_horizontal(ScreenBuffer& buf) const
{
	const Point position = Point{m_BoundingRect->x, m_BoundingRect->y};
	// Fill the entire menu bar row with the menu background so the bar reads
	// as a continuous strip across the screen (Turbo C++ style).
	buf.set_text(size_t(position.y), 0, std::string(buf.width(), ' '), PAIR_MENU);
	const int active_visible_idx = visible_submenu_index();
	int x = 1;
	for (size_t i = 0; i < m_Items.size(); ++i)
	{
		const auto& sub = m_Items[i];
		bool highlighted = (active_visible_idx >= 0 && int(i) == active_visible_idx);
		Rect item_rect{position.x + x, position.y, int(sub.get_text().length()), 1};
		if (highlighted)
		{
			// Paint the highlight under the item, including a 1-col pad on
			// each side, so the green block looks cohesive.
			int pad_x = std::max(0, item_rect.x - 1);
			int pad_w = item_rect.w + (item_rect.x - pad_x) + 1;
			buf.set_text(size_t(position.y), size_t(pad_x),
				std::string(size_t(pad_w), ' '), PAIR_MENU_TITLE);
		}
		sub.draw(buf, item_rect, false, false, highlighted);
		x += int(sub.get_text().length()) + 2;
	}
	// Second pass: draw visible submenus on top of the bar.
	for (const auto& sub : m_Items)
	{
		if (sub.get_submenu() && sub.get_submenu()->is_visible())
			sub.get_submenu()->draw(buf);
	}
}

void Menu::draw(ScreenBuffer& buf) const
{
	if (!m_BoundingRect.has_value())
		return; // Nothing to draw
	if (m_IsSubmenu)
		draw_vertical(buf);
	else
		draw_horizontal(buf);
}

bool Menu::dispatch_shortcut(int key)
{
	for (auto& item : m_Items)
	{
		if (item.has_shortcut() && item.shortcut_key() == key)
		{
			item.trigger();
			m_ActionTriggered = true;
			return true;
		}
		if (auto sub = item.get_submenu())
		{
			if (sub->dispatch_shortcut(key))
			{
				m_ActionTriggered = true;
				return true;
			}
		}
	}
	return false;
}

void Menu::activate_menu_by_hotkey(char hotkey)
{
	hotkey = static_cast<char>(std::toupper(static_cast<unsigned char>(hotkey)));
	for (size_t i = 0; i < m_Items.size(); ++i)
	{
		auto& item = m_Items[i];
		if (std::toupper(static_cast<unsigned char>(item.get_hotkey())) == hotkey)
		{
			m_ActiveIndex = int(i);
			if (item.get_submenu())
			{
				item.get_submenu()->set_visible(true);
			}
			else
			{
				item.trigger();
				m_ActionTriggered = true;
			}
			break;
		}
	}
}

bool Menu::handle_mouse(const MouseEvent& e)
{
	// Pass the event to the deepest visible submenu first; it gets first
	// crack at clicks inside its own rect. action_triggered propagates back
	// up the same way as in handle_key().
	for (auto& item : m_Items)
	{
		auto sub = item.get_submenu();
		if (sub && sub->is_visible())
		{
			if (sub->handle_mouse(e))
			{
				if (sub->action_triggered())
				{
					sub->reset_visibility();
					sub->clear_action_triggered();
					m_ActionTriggered = true;
				}
				return true;
			}
		}
	}

	if (e.type != MouseEvent::PRESS || e.button != 1) return false;
	if (!m_BoundingRect.has_value()) return false;
	const Rect& r = *m_BoundingRect;

	if (m_IsSubmenu)
	{
		// Vertical submenu: only consume clicks that land inside the rect.
		if (e.x < r.x || e.x >= r.x + r.w || e.y < r.y || e.y >= r.y + r.h)
			return false;
		int item_idx = e.y - r.y;
		if (item_idx < 0 || item_idx >= int(m_Items.size())) return true;
		m_ActiveIndex = item_idx;
		auto& item = m_Items[size_t(item_idx)];
		if (auto child_sub = item.get_submenu())
		{
			// Only one sibling submenu can be open at a time.
			for (auto& it : m_Items)
				if (it.get_submenu()) it.get_submenu()->reset_visibility();
			child_sub->set_visible(true);
		}
		else
		{
			item.trigger();
			m_ActionTriggered = true;
		}
		return true;
	}

	// Menubar (horizontal). Only the menubar row matters for opening.
	if (e.y == r.y)
	{
		int x_iter = 1;
		for (size_t i = 0; i < m_Items.size(); ++i)
		{
			int item_w = int(m_Items[i].get_text().length());
			if (e.x >= r.x + x_iter && e.x < r.x + x_iter + item_w)
			{
				auto this_sub = m_Items[i].get_submenu();
				bool was_this_open = this_sub && this_sub->is_visible();
				reset_visibility();
				m_ActiveIndex = int(i);
				if (was_this_open)
				{
					// Click on already-open menu toggles it closed.
					m_ActionTriggered = true;
				}
				else if (this_sub)
				{
					this_sub->set_visible(true);
				}
				else
				{
					m_Items[i].trigger();
					m_ActionTriggered = true;
				}
				return true;
			}
			x_iter += item_w + 2;
		}
		// Click on menubar row but not on any item — eat without doing anything.
		return true;
	}

	// Click is below the menubar AND outside any visible submenu (the
	// recursion above already had a shot at submenu rects). Treat as a
	// dismiss: close any open menus and let the event continue to the
	// underlying window.
	if (any_submenu_visible())
	{
		reset_visibility();
		m_ActionTriggered = true;
	}
	return false;
}

void Menu::handle_key(int key)
{
	// Only the menubar (top-level) is dispatched to from outside; submenus are
	// reached through it.
	if (m_IsSubmenu)
		return;

	static const Key UP    = get_key("KEY_UP");
	static const Key DOWN  = get_key("KEY_DOWN");
	static const Key LEFT  = get_key("KEY_LEFT");
	static const Key RIGHT = get_key("KEY_RIGHT");
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;

	// Menubar is "active" only while one of its submenus is open. When it isn't,
	// the only useful key is a hotkey letter to open a menu.
	if (!any_submenu_visible())
	{
		if (key >= 32 && key <= 126)
			activate_menu_by_hotkey(static_cast<char>(key));
		return;
	}

	// Left / right navigate horizontally regardless of how deep we are.
	if (key == LEFT.value())  { navigate_menubar_step(-1); return; }
	if (key == RIGHT.value()) { navigate_menubar_step(+1); return; }

	Menu* deep = deepest_visible_submenu();
	if (!deep) return;

	if (key == UP.value())   { deep->move_active(-1); return; }
	if (key == DOWN.value()) { deep->move_active(+1); return; }

	if (key == ENTER_LF || key == ENTER_CR)
	{
		deep->activate_current();
	}
	else if (key >= 32 && key <= 126)
	{
		deep->activate_menu_by_hotkey(static_cast<char>(key));
	}
	else
	{
		return;
	}

	// If the deepest level fired a callback, collapse the entire chain so the
	// owner sees a single action_triggered on the menubar.
	if (deep->action_triggered())
	{
		reset_visibility();
		clear_action_triggered_recursive();
		m_ActionTriggered = true;
	}
}
