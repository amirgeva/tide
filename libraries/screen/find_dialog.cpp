#include "find_dialog.h"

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

FindDialog::FindDialog(const xstring& initial_term, const FindOptions& initial_opts)
	: Dialog(Rect{0,0,0,0}, "Find")
{
	const int input_w = 40;
	const int btn_w   = 10;
	const int btn_gap = 2;
	const int buttons_w = 2 * btn_w + btn_gap;

	const int title_w = int(xstring("Find").size()) + 4;
	int inner_w = std::max({input_w, buttons_w, title_w, 24});
	int dlg_w = inner_w + 4;
	// 0 top border, 1 prompt, 2 input, 3 blank, 4 case cb, 5 word cb,
	// 6 regex cb, 7 blank, 8 buttons, 9 bottom border
	int dlg_h = 10;

	m_Rect = centered_rect(dlg_w, dlg_h);
	const int inner_x = m_Rect.x + 2;

	make_widget<Label>(Rect{inner_x, m_Rect.y + 1, 11, 1}, "Search for:");
	m_Input = make_widget<InputField>(
		Rect{inner_x, m_Rect.y + 2, inner_w, 1}, initial_term);

	m_CbCase = make_widget<Checkbox>(
		Rect{inner_x, m_Rect.y + 4, inner_w, 1},
		// Hotkey on 's': 'C' is taken by the Cancel button.
		"Case &sensitive", initial_opts.case_sensitive);
	m_CbWord = make_widget<Checkbox>(
		Rect{inner_x, m_Rect.y + 5, inner_w, 1},
		"&Whole word", initial_opts.whole_word);
	m_CbRegex = make_widget<Checkbox>(
		Rect{inner_x, m_Rect.y + 6, inner_w, 1},
		"&Regex", initial_opts.regex);

	int btn_y = m_Rect.y + m_Rect.h - 2;
	int btn_x_start = m_Rect.x + (m_Rect.w - buttons_w) / 2;
	auto ok_btn = make_widget<Button>(
		Rect{btn_x_start, btn_y, btn_w, 1}, "&OK",
		[this]() { close(RESULT_OK); });
	(void)ok_btn;
	make_widget<Button>(
		Rect{btn_x_start + btn_w + btn_gap, btn_y, btn_w, 1}, "&Cancel",
		[this]() { close(RESULT_CANCEL); });

	// Focus the input first; pre-select existing text so typing replaces it.
	m_FocusIndex = 1;
	if (m_Input) m_Input->select_all();

	// Index of the OK button (label, input, 3 cbs, ok, cancel) → 5.
	m_DefaultIndex = 5;
}

FindOptions FindDialog::options() const
{
	FindOptions o;
	o.case_sensitive = m_CbCase  && m_CbCase->checked();
	o.whole_word     = m_CbWord  && m_CbWord->checked();
	o.regex          = m_CbRegex && m_CbRegex->checked();
	return o;
}
