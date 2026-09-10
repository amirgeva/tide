#include "winmgr.h"
#include "dialog.h"

static const char* WINDOW_LAYOUT_CONFIG_FILE = "window_layout.xml";

xstring WindowManager::layout_to_string(Layout l)
{
	switch (l)
	{
	case VERTICAL: return "vertical";
	case HORIZONTAL: return "horizontal";
	default: return "none";
	}
}

WindowManager::Layout WindowManager::string_to_layout(const xstring& s)
{
	if (s == "vertical") return VERTICAL;
	if (s == "horizontal") return HORIZONTAL;
	return NONE;
}

WindowManager::WindowManager() : m_Root(nullptr)
{
	path cfg = get_config_directory() / WINDOW_LAYOUT_CONFIG_FILE;
	// NOTE: nothing currently writes this file; the branch exists so a
	// hand-placed or future-saved layout is honoured.
	if (std::filesystem::exists(cfg))
	{
		m_Root = deserialize_from_file<HierarchyNodePtr>(cfg.string());
	}
	else
	{
		m_Root = std::make_shared<HierarchyNode>();
		m_Root->layout = VERTICAL;
		m_Root->window = nullptr;
		auto editor = std::make_shared<HierarchyNode>();
		editor->window = std::make_shared<Window>("Editor", Rect{0,0,0,0});
		m_Root->children.push_back(editor);
		auto output = std::make_shared<HierarchyNode>();
		output->window = std::make_shared<Window>("Output", Rect{0,0,0,0});
		output->percentage = 30;
		m_Root->children.push_back(output);
	}
	m_ActiveWindow = find_window("Editor");
}

WindowPtr WindowManager::find_window(HierarchyNodePtr node, const xstring& name) const
{
	if (!node) return nullptr;
	if (node->window && node->window->get_name() == name)
		return node->window;
	for (auto& child : node->children)
	{
		WindowPtr res = find_window(child, name);
		if (res) return res;
	}
	return nullptr;
}

WindowPtr WindowManager::find_window(const xstring& name) const
{
	return find_window(m_Root, name);
}

void WindowManager::collect_windows(HierarchyNodePtr node, std::vector<WindowPtr>& out) const
{
	if (!node) return;
	if (node->window) out.push_back(node->window);
	for (auto& child : node->children)
		collect_windows(child, out);
}

WindowPtr WindowManager::activate_next_window(int delta)
{
	std::vector<WindowPtr> windows;
	collect_windows(m_Root, windows);
	if (windows.empty()) return nullptr;
	const int n = int(windows.size());
	int cur = -1;
	for (int i = 0; i < n; ++i)
		if (windows[size_t(i)] == m_ActiveWindow) { cur = i; break; }
	// No (or unknown) active window: treat "next" as the first pane.
	int next = cur < 0 ? (delta >= 0 ? 0 : n - 1) : ((cur + delta) % n + n) % n;
	m_ActiveWindow = windows[size_t(next)];
	return m_ActiveWindow;
}

void WindowManager::add_left_pane(const WindowPtr& pane, int percentage)
{
	if (!pane) return;
	auto left = std::make_shared<HierarchyNode>();
	left->window = pane;
	left->percentage = percentage;
	left->layout = NONE;

	auto right = m_Root;
	if (right) right->percentage = 100; // fill the remainder

	auto new_root = std::make_shared<HierarchyNode>();
	new_root->layout = HORIZONTAL;
	new_root->window = nullptr;
	new_root->children.push_back(left);
	if (right) new_root->children.push_back(right);
	m_Root = new_root;
}

void WindowManager::draw() const
{
	if (!m_Buffer) return;

	ScreenBuffer& buf = m_Buffer->get();
	buf.clear(1);

	draw_node(m_Root, buf);
	if (m_MenuBar)
		m_MenuBar->draw(buf);
	// Draw modals bottom-up so the top one paints over those below.
	for (const auto& m : m_Modals)
		if (m) m->draw(buf);

	m_Buffer->draw_and_swap();

	auto top = top_modal();
	if (top)
	{
		if (top->wants_cursor())
		{
			top->place_cursor();
			Screen::show_cursor(true);
		}
		else
		{
			Screen::show_cursor(false);
		}
	}
	else if (m_ActiveWindow)
	{
		m_ActiveWindow->place_cursor();
		Screen::show_cursor(true);
	}
	Screen::refresh();
}

void WindowManager::draw_node(HierarchyNodePtr node, ScreenBuffer& buf) const
{
	if (!node) return;

	if (node->window)
	{
		node->window->set_active(node->window == m_ActiveWindow);
		node->window->draw(buf);
	}

	for (auto& child : node->children)
		draw_node(child, buf);
}

void WindowManager::screen_size_changed(const Size& new_size)
{
	m_ScreenSize = new_size;
	m_Buffer = std::make_unique<DoubleBuffer>(size_t(new_size.w), size_t(new_size.h));
	// Calculate the size of all windows and assign them
	calculate_window_sizes(m_Root, Rect{0,1,new_size.w,new_size.h-2});
}

void WindowManager::calculate_window_sizes(HierarchyNodePtr node, const Rect& area)
{
	if (!node) return;

	// If this node represents an actual window, assign its rect.
	if (node->window)
		node->window->set_border_rect(area);

	if (node->children.empty())
		return;

	const bool is_vertical   = (node->layout == VERTICAL);
	const bool is_horizontal = (node->layout == HORIZONTAL);

	// If no layout is defined, just propagate the same area to children (fallback).
	if (!is_vertical && !is_horizontal)
	{
		for (auto& child : node->children)
			calculate_window_sizes(child, area);
		return;
	}

	const int axis_total = std::max(0, is_vertical ? area.h : area.w);

	// Helper: clamp percentage to [0,100]
	auto clamp_pct = [](int p) -> int {
		if (p < 0) return 0;
		if (p > 100) return 100;
		return p;
	};

	// "100%" is special: it means "take all remaining space" after non-100 children.
	int fixed_pct_sum = 0;
	int remainder_count = 0;
	for (const auto& child : node->children)
	{
		const int p = clamp_pct(child ? child->percentage : 0);
		if (p == 100) remainder_count++;
		else fixed_pct_sum += p;
	}

	std::vector<int> sizes(node->children.size(), 0);

	// If fixed percentages exceed 100, renormalize fixed children to fill the axis,
	// and give 0 to "remainder" children (since there is no remainder).
	if (fixed_pct_sum > 100)
	{
		int total_weight = fixed_pct_sum; // > 100
		int sum_sizes = 0;
		int last_fixed_idx = -1;

		for (size_t i = 0; i < node->children.size(); ++i)
		{
			const int p = clamp_pct(node->children[i] ? node->children[i]->percentage : 0);
			if (p == 100) { sizes[i] = 0; continue; }

			last_fixed_idx = static_cast<int>(i);
			const int s = (total_weight > 0) ? (axis_total * p) / total_weight : 0;
			sizes[i] = std::max(0, s);
			sum_sizes += sizes[i];
		}

		// Fix rounding so total matches axis_total.
		int diff = axis_total - sum_sizes;
		if (diff != 0 && last_fixed_idx >= 0)
			sizes[static_cast<size_t>(last_fixed_idx)] = std::max(0, sizes[static_cast<size_t>(last_fixed_idx)] + diff);
	}
	else
	{
		// Allocate fixed children by their percentage of the total axis.
		int sum_fixed_sizes = 0;
		for (size_t i = 0; i < node->children.size(); ++i)
		{
			const int p = clamp_pct(node->children[i] ? node->children[i]->percentage : 0);
			if (p == 100) continue;

			const int s = (axis_total * p) / 100;
			sizes[i] = std::max(0, s);
			sum_fixed_sizes += sizes[i];
		}

		int remaining = axis_total - sum_fixed_sizes;
		if (remaining < 0) remaining = 0;

		if (remainder_count > 0)
		{
			// Distribute all remaining pixels across "100%" children.
			const int base = remaining / remainder_count;
			int extra = remaining % remainder_count;

			for (size_t i = 0; i < node->children.size(); ++i)
			{
				const int p = clamp_pct(node->children[i] ? node->children[i]->percentage : 0);
				if (p != 100) continue;

				sizes[i] = base + (extra > 0 ? 1 : 0);
				if (extra > 0) --extra;
			}
		}
		else
		{
			// No "remainder" child: push leftover pixels (from integer rounding) into the last child.
			int sum_sizes = 0;
			for (int s : sizes) sum_sizes += s;

			const int diff = axis_total - sum_sizes;
			if (diff != 0 && !sizes.empty())
				sizes.back() = std::max(0, sizes.back() + diff);
		}
	}

	// Emit child rects in order and recurse.
	int offset = 0;
	for (size_t i = 0; i < node->children.size(); ++i)
	{
		const int s = std::max(0, sizes[i]);

		Rect child_area = area;
		if (is_vertical)
		{
			child_area.y = area.y + offset;
			child_area.h = s;
		}
		else // horizontal
		{
			child_area.x = area.x + offset;
			child_area.w = s;
		}

		offset += s;
		calculate_window_sizes(node->children[i], child_area);
	}
}

void WindowManager::pop_modal()
{
	if (m_Modals.empty()) return;
	if (auto dlg = std::dynamic_pointer_cast<Dialog>(m_Modals.back()))
		dlg->take_on_done();
	m_Modals.pop_back();
}

void WindowManager::set_modal_drawable(const DrawablePtr& d)
{
	while (!m_Modals.empty())
		pop_modal();
	push_modal(d);
}

// Drain any "done" state from the modal stack: if the menubar fired an
// action, drop it; if the topmost dialog has signalled completion, pop it
// and fire its callback. Re-runs after each transition so a dialog whose
// callback closes another underlying dialog also gets cleaned up.
void WindowManager::settle_modals()
{
	if (m_MenuBar && m_MenuBar->action_triggered())
	{
		m_MenuBar->reset_visibility();
		m_MenuBar->clear_action_triggered();
		// The menubar can only ever be at the top of the stack (it's never
		// a "lower" modal with something stacked over it), so popping the top
		// when it equals the menubar is safe.
		if (top_modal().get() == m_MenuBar.get())
			pop_modal();
	}

	while (true)
	{
		auto top = top_modal();
		auto dlg = std::dynamic_pointer_cast<Dialog>(top);
		if (!dlg || !dlg->is_done()) break;
		const int r = dlg->result();
		auto cb = dlg->take_on_done();
		pop_modal();
		if (cb) cb(r);
		// cb may have closed an underlying dialog or pushed a new one — loop
		// to handle the new top.
	}
}

WindowPtr WindowManager::window_at(HierarchyNodePtr node, const Point& p) const
{
	if (!node) return nullptr;
	// Recurse into children first so the topmost-rendered (later-drawn) window
	// wins ties; in practice the hierarchy is non-overlapping so order is
	// irrelevant, but this matches expectations for nested layouts.
	for (auto& child : node->children)
	{
		auto res = window_at(child, p);
		if (res) return res;
	}
	if (node->window)
	{
		Rect r = node->window->get_border_rect();
		if (p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h)
			return node->window;
	}
	return nullptr;
}

void WindowManager::handle_mouse_event(MouseEvent e)
{
	// Track the left-button state so MOVE events arriving with the button
	// held get reclassified as DRAG. Some terminals report MOVEs with no
	// button info; this keeps drag tracking working regardless.
	if (e.type == MouseEvent::PRESS && e.button == 1)
		m_LeftMouseDown = true;
	if (e.type == MouseEvent::RELEASE && e.button == 1)
		m_LeftMouseDown = false;
	if (e.type == MouseEvent::MOVE && m_LeftMouseDown)
	{
		e.type = MouseEvent::DRAG;
		e.button = 1;
	}

	auto top = top_modal();
	const bool dialog_modal = top && std::dynamic_pointer_cast<Dialog>(top);

	// Dialogs swallow all mouse input — the menubar/windows underneath stay
	// inert until the dialog stack drains.
	if (dialog_modal)
	{
		top->handle_mouse(e);
		settle_modals();
		return;
	}

	// The menubar gets first crack regardless of whether it's currently
	// modal; on a click that opens a menu we promote it to the modal stack.
	if (m_MenuBar)
	{
		const bool consumed = m_MenuBar->handle_mouse(e);
		if (m_MenuBar->any_submenu_visible() && top_modal().get() != m_MenuBar.get())
			push_modal(m_MenuBar);
		settle_modals();
		if (consumed) return;
	}

	auto win = window_at(m_Root, Point{e.x, e.y});
	if (!win) return;

	// Click anywhere inside a non-active window focuses it.
	if (e.type == MouseEvent::PRESS && win != m_ActiveWindow)
		m_ActiveWindow = win;

	win->handle_mouse(e);
}

bool WindowManager::handle_keyboard()
{
	int key = Screen::get_key();
	// A negative value here means the input timeout fired with no key — used
	// by the main loop to drive background polling. Treat as a no-op tick.
	if (key < 0) return true;
	if (Screen::is_resize_key(key))
	{
		screen_size_changed(Screen::get_size());
		return true;
	}
	if (Screen::is_mouse_key(key))
	{
		handle_mouse_event(Screen::get_mouse_event());
		return true;
	}

	// Global menu shortcuts (e.g. Ctrl+O for File→Open) fire regardless of
	// what's focused, so long as no dialog is up.
	auto cur_top = top_modal();
	const bool dialog_top = cur_top
		&& std::dynamic_pointer_cast<Dialog>(cur_top) != nullptr;
	if (!dialog_top && m_MenuBar && m_MenuBar->dispatch_shortcut(key))
	{
		settle_modals();
		return true;
	}

	auto top = top_modal();
	const bool dialog_modal =
		top && std::dynamic_pointer_cast<Dialog>(top) != nullptr;

	// Alt-A .. Alt-Z opens or switches menus — but a dialog gets first crack
	// at Alt+letter (for button hotkeys), so skip menu activation while one is up.
	if (!dialog_modal && key>=(160+1) && key<=(160+26))
	{
		char letter = static_cast<char>(key - 160 - 1 + 'A');
		if (m_MenuBar)
		{
			m_MenuBar->reset_visibility();
			m_MenuBar->clear_action_triggered();
			set_modal_drawable(m_MenuBar);
			m_MenuBar->activate_menu_by_hotkey(letter);
			settle_modals();
		}
		return true;
	}

	if (top)
	{
		if (!dialog_modal && key==27) // ESC on a menu modal closes it
		{
			if (m_MenuBar)
				m_MenuBar->reset_visibility();
			pop_modal();
			return true;
		}
		top->handle_key(key);
		settle_modals();
		return true;
	}

	if (key==17) // Ctrl+Q
		return false;
	if (m_ActiveWindow)
	{
		m_ActiveWindow->handle_key(key);
	}
	return true;
}