#include "palette_dialog.h"

#include <algorithm>
#include <cctype>

#include "input_dialog.h"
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

	constexpr int NAME_COL_W  = int(PALETTE_NAME_MAX);
	constexpr int INDEX_COL_W = 5;
	constexpr int SWATCH_W    = 12;
	constexpr int BTN_W   = 10;
	constexpr int BTN_GAP = 2;
	constexpr int BTN_COUNT = 5;
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;

	const xstring HELP = "Left/Right: index +-1   Shift+Left/Right: +-16   Enter: type index";
}

// A 16-row list where every row paints its own swatch in the slot colour.
class PaletteDialog::SlotList : public Widget
{
	const Config&         m_Cfg;
	int                   m_Selected{0};
	std::function<void()> m_OnActivate;
public:
	SlotList(const Rect& r, const Config& cfg) : Widget(r), m_Cfg(cfg) {}

	int  selected() const { return m_Selected; }
	void set_on_activate(std::function<void()> fn) { m_OnActivate = std::move(fn); }

	void draw(ScreenBuffer& buf, bool focused) const override
	{
		if (m_Rect.y < 0 || m_Rect.x < 0 || m_Rect.w <= 0) return;
		for (int row = 0; row < m_Rect.h && row < PALETTE_SIZE; ++row)
		{
			const auto& slot = m_Cfg.palette[size_t(row)];
			const bool sel = (row == m_Selected);
			const Color text_color = sel ? (focused ? PAIR_BUTTON_FOCUSED : PAIR_SELECTION) : PAIR_DIALOG_INPUT;
			xstring line = xstring_utils::pad(xstring(slot.name), unsigned(NAME_COL_W), ' ', false)
				+ xstring_utils::pad(xstring(int(slot.index)), unsigned(INDEX_COL_W), ' ', true) + "  ";
			const int text_w = std::max(0, m_Rect.w - SWATCH_W);
			std::string cells(size_t(text_w), ' ');
			for (size_t i = 0; i < line.size() && int(i) < text_w; ++i) cells[i] = line[i];
			const size_t y = size_t(m_Rect.y + row);
			buf.set_text(y, size_t(m_Rect.x), cells, text_color);
			// The swatch: slot colour as background. Mark the selected row
			// with brackets so it stays identifiable even when the colour is
			// close to the highlight.
			std::string swatch(size_t(SWATCH_W), ' ');
			if (sel) { swatch.front() = '['; swatch.back() = ']'; }
			buf.set_text(y, size_t(m_Rect.x + text_w), swatch, Color(PAIR_PALETTE_SWATCH_BASE + row));
		}
	}

	bool handle_key(int key) override
	{
		static const Key UP   = get_key("KEY_UP");
		static const Key DOWN = get_key("KEY_DOWN");
		static const Key HOME = get_key("KEY_HOME");
		static const Key END  = get_key("KEY_END");
		if (key == UP.value())        { m_Selected = std::max(0, m_Selected - 1); return true; }
		if (key == DOWN.value())      { m_Selected = std::min(PALETTE_SIZE - 1, m_Selected + 1); return true; }
		if (key == HOME.value())      { m_Selected = 0; return true; }
		if (key == END.value())       { m_Selected = PALETTE_SIZE - 1; return true; }
		if (key == ENTER_LF || key == ENTER_CR) { if (m_OnActivate) m_OnActivate(); return true; }
		return false;
	}

	bool handle_mouse(const MouseEvent& e) override
	{
		if (e.type != MouseEvent::PRESS || e.button != 1) return false;
		const int row = e.y - m_Rect.y;
		if (row < 0 || row >= PALETTE_SIZE) return false;
		if (row == m_Selected) { if (m_OnActivate) m_OnActivate(); }
		else m_Selected = row;
		return true;
	}
};

PaletteDialog::PaletteDialog(const Config& initial)
	: Dialog(Rect{0,0,0,0}, "Palette")
	, m_Config(initial)
{
	if (m_Config.palette.size() != size_t(PALETTE_SIZE))
		m_Config.palette = default_palette();

	const int list_w    = NAME_COL_W + INDEX_COL_W + 2 + SWATCH_W;
	const int buttons_w = BTN_COUNT * BTN_W + (BTN_COUNT - 1) * BTN_GAP;
	const int inner_w   = std::max({list_w, buttons_w, int(HELP.size()), int(m_Title.size()) + 4});
	// 0 border, 1 header, 2.. 16 rows, blank, status, blank, buttons, border
	const int dlg_h = PALETTE_SIZE + 7;
	m_Rect = centered_rect(inner_w + 4, dlg_h);

	const int inner_x = m_Rect.x + 2;
	int y = m_Rect.y + 1;
	make_widget<Label>(Rect{inner_x, y, inner_w, 1},
		xstring_utils::pad(xstring("Name"), unsigned(NAME_COL_W), ' ', false)
		+ xstring_utils::pad(xstring("Index"), unsigned(INDEX_COL_W), ' ', true) + "  Swatch");
	++y;
	m_List = make_widget<SlotList>(Rect{inner_x, y, inner_w, PALETTE_SIZE}, m_Config);
	m_List->set_on_activate([this]() { prompt_index(); });
	y += PALETTE_SIZE + 1;
	m_Status = make_widget<Label>(Rect{inner_x, y, inner_w, 1}, HELP);

	const int btn_y = m_Rect.y + m_Rect.h - 2;
	int bx = m_Rect.x + (m_Rect.w - buttons_w) / 2;
	auto add_button = [&](const xstring& text, std::function<void()> fn) {
		make_widget<Button>(Rect{bx, btn_y, BTN_W, 1}, text, std::move(fn));
		bx += BTN_W + BTN_GAP;
	};
	add_button("&Index",  [this]() { m_FocusIndex = 1; prompt_index(); });
	add_button("Re&name", [this]() { m_FocusIndex = 1; prompt_rename(); });
	add_button("&Reset",  [this]() { m_FocusIndex = 1; reset_current(); });
	add_button("&OK",     [this]() { close(RESULT_OK); });
	add_button("&Cancel", [this]() { close(RESULT_CANCEL); });

	refresh();
	m_FocusIndex = 1; // 0 = header label, 1 = list
}

int PaletteDialog::current() const
{
	return m_List ? m_List->selected() : -1;
}

void PaletteDialog::refresh()
{
	Screen::apply_colors(m_Config);
}

void PaletteDialog::set_status(const xstring& text)
{
	if (m_Status) m_Status->set_text(text);
}

void PaletteDialog::step_index(int delta)
{
	const int idx = current();
	if (idx < 0) return;
	set_index(m_Config.palette[size_t(idx)].index + delta);
}

void PaletteDialog::set_index(int index)
{
	const int idx = current();
	if (idx < 0) return;
	// Wrap so repeated presses cycle through the whole chart.
	const int n = PALETTE_MAX_INDEX + 1;
	auto& slot = m_Config.palette[size_t(idx)];
	slot.index = short(((index % n) + n) % n);
	refresh();
	set_status(slot.name + " = " + xstring(int(slot.index)));
}

bool PaletteDialog::apply_index_text(const xstring& text)
{
	xstring t = text;
	t.trim();
	if (t.empty() || !std::all_of(t.begin(), t.end(), [](unsigned char c) { return std::isdigit(c); }))
	{
		set_status("Enter a number between 0 and " + xstring(PALETTE_MAX_INDEX));
		return false;
	}
	const int v = t.as_int();
	if (v < 0 || v > PALETTE_MAX_INDEX)
	{
		set_status("Enter a number between 0 and " + xstring(PALETTE_MAX_INDEX));
		return false;
	}
	set_index(v);
	return true;
}

bool PaletteDialog::apply_rename_text(const xstring& text)
{
	const int idx = current();
	if (idx < 0) return false;
	xstring t = text;
	t.trim();
	if (!valid_slot_name(m_Config, short(idx), std::string(t)))
	{
		set_status("Name must be 1-" + xstring(int(PALETTE_NAME_MAX))
			+ " letters/digits/_/- and unique");
		return false;
	}
	const xstring old = m_Config.palette[size_t(idx)].name;
	m_Config.palette[size_t(idx)].name = std::string(t);
	set_status("Renamed " + old + " to " + t);
	return true;
}

void PaletteDialog::prompt_index()
{
	const int idx = current();
	if (idx < 0) return;
	if (!m_RequestModal)
	{
		set_status("Use Left/Right to change the index");
		return;
	}
	const auto& slot = m_Config.palette[size_t(idx)];
	auto dlg = std::make_shared<InputDialog>("Color index",
		"xterm-256 index (0-" + xstring(PALETTE_MAX_INDEX) + ") for " + slot.name + ":",
		xstring(int(slot.index)));
	dlg->set_on_done([this, dlg](int r) {
		if (r == InputDialog::RESULT_OK) apply_index_text(dlg->text());
	});
	m_RequestModal(dlg);
}

void PaletteDialog::prompt_rename()
{
	const int idx = current();
	if (idx < 0) return;
	if (!m_RequestModal)
	{
		set_status("Renaming is not available here");
		return;
	}
	const auto& slot = m_Config.palette[size_t(idx)];
	auto dlg = std::make_shared<InputDialog>("Rename color",
		"New name for " + slot.name + ":", slot.name);
	dlg->set_on_done([this, dlg](int r) {
		if (r == InputDialog::RESULT_OK) apply_rename_text(dlg->text());
	});
	m_RequestModal(dlg);
}

void PaletteDialog::reset_current()
{
	const int idx = current();
	if (idx < 0) return;
	const PaletteSlot& def = default_palette()[size_t(idx)];
	auto& slot = m_Config.palette[size_t(idx)];
	slot.index = def.index;
	// Only take the default name back if it doesn't clash with a slot the
	// user has since given that name.
	if (valid_slot_name(m_Config, short(idx), def.name)) slot.name = def.name;
	refresh();
	set_status("Reset to " + slot.name + " = " + xstring(int(slot.index)));
}

void PaletteDialog::handle_key(int key)
{
	static const Key LEFT   = get_key("KEY_LEFT");
	static const Key RIGHT  = get_key("KEY_RIGHT");
	static const Key SLEFT  = get_key("KEY_SLEFT");
	static const Key SRIGHT = get_key("KEY_SRIGHT");

	if (m_FocusIndex == 1)
	{
		if (key == LEFT.value())   { step_index(-1);  return; }
		if (key == RIGHT.value())  { step_index(+1);  return; }
		if (key == SLEFT.value())  { step_index(-16); return; }
		if (key == SRIGHT.value()) { step_index(+16); return; }
	}
	Dialog::handle_key(key);
}
