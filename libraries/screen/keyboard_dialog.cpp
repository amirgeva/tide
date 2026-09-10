#include "keyboard_dialog.h"

#include <algorithm>

#include "screen.h"
#include "shortcut.h"

namespace
{
	Rect centered_rect(int w, int h)
	{
		Size screen = Screen::get_size();
		int x = std::max(0, (screen.w - w) / 2);
		int y = std::max(0, (screen.h - h) / 2);
		return Rect{x, y, w, h};
	}

	constexpr int SHORTCUT_COL_W = 12;
	constexpr int MAX_LIST_ROWS  = 12;
	constexpr int MIN_LIST_ROWS  = 3;
	constexpr int BTN_W   = 10;
	constexpr int BTN_GAP = 2;
	constexpr int BTN_COUNT = 5;
	constexpr int ESC = 27;

	const xstring IDLE_STATUS = "Enter: assign a key  (Ctrl/Alt+letter or F1-F12)";
}

KeyboardDialog::KeyboardDialog(std::vector<ShortcutCommand> commands)
	: Dialog(Rect{0,0,0,0}, "Keyboard Shortcuts")
	, m_Commands(std::move(commands))
{
	for (const auto& c : m_Commands)
		m_LabelWidth = std::max(m_LabelWidth, int(c.label.size()));
	m_LabelWidth = std::max(m_LabelWidth, int(xstring("Command").size()));

	const int list_w    = m_LabelWidth + 2 + SHORTCUT_COL_W;
	const int buttons_w = BTN_COUNT * BTN_W + (BTN_COUNT - 1) * BTN_GAP;
	const int status_w  = int(IDLE_STATUS.size());
	const int title_w   = int(m_Title.size()) + 4;
	const int inner_w   = std::max({list_w, buttons_w, status_w, title_w});

	int list_h = std::clamp(int(m_Commands.size()), MIN_LIST_ROWS, MAX_LIST_ROWS);
	// 0 top border, 1 header, 2.. list, blank, status, blank, buttons, bottom border
	const int dlg_h = list_h + 7;
	const int dlg_w = inner_w + 4;
	m_Rect = centered_rect(dlg_w, dlg_h);

	const int inner_x = m_Rect.x + 2;
	int y = m_Rect.y + 1;

	xstring header = xstring_utils::pad(xstring("Command"), unsigned(m_LabelWidth), ' ', false)
		+ "  Shortcut";
	make_widget<Label>(Rect{inner_x, y, inner_w, 1}, header);
	++y;

	m_List = make_widget<ListBox>(Rect{inner_x, y, inner_w, list_h});
	m_List->set_on_activate([this](int) { begin_capture(); });
	y += list_h + 1;

	m_Status = make_widget<Label>(Rect{inner_x, y, inner_w, 1}, IDLE_STATUS);

	const int btn_y = m_Rect.y + m_Rect.h - 2;
	int bx = m_Rect.x + (m_Rect.w - buttons_w) / 2;
	auto add_button = [&](const xstring& text, std::function<void()> fn) {
		make_widget<Button>(Rect{bx, btn_y, BTN_W, 1}, text, std::move(fn));
		bx += BTN_W + BTN_GAP;
	};
	add_button("&Assign", [this]() { begin_capture(); });
	add_button("C&lear",  [this]() { clear_current(); });
	add_button("&Reset",  [this]() { reset_current(); });
	add_button("&OK",     [this]() { close(RESULT_OK); });
	add_button("&Cancel", [this]() { close(RESULT_CANCEL); });

	refresh_list();
	m_FocusIndex = 1; // 0 = header label, 1 = list
}

int KeyboardDialog::current_index() const
{
	if (!m_List) return -1;
	int idx = m_List->selected_index();
	return (idx >= 0 && idx < int(m_Commands.size())) ? idx : -1;
}

void KeyboardDialog::refresh_list()
{
	std::vector<xstring> rows;
	rows.reserve(m_Commands.size());
	for (const auto& c : m_Commands)
		rows.push_back(xstring_utils::pad(c.label, unsigned(m_LabelWidth), ' ', false)
			+ "  " + c.shortcut);
	m_List->set_items(std::move(rows));
}

void KeyboardDialog::set_status(const xstring& text)
{
	if (m_Status) m_Status->set_text(text);
}

void KeyboardDialog::begin_capture()
{
	const int idx = current_index();
	if (idx < 0) return;
	m_Capturing = true;
	m_FocusIndex = 1;
	set_status("Press new shortcut for " + m_Commands[size_t(idx)].label + "  (Esc cancels)");
}

void KeyboardDialog::assign_key(int key)
{
	const int idx = current_index();
	if (idx < 0) return;
	const xstring display = shortcut_display_from_key(key);
	xstring note;
	for (size_t i = 0; i < m_Commands.size(); ++i)
	{
		if (int(i) == idx || m_Commands[i].shortcut != display) continue;
		m_Commands[i].shortcut.clear();
		note = "  (removed from " + m_Commands[i].label + ")";
	}
	m_Commands[size_t(idx)].shortcut = display;
	refresh_list();
	set_status("Assigned " + display + " to " + m_Commands[size_t(idx)].label + note);
}

void KeyboardDialog::clear_current()
{
	const int idx = current_index();
	if (idx < 0) return;
	m_FocusIndex = 1; // keep the list as the primary widget after a button press
	m_Commands[size_t(idx)].shortcut.clear();
	refresh_list();
	set_status("Cleared shortcut for " + m_Commands[size_t(idx)].label);
}

void KeyboardDialog::reset_current()
{
	const int idx = current_index();
	if (idx < 0) return;
	m_FocusIndex = 1;
	auto& cmd = m_Commands[size_t(idx)];
	// Restoring a default may collide with a binding the user moved elsewhere;
	// apply the same steal rule as an explicit assignment.
	if (!cmd.default_shortcut.empty())
		for (size_t i = 0; i < m_Commands.size(); ++i)
			if (int(i) != idx && m_Commands[i].shortcut == cmd.default_shortcut)
				m_Commands[i].shortcut.clear();
	cmd.shortcut = cmd.default_shortcut;
	refresh_list();
	set_status("Reset " + cmd.label + " to "
		+ (cmd.shortcut.empty() ? xstring("no shortcut") : cmd.shortcut));
}

void KeyboardDialog::handle_key(int key)
{
	if (m_Capturing)
	{
		m_Capturing = false;
		if (key == ESC)
			set_status(IDLE_STATUS);
		else if (is_bindable_shortcut_key(key))
			assign_key(key);
		else
		{
			m_Capturing = true;
			set_status("Not bindable - use Ctrl+letter, Alt+letter or F1-F12  (Esc cancels)");
		}
		return;
	}
	Dialog::handle_key(key);
}

bool KeyboardDialog::handle_mouse(const MouseEvent& e)
{
	// A click while waiting for a key would be ambiguous; swallow it.
	if (m_Capturing) return true;
	return Dialog::handle_mouse(e);
}
