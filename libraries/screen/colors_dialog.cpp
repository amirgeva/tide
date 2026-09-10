#include "colors_dialog.h"

#include <algorithm>

#include "keys.h"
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

	constexpr int COLOR_COL_W  = int(PALETTE_NAME_MAX) + 1;
	constexpr int MAX_LIST_ROWS = 14;
	constexpr int MIN_LIST_ROWS = 3;
	constexpr int BTN_W   = 10;
	constexpr int BTN_GAP = 2;
	constexpr int BTN_COUNT = 5;

	const xstring HELP = "Left/Right: foreground   Shift+Left/Right: background";

	xstring row_text(const Config& cfg, const ColorEntry& e, const ColorPair& cp, int desc_w)
	{
		return xstring_utils::pad(xstring(e.description), unsigned(desc_w), ' ', false)
			+ "  " + xstring_utils::pad(xstring(slot_name(cfg, cp.fg)), COLOR_COL_W, ' ', false)
			+ " on " + slot_name(cfg, cp.bg);
	}
}

// Non-focusable preview cell drawn in the selected pair's actual colours.
class ColorsDialog::Swatch : public Widget
{
	Color m_Pair{PAIR_TEXT};
public:
	explicit Swatch(const Rect& r) : Widget(r) {}
	bool is_focusable() const override { return false; }
	void set_pair(Color p) { m_Pair = p; }
	void draw(ScreenBuffer& buf, bool) const override
	{
		if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0) return;
		std::string text = " Sample text 0123 ";
		text.resize(size_t(m_Rect.w), ' ');
		buf.set_text(size_t(m_Rect.y), size_t(m_Rect.x), text, m_Pair);
	}
};

ColorsDialog::ColorsDialog(const Config& initial)
	: Dialog(Rect{0,0,0,0}, "Colors")
	, m_Config(initial)
{
	const auto& entries = color_entries();
	for (const auto& e : entries)
		m_DescWidth = std::max(m_DescWidth, int(xstring(e.description).size()));

	const int list_w    = m_DescWidth + 2 + COLOR_COL_W + 4 + COLOR_COL_W;
	const int buttons_w = BTN_COUNT * BTN_W + (BTN_COUNT - 1) * BTN_GAP;
	const int inner_w   = std::max({list_w, buttons_w, int(HELP.size()), int(m_Title.size()) + 4});

	const int list_h = std::clamp(int(entries.size()), MIN_LIST_ROWS, MAX_LIST_ROWS);
	// 0 border, 1 header, 2.. list, blank, swatch, help, blank, buttons, border
	const int dlg_h = list_h + 8;
	m_Rect = centered_rect(inner_w + 4, dlg_h);

	const int inner_x = m_Rect.x + 2;
	int y = m_Rect.y + 1;
	make_widget<Label>(Rect{inner_x, y, inner_w, 1},
		xstring_utils::pad(xstring("Element"), unsigned(m_DescWidth), ' ', false) + "  Foreground  Background");
	++y;
	m_List = make_widget<ListBox>(Rect{inner_x, y, inner_w, list_h});
	m_List->set_on_select([this](int) { changed(); });
	y += list_h + 1;
	m_Swatch = make_widget<Swatch>(Rect{inner_x, y, inner_w, 1});
	++y;
	m_Status = make_widget<Label>(Rect{inner_x, y, inner_w, 1}, HELP);

	const int btn_y = m_Rect.y + m_Rect.h - 2;
	int bx = m_Rect.x + (m_Rect.w - buttons_w) / 2;
	auto add_button = [&](const xstring& text, std::function<void()> fn) {
		make_widget<Button>(Rect{bx, btn_y, BTN_W, 1}, text, std::move(fn));
		bx += BTN_W + BTN_GAP;
	};
	add_button("&Fg",     [this]() { m_FocusIndex = 1; cycle_fg(+1); });
	add_button("&Bg",     [this]() { m_FocusIndex = 1; cycle_bg(+1); });
	add_button("&Reset",  [this]() { m_FocusIndex = 1; reset_current(); });
	add_button("&OK",     [this]() { close(RESULT_OK); });
	add_button("&Cancel", [this]() { close(RESULT_CANCEL); });

	refresh_list();
	changed();
	m_FocusIndex = 1; // 0 = header label, 1 = list
}

int ColorsDialog::current_index() const
{
	if (!m_List) return -1;
	int idx = m_List->selected_index();
	return (idx >= 0 && idx < int(color_entries().size())) ? idx : -1;
}

ColorPair* ColorsDialog::current_pair()
{
	const int idx = current_index();
	if (idx < 0) return nullptr;
	return &(m_Config.*(color_entries()[size_t(idx)].member));
}

void ColorsDialog::refresh_list()
{
	const auto& entries = color_entries();
	std::vector<xstring> rows;
	rows.reserve(entries.size());
	for (const auto& e : entries)
		rows.push_back(row_text(m_Config, e, m_Config.*(e.member), m_DescWidth));
	m_List->set_items(std::move(rows));
}

// Selection or value changed: point the swatch at the selected pair and push
// the whole palette to the terminal so the preview is visible everywhere.
void ColorsDialog::changed()
{
	const int idx = current_index();
	if (idx >= 0 && m_Swatch)
		m_Swatch->set_pair(Color(color_entries()[size_t(idx)].pair));
	Screen::apply_colors(m_Config);
}

void ColorsDialog::cycle_fg(int delta)
{
	ColorPair* cp = current_pair();
	if (!cp) return;
	const int n = PALETTE_SIZE;
	cp->fg = short(((cp->fg + delta) % n + n) % n);
	refresh_list();
	changed();
}

void ColorsDialog::cycle_bg(int delta)
{
	ColorPair* cp = current_pair();
	if (!cp) return;
	const int n = PALETTE_SIZE;
	cp->bg = short(((cp->bg + delta) % n + n) % n);
	refresh_list();
	changed();
}

void ColorsDialog::reset_current()
{
	const int idx = current_index();
	if (idx < 0) return;
	const auto& e = color_entries()[size_t(idx)];
	m_Config.*(e.member) = default_config().*(e.member);
	refresh_list();
	changed();
}

void ColorsDialog::handle_key(int key)
{
	static const Key LEFT   = get_key("KEY_LEFT");
	static const Key RIGHT  = get_key("KEY_RIGHT");
	static const Key SLEFT  = get_key("KEY_SLEFT");
	static const Key SRIGHT = get_key("KEY_SRIGHT");

	// With the list focused, horizontal arrows edit the selected pair instead
	// of moving focus between widgets (Tab still does that).
	if (m_FocusIndex == 1)
	{
		if (key == LEFT.value())   { cycle_fg(-1); return; }
		if (key == RIGHT.value())  { cycle_fg(+1); return; }
		if (key == SLEFT.value())  { cycle_bg(-1); return; }
		if (key == SRIGHT.value()) { cycle_bg(+1); return; }
	}
	Dialog::handle_key(key);
}
