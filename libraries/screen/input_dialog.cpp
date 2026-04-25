#include "input_dialog.h"

#include <algorithm>

#include "screen.h"

namespace
{
	Rect centered_rect(int w, int h)
	{
		Size screen = Screen::get_size();
		int x = std::max(0, (screen.w - w) / 2);
		int y = std::max(0, (screen.h - h) / 2);
		return Rect{x, y, w, h};
	}
}

InputDialog::InputDialog(const xstring& title, const xstring& prompt,
	const xstring& initial)
	: Dialog(Rect{0,0,0,0}, title)
{
	const int input_w   = 40;
	const int btn_w     = 10;
	const int btn_gap   = 2;
	const int buttons_w = 2 * btn_w + btn_gap;

	const int title_w = int(title.size()) + 4;
	const int prompt_w = int(prompt.size());

	int inner_w = std::max({input_w, buttons_w, title_w, prompt_w});
	int dlg_w = inner_w + 4; // 2 cols padding on each side
	// Layout: top border, prompt row, input row, blank, button row, bottom border
	int dlg_h = 6;

	m_Rect = centered_rect(dlg_w, dlg_h);

	// Prompt label.
	make_widget<Label>(Rect{m_Rect.x + 2, m_Rect.y + 1, prompt_w + 1, 1}, prompt);

	// Input field.
	m_Input = make_widget<InputField>(
		Rect{m_Rect.x + 2, m_Rect.y + 2, inner_w, 1}, initial);

	// OK / Cancel buttons centered above the bottom border.
	int btn_y = m_Rect.y + m_Rect.h - 2;
	int btn_x_start = m_Rect.x + (m_Rect.w - buttons_w) / 2;

	auto ok_btn = make_widget<Button>(
		Rect{btn_x_start, btn_y, btn_w, 1}, "&OK",
		[this]() { close(RESULT_OK); });
	(void)ok_btn;
	make_widget<Button>(
		Rect{btn_x_start + btn_w + btn_gap, btn_y, btn_w, 1}, "&Cancel",
		[this]() { close(RESULT_CANCEL); });

	// Focus starts on the input field.
	m_FocusIndex = 1; // 0 = label (not focusable), 1 = input
	// Enter on the input field activates the OK button.
	m_DefaultIndex = 2; // OK button (label, input, ok, cancel)
}
