#include "select_dialog.h"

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

SelectDialog::SelectDialog(const xstring& title, const xstring& prompt,
	std::vector<xstring> items, int initial_index)
	: Dialog(Rect{0,0,0,0}, title)
	, m_Items(std::move(items))
{
	int item_w = int(prompt.size());
	for (const auto& s : m_Items)
		item_w = std::max(item_w, int(s.size()));
	const int btn_w = 10;
	const int btn_gap = 2;
	const int buttons_w = 2 * btn_w + btn_gap;
	int title_w = int(title.size()) + 4;
	int inner_w = std::max({item_w, buttons_w, title_w, 30});

	int list_h = std::min(int(m_Items.size()), 10);
	if (list_h < 3) list_h = 3;
	int dlg_h = list_h + 6; // border + prompt + list + blank + buttons + bottom border
	int dlg_w = inner_w + 4;
	m_Rect = centered_rect(dlg_w, dlg_h);

	const int inner_x = m_Rect.x + 2;
	make_widget<Label>(Rect{inner_x, m_Rect.y + 1, int(prompt.size()) + 1, 1}, prompt);
	m_List = make_widget<ListBox>(Rect{inner_x, m_Rect.y + 2, inner_w, list_h});
	m_List->set_items(std::vector<xstring>(m_Items.begin(), m_Items.end()));
	if (initial_index >= 0 && initial_index < int(m_Items.size()))
	{
		// ListBox doesn't expose a setter for the initial selection; rely on
		// arrow keys / the first activate to pick. The default index is 0.
		(void)initial_index;
	}
	auto commit = [this](int idx) {
		if (idx < 0 || idx >= int(m_Items.size())) return;
		m_PickedIndex = idx;
		m_PickedText  = m_Items[size_t(idx)];
		close(RESULT_OK);
	};
	m_List->set_on_activate(commit);

	int btn_y = m_Rect.y + m_Rect.h - 2;
	int btn_x_start = m_Rect.x + (m_Rect.w - buttons_w) / 2;
	auto ok_btn = make_widget<Button>(
		Rect{btn_x_start, btn_y, btn_w, 1}, "&OK",
		[this, commit]() { commit(m_List ? m_List->selected_index() : -1); });
	(void)ok_btn;
	make_widget<Button>(
		Rect{btn_x_start + btn_w + btn_gap, btn_y, btn_w, 1}, "&Cancel",
		[this]() { close(RESULT_CANCEL); });

	// Focus the list; Enter on the list activates the selection.
	m_FocusIndex = 1; // 0 = label, 1 = list
}
