#include "dialog.h"

#include <algorithm>
#include <cctype>

#include "config.h"
#include "keys.h"
#include "screen.h"

// ---------------- Label ----------------

void Label::draw(ScreenBuffer& buf, bool /*focused*/) const
{
	if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0) return;
	std::string row(size_t(m_Rect.w), ' ');
	size_t n = std::min(m_Text.size(), size_t(m_Rect.w));
	for (size_t i = 0; i < n; ++i)
		row[i] = m_Text[i];
	buf.set_text(size_t(m_Rect.y), size_t(m_Rect.x), row, PAIR_DIALOG);
}

// ---------------- Button ----------------

Button::Button(const Rect& r, const xstring& text, std::function<void()> on_click)
	: Widget(r)
	, m_OnClick(std::move(on_click))
{
	auto p = text.find('&');
	if (p == std::string::npos || (p + 1) >= text.length())
	{
		m_Prefix  = text;
		m_Postfix = "";
		m_Hotkey  = 0;
	}
	else
	{
		m_Prefix  = text.substr(0, p);
		m_Postfix = text.substr(p + 2);
		m_Hotkey  = text[p + 1];
	}
}

bool Button::handle_key(int key)
{
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;
	if (key == ENTER_LF || key == ENTER_CR || key == ' ')
	{
		activate();
		return true;
	}
	return false;
}

bool Button::handle_mouse(const MouseEvent& e)
{
	if (e.type == MouseEvent::PRESS && e.button == 1)
	{
		activate();
		return true;
	}
	return false;
}

void Button::draw(ScreenBuffer& buf, bool focused) const
{
	if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0) return;
	const Color color = focused ? PAIR_BUTTON_FOCUSED : PAIR_BUTTON_NORMAL;

	// Build "[ &Text ]" layout, centered inside the rect.
	std::string label;
	label.reserve(m_Prefix.size() + m_Postfix.size() + 1);
	label += std::string(m_Prefix);
	if (m_Hotkey != 0) label.push_back(m_Hotkey);
	label += std::string(m_Postfix);

	const int inner_w = std::max(0, m_Rect.w - 2);
	int pad_left = std::max(0, (inner_w - int(label.size())) / 2);

	// Whole-row fill, then place "[ ... ]" inside.
	std::string row(size_t(m_Rect.w), ' ');
	if (m_Rect.w >= 2)
	{
		row[0] = '[';
		row[size_t(m_Rect.w - 1)] = ']';
		for (size_t i = 0; i < label.size() && (1 + pad_left + int(i)) < m_Rect.w - 1; ++i)
			row[size_t(1 + pad_left + int(i))] = label[i];
	}
	buf.set_text(size_t(m_Rect.y), size_t(m_Rect.x), row, color);
}

// ---------------- Checkbox ----------------

Checkbox::Checkbox(const Rect& r, const xstring& label_with_hotkey, bool initial)
	: Widget(r)
	, m_Checked(initial)
{
	auto p = label_with_hotkey.find('&');
	if (p == std::string::npos || (p + 1) >= label_with_hotkey.length())
	{
		m_Prefix  = label_with_hotkey;
		m_Postfix = "";
		m_Hotkey  = 0;
	}
	else
	{
		m_Prefix  = label_with_hotkey.substr(0, p);
		m_Postfix = label_with_hotkey.substr(p + 2);
		m_Hotkey  = label_with_hotkey[p + 1];
	}
}

void Checkbox::draw(ScreenBuffer& buf, bool focused) const
{
	if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0) return;
	const Color text_color   = focused ? PAIR_MENU_TITLE : PAIR_DIALOG;
	const Color hotkey_color = focused ? PAIR_MENU_TITLE : PAIR_MENU_HOTKEY;

	std::string box(4, ' ');
	box[0] = '['; box[1] = m_Checked ? 'X' : ' '; box[2] = ']'; box[3] = ' ';
	int x = m_Rect.x;
	if (x + 4 > m_Rect.x + m_Rect.w) return;
	buf.set_text(size_t(m_Rect.y), size_t(x), box, text_color);
	x += 4;

	if (!m_Prefix.empty() && x < m_Rect.x + m_Rect.w)
	{
		buf.set_text(size_t(m_Rect.y), size_t(x), std::string(m_Prefix), text_color);
		x += int(m_Prefix.length());
	}
	if (m_Hotkey != 0 && x < m_Rect.x + m_Rect.w)
	{
		buf.set_text(size_t(m_Rect.y), size_t(x), std::string(1, m_Hotkey), hotkey_color);
		x += 1;
	}
	if (!m_Postfix.empty() && x < m_Rect.x + m_Rect.w)
	{
		buf.set_text(size_t(m_Rect.y), size_t(x), std::string(m_Postfix), text_color);
		x += int(m_Postfix.length());
	}
	if (x < m_Rect.x + m_Rect.w)
	{
		buf.set_text(size_t(m_Rect.y), size_t(x),
			std::string(size_t(m_Rect.x + m_Rect.w - x), ' '), text_color);
	}
}

bool Checkbox::handle_key(int key)
{
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;
	if (key == ' ' || key == ENTER_LF || key == ENTER_CR)
	{
		toggle();
		return true;
	}
	return false;
}

bool Checkbox::handle_mouse(const MouseEvent& e)
{
	if (e.type == MouseEvent::PRESS && e.button == 1)
	{
		toggle();
		return true;
	}
	return false;
}

// ---------------- InputField ----------------

InputField::InputField(const Rect& r, const xstring& initial)
	: Widget(r)
	, m_Text(initial)
	, m_Cursor(int(initial.size()))
{
	scroll_to_cursor();
}

void InputField::set_text(const xstring& t)
{
	m_Text = t;
	if (m_Cursor > int(m_Text.size())) m_Cursor = int(m_Text.size());
	scroll_to_cursor();
	if (m_OnChanged) m_OnChanged(m_Text);
}

void InputField::scroll_to_cursor()
{
	if (m_Rect.w <= 0)
	{
		m_ScrollOffset = 0;
		return;
	}
	if (m_Cursor < m_ScrollOffset) m_ScrollOffset = m_Cursor;
	if (m_Cursor >= m_ScrollOffset + m_Rect.w)
		m_ScrollOffset = m_Cursor - m_Rect.w + 1;
	if (m_ScrollOffset < 0) m_ScrollOffset = 0;
}

Point InputField::cursor_screen_pos() const
{
	int x = m_Rect.x + (m_Cursor - m_ScrollOffset);
	if (x < m_Rect.x) x = m_Rect.x;
	if (x > m_Rect.x + m_Rect.w - 1) x = m_Rect.x + m_Rect.w - 1;
	return Point{x, m_Rect.y};
}

void InputField::draw(ScreenBuffer& buf, bool /*focused*/) const
{
	if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0) return;
	std::string visible(size_t(m_Rect.w), ' ');
	for (int i = 0; i < m_Rect.w; ++i)
	{
		int src = m_ScrollOffset + i;
		if (src >= 0 && src < int(m_Text.size()))
			visible[size_t(i)] = m_Text[size_t(src)];
	}
	buf.set_text(size_t(m_Rect.y), size_t(m_Rect.x), visible, PAIR_DIALOG_INPUT);

	// Overlay a selection highlight if there is one. Drawn after the base
	// text so it cleanly replaces the selected substring's colour.
	if (has_selection())
	{
		int s_lo = sel_min();
		int s_hi = sel_max();
		int v_lo = std::max(0, s_lo - m_ScrollOffset);
		int v_hi = std::min(m_Rect.w, s_hi - m_ScrollOffset);
		if (v_hi > v_lo)
		{
			buf.set_text(size_t(m_Rect.y), size_t(m_Rect.x + v_lo),
				visible.substr(size_t(v_lo), size_t(v_hi - v_lo)),
				PAIR_SELECTION);
		}
	}
}

void InputField::select_all()
{
	if (m_Text.empty())
	{
		m_SelAnchor = -1;
		m_Cursor = 0;
	}
	else
	{
		m_SelAnchor = 0;
		m_Cursor = int(m_Text.size());
	}
	scroll_to_cursor();
}

void InputField::delete_selection()
{
	if (!has_selection()) return;
	int lo = sel_min();
	int hi = sel_max();
	m_Text.erase(size_t(lo), size_t(hi - lo));
	m_Cursor = lo;
	m_SelAnchor = -1;
	scroll_to_cursor();
}

bool InputField::handle_key(int key)
{
	static const Key LEFT_K  = get_key("KEY_LEFT");
	static const Key RIGHT_K = get_key("KEY_RIGHT");
	static const Key HOME_K  = get_key("KEY_HOME");
	static const Key END_K   = get_key("KEY_END");
	static const Key BACK_K  = get_key("KEY_BACKSPACE");
	static const Key DEL_K   = get_key("KEY_DC");

	if (key == LEFT_K.value())
	{
		clear_selection();
		if (m_Cursor > 0) { --m_Cursor; scroll_to_cursor(); }
		return true;
	}
	if (key == RIGHT_K.value())
	{
		clear_selection();
		if (m_Cursor < int(m_Text.size())) { ++m_Cursor; scroll_to_cursor(); }
		return true;
	}
	if (key == HOME_K.value())
	{
		clear_selection();
		m_Cursor = 0; scroll_to_cursor(); return true;
	}
	if (key == END_K.value())
	{
		clear_selection();
		m_Cursor = int(m_Text.size()); scroll_to_cursor(); return true;
	}
	if (key == BACK_K.value() || key == 127 || key == 8)
	{
		if (has_selection())
		{
			delete_selection();
		}
		else if (m_Cursor > 0)
		{
			m_Text.erase(size_t(m_Cursor - 1), 1);
			--m_Cursor;
			scroll_to_cursor();
		}
		if (m_OnChanged) m_OnChanged(m_Text);
		return true;
	}
	if (key == DEL_K.value())
	{
		if (has_selection())
			delete_selection();
		else if (m_Cursor < int(m_Text.size()))
			m_Text.erase(size_t(m_Cursor), 1);
		if (m_OnChanged) m_OnChanged(m_Text);
		return true;
	}
	if (key >= 32 && key <= 126)
	{
		if (has_selection())
			delete_selection();
		if (int(m_Text.size()) < m_MaxLength)
		{
			m_Text.insert(size_t(m_Cursor), 1, char(key));
			++m_Cursor;
			scroll_to_cursor();
			if (m_OnChanged) m_OnChanged(m_Text);
		}
		return true;
	}
	// Tab, arrows up/down, enter, etc. fall through to the dialog.
	return false;
}

bool InputField::handle_mouse(const MouseEvent& e)
{
	if (e.type != MouseEvent::PRESS || e.button != 1) return false;
	int rel = e.x - m_Rect.x;
	if (rel < 0) rel = 0;
	int new_cursor = m_ScrollOffset + rel;
	if (new_cursor > int(m_Text.size())) new_cursor = int(m_Text.size());
	if (new_cursor < 0) new_cursor = 0;
	clear_selection();
	m_Cursor = new_cursor;
	scroll_to_cursor();
	return true;
}

// ---------------- ListBox ----------------

void ListBox::set_items(std::vector<xstring> items)
{
	m_Items = std::move(items);
	if (m_SelectedIndex >= int(m_Items.size()))
		m_SelectedIndex = std::max(0, int(m_Items.size()) - 1);
	if (m_SelectedIndex < 0) m_SelectedIndex = 0;
	m_ScrollOffset = 0;
	scroll_to_selection();
}

xstring ListBox::selected_item() const
{
	if (m_SelectedIndex < 0 || m_SelectedIndex >= int(m_Items.size()))
		return xstring();
	return m_Items[size_t(m_SelectedIndex)];
}

void ListBox::scroll_to_selection()
{
	if (m_Rect.h <= 0)
	{
		m_ScrollOffset = 0;
		return;
	}
	if (m_SelectedIndex < m_ScrollOffset)
		m_ScrollOffset = m_SelectedIndex;
	if (m_SelectedIndex >= m_ScrollOffset + m_Rect.h)
		m_ScrollOffset = m_SelectedIndex - m_Rect.h + 1;
	if (m_ScrollOffset < 0) m_ScrollOffset = 0;
}

void ListBox::draw(ScreenBuffer& buf, bool focused) const
{
	if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0 || m_Rect.h <= 0) return;
	for (int row = 0; row < m_Rect.h; ++row)
	{
		int idx = m_ScrollOffset + row;
		std::string line(size_t(m_Rect.w), ' ');
		if (idx >= 0 && idx < int(m_Items.size()))
		{
			const xstring& s = m_Items[size_t(idx)];
			size_t n = std::min(s.size(), size_t(m_Rect.w));
			for (size_t i = 0; i < n; ++i)
				line[i] = s[i];
		}
		Color c = PAIR_DIALOG_INPUT;
		if (idx == m_SelectedIndex)
			c = focused ? PAIR_BUTTON_FOCUSED : PAIR_SELECTION;
		buf.set_text(size_t(m_Rect.y + row), size_t(m_Rect.x), line, c);
	}
}

bool ListBox::handle_key(int key)
{
	static const Key UP_K    = get_key("KEY_UP");
	static const Key DOWN_K  = get_key("KEY_DOWN");
	static const Key PGUP_K  = get_key("KEY_PPAGE");
	static const Key PGDN_K  = get_key("KEY_NPAGE");
	static const Key HOME_K  = get_key("KEY_HOME");
	static const Key END_K   = get_key("KEY_END");
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;

	if (m_Items.empty()) return false;
	int prev = m_SelectedIndex;
	int last = int(m_Items.size()) - 1;

	if (key == UP_K.value())
	{
		if (m_SelectedIndex > 0) --m_SelectedIndex;
	}
	else if (key == DOWN_K.value())
	{
		if (m_SelectedIndex < last) ++m_SelectedIndex;
	}
	else if (key == PGUP_K.value())
	{
		m_SelectedIndex = std::max(0, m_SelectedIndex - std::max(1, m_Rect.h - 1));
	}
	else if (key == PGDN_K.value())
	{
		m_SelectedIndex = std::min(last, m_SelectedIndex + std::max(1, m_Rect.h - 1));
	}
	else if (key == HOME_K.value())
	{
		m_SelectedIndex = 0;
	}
	else if (key == END_K.value())
	{
		m_SelectedIndex = last;
	}
	else if (key == ENTER_LF || key == ENTER_CR)
	{
		if (m_OnActivate) m_OnActivate(m_SelectedIndex);
		return true;
	}
	else
	{
		return false;
	}

	if (m_SelectedIndex != prev)
	{
		scroll_to_selection();
		if (m_OnSelect) m_OnSelect(m_SelectedIndex);
	}
	return true;
}

bool ListBox::handle_mouse(const MouseEvent& e)
{
	if (e.type != MouseEvent::PRESS || e.button != 1) return false;
	if (m_Items.empty()) return true;
	if (e.y < m_Rect.y || e.y >= m_Rect.y + m_Rect.h) return false;

	int row = (e.y - m_Rect.y) + m_ScrollOffset;
	if (row < 0 || row >= int(m_Items.size())) return true;

	if (row == m_SelectedIndex && row == m_LastClickedIndex)
	{
		// Second consecutive click on the already-selected row — activate.
		if (m_OnActivate) m_OnActivate(row);
		m_LastClickedIndex = -1;
		return true;
	}

	const int prev = m_SelectedIndex;
	m_SelectedIndex = row;
	scroll_to_selection();
	if (m_SelectedIndex != prev && m_OnSelect)
		m_OnSelect(m_SelectedIndex);
	m_LastClickedIndex = row;
	return true;
}

// ---------------- Dialog ----------------

Dialog::Dialog(const Rect& rect, const xstring& title)
	: m_Rect(rect)
	, m_Title(title)
{}

void Dialog::add_widget(WidgetPtr w)
{
	m_Widgets.push_back(std::move(w));
	if (m_FocusIndex < 0) focus_first();
}

void Dialog::focus_first()
{
	for (size_t i = 0; i < m_Widgets.size(); ++i)
	{
		if (m_Widgets[i]->is_focusable())
		{
			m_FocusIndex = int(i);
			return;
		}
	}
	m_FocusIndex = -1;
}

void Dialog::focus_step(int delta)
{
	if (m_Widgets.empty()) return;
	const int n = int(m_Widgets.size());
	int idx = (m_FocusIndex < 0) ? 0 : m_FocusIndex;
	for (int step = 0; step < n; ++step)
	{
		idx = ((idx + delta) % n + n) % n;
		if (m_Widgets[size_t(idx)]->is_focusable())
		{
			m_FocusIndex = idx;
			return;
		}
	}
}

int Dialog::find_widget_by_hotkey(char letter) const
{
	letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
	for (size_t i = 0; i < m_Widgets.size(); ++i)
	{
		char hk = m_Widgets[i]->get_hotkey();
		if (hk == 0) continue;
		if (std::toupper(static_cast<unsigned char>(hk)) == letter)
			return int(i);
	}
	return -1;
}

void Dialog::draw(ScreenBuffer& buf) const
{
	if (m_Rect.w <= 0 || m_Rect.h <= 0) return;

	// Drop shadow: 1 col strip on the right and 1 row strip on the bottom,
	// both offset inward by 1 from the dialog's top-left so the shadow
	// "tucks under" the dialog rather than wrapping its top-left corner.
	const int shadow_right = m_Rect.x + m_Rect.w;
	for (int row = m_Rect.y + 1; row <= m_Rect.y + m_Rect.h; ++row)
	{
		if (row < 0 || shadow_right < 0) continue;
		if (size_t(shadow_right) >= buf.width() || size_t(row) >= buf.height()) continue;
		buf.set_text(size_t(row), size_t(shadow_right), std::string(" "), PAIR_SHADOW);
	}
	const int shadow_bottom = m_Rect.y + m_Rect.h;
	if (shadow_bottom >= 0 && size_t(shadow_bottom) < buf.height())
	{
		int sx = std::max(0, m_Rect.x + 1);
		int sw = std::min(int(buf.width()) - sx, m_Rect.w);
		if (sw > 0)
			buf.set_text(size_t(shadow_bottom), size_t(sx), std::string(size_t(sw), ' '), PAIR_SHADOW);
	}

	// Body fill.
	std::string blank(size_t(m_Rect.w), ' ');
	for (int row = 0; row < m_Rect.h; ++row)
	{
		if (m_Rect.y + row < 0) continue;
		buf.set_text(size_t(m_Rect.y + row), size_t(m_Rect.x), blank, PAIR_DIALOG);
	}

	// Double-line border.
	buf.draw_rect(m_Rect, PAIR_DIALOG, 1);

	// Decorative close-box glyph in the top-left corner of the title bar.
	if (m_Rect.w >= 6 && m_Rect.y >= 0)
	{
		buf.set_text(size_t(m_Rect.y), size_t(m_Rect.x + 1),
			std::wstring(L"[\u25A0]"), PAIR_DIALOG);
	}

	// Centered title in the top border. Pad with one space on each side so
	// the title visually breaks the top border like a TC dialog.
	if (!m_Title.empty() && m_Rect.w >= int(m_Title.length()) + 4 && m_Rect.y >= 0)
	{
		std::string padded = " " + std::string(m_Title) + " ";
		int tx = m_Rect.x + (m_Rect.w - int(padded.size())) / 2;
		buf.set_text(size_t(m_Rect.y), size_t(tx), padded, PAIR_DIALOG);
	}

	// Widgets.
	for (size_t i = 0; i < m_Widgets.size(); ++i)
	{
		const bool focused = (int(i) == m_FocusIndex);
		m_Widgets[i]->draw(buf, focused);
	}
}

void Dialog::handle_key(int key)
{
	static const Key TAB_K       = Key(9, "^I");
	static const Key SHIFT_TAB_K = get_key("KEY_BTAB");
	static const Key UP_K        = get_key("KEY_UP");
	static const Key DOWN_K      = get_key("KEY_DOWN");
	static const Key LEFT_K      = get_key("KEY_LEFT");
	static const Key RIGHT_K     = get_key("KEY_RIGHT");
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;
	constexpr int ESC      = 27;

	if (key == ESC)
	{
		close(RESULT_CANCEL);
		return;
	}

	// Alt+letter or Alt+letter+...: 161..186 from Screen::get_key().
	if (key >= 161 && key <= 186)
	{
		char letter = static_cast<char>('A' + (key - 161));
		int idx = find_widget_by_hotkey(letter);
		if (idx >= 0)
		{
			m_FocusIndex = idx;
			m_Widgets[size_t(idx)]->activate();
			return;
		}
		return;
	}

	// Forward to the focused widget first; if it handles the key, we're done.
	if (m_FocusIndex >= 0 && m_FocusIndex < int(m_Widgets.size()))
	{
		if (m_Widgets[size_t(m_FocusIndex)]->handle_key(key))
			return;
	}

	if (key == TAB_K.value() || key == RIGHT_K.value() || key == DOWN_K.value())
	{
		focus_step(+1);
		return;
	}
	if (key == SHIFT_TAB_K.value() || key == LEFT_K.value() || key == UP_K.value())
	{
		focus_step(-1);
		return;
	}
	if (key == ENTER_LF || key == ENTER_CR)
	{
		// Enter prefers the default button if one is set (e.g. "OK" on a
		// dialog with a focused input field), otherwise activates the
		// currently focused widget.
		int target = (m_DefaultIndex >= 0 && m_DefaultIndex < int(m_Widgets.size()))
			? m_DefaultIndex : m_FocusIndex;
		if (target >= 0 && target < int(m_Widgets.size()))
			m_Widgets[size_t(target)]->activate();
		return;
	}
	if (key == ' ')
	{
		if (m_FocusIndex >= 0 && m_FocusIndex < int(m_Widgets.size()))
			m_Widgets[size_t(m_FocusIndex)]->activate();
		return;
	}
}

void Dialog::place_cursor() const
{
	if (m_FocusIndex < 0 || m_FocusIndex >= int(m_Widgets.size())) return;
	auto* input = dynamic_cast<InputField*>(m_Widgets[size_t(m_FocusIndex)].get());
	if (!input) return;
	Point p = input->cursor_screen_pos();
	Screen::goto_xy(p.x, p.y);
}

bool Dialog::wants_cursor() const
{
	if (m_FocusIndex < 0 || m_FocusIndex >= int(m_Widgets.size())) return false;
	return dynamic_cast<InputField*>(m_Widgets[size_t(m_FocusIndex)].get()) != nullptr;
}

bool Dialog::handle_mouse(const MouseEvent& e)
{
	// Outside the dialog: swallow but don't act — dialogs are modal.
	const bool inside = (e.x >= m_Rect.x && e.x < m_Rect.x + m_Rect.w
		&& e.y >= m_Rect.y && e.y < m_Rect.y + m_Rect.h);
	if (!inside)
	{
		if (e.type == MouseEvent::PRESS) return true; // eat clicks outside
		return false;
	}

	// Close-box hit test on the title row. The glyph "[\u25A0]" occupies
	// columns x+1 .. x+3.
	if (e.type == MouseEvent::PRESS && e.button == 1
		&& e.y == m_Rect.y
		&& e.x >= m_Rect.x + 1 && e.x <= m_Rect.x + 3)
	{
		close(RESULT_CANCEL);
		return true;
	}

	// Dispatch to the widget whose rect contains the click.
	for (size_t i = 0; i < m_Widgets.size(); ++i)
	{
		const auto& w = m_Widgets[i];
		const Rect& wr = w->get_rect();
		if (e.x < wr.x || e.x >= wr.x + wr.w
			|| e.y < wr.y || e.y >= wr.y + wr.h)
			continue;
		if (e.type == MouseEvent::PRESS && w->is_focusable())
			m_FocusIndex = int(i);
		w->handle_mouse(e);
		return true;
	}
	return true; // click inside the dialog body but on no widget
}
