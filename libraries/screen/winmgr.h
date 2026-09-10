#pragma once

#include "window.h"
#include "serialization.h"
#include "config.h"
#include "menu.h"
#include "screen_buffer.h"
#include <memory>

class WindowManager
{
	enum Layout
	{
		NONE,
		VERTICAL,
		HORIZONTAL
	};

	static xstring layout_to_string(Layout l);
	static Layout string_to_layout(const xstring& s);
public:
	struct HierarchyNode
	{
		typedef std::shared_ptr<HierarchyNode> HierarchyNodePtr;
		int percentage = 100;
		Layout layout = NONE;
		WindowPtr window;
		std::vector<HierarchyNodePtr> children;

		SERIALIZE_THIS
		{
			SERIALIZE(percentage);
			xstring layout_str = layout_to_string(layout);
			SERIALIZE(layout_str);
			layout = string_to_layout(layout_str);
			SERIALIZE(window);
			SERIALIZE(children);
		}
	};
	typedef std::shared_ptr<HierarchyNode> HierarchyNodePtr;
private:
	HierarchyNodePtr	m_Root;
	WindowPtr			m_ActiveWindow;
	MenuPtr				m_MenuBar;
	std::vector<DrawablePtr> m_Modals;
	std::unique_ptr<DoubleBuffer> m_Buffer;
	Size				m_ScreenSize{0, 0};

	WindowPtr find_window(HierarchyNodePtr node, const xstring& name) const;
	WindowPtr window_at(HierarchyNodePtr node, const Point& p) const;
	void collect_windows(HierarchyNodePtr node, std::vector<WindowPtr>& out) const;
	void draw_node(HierarchyNodePtr node, ScreenBuffer& buf) const;
	void settle_modals();
	void handle_mouse_event(MouseEvent e);

	bool m_LeftMouseDown{false};
public:
	WindowManager();

	WindowPtr find_window(const xstring& name) const;

	// Wrap the current root in a horizontal split with `pane` on the left
	// taking `percentage` of the width. The existing layout becomes the right
	// child (remainder width). No-op if `pane` is null.
	void add_left_pane(const WindowPtr& pane, int percentage);

	void set_active_window(const WindowPtr& window) { m_ActiveWindow = window; }
	void set_active_window(const xstring& name)
	{
		m_ActiveWindow = find_window(name);
	}
	WindowPtr get_active_window() const { return m_ActiveWindow; }

	// Move focus to the next (delta > 0) or previous (delta < 0) pane in
	// layout order (left-to-right, top-to-bottom), wrapping around. Returns
	// the newly active window, or null if the layout has no windows.
	WindowPtr activate_next_window(int delta = 1);

	// Modal stack: top is the currently-interactive modal. Lower entries
	// remain visible (drawn under the top) but don't receive input.
	void push_modal(const DrawablePtr& d) { if (d) m_Modals.push_back(d); }
	void pop_modal();
	DrawablePtr top_modal() const { return m_Modals.empty() ? nullptr : m_Modals.back(); }

	// Compatibility / convenience: clear the stack and push d. Used by menu
	// callbacks that open a single dialog.
	void set_modal_drawable(const DrawablePtr& d);
	DrawablePtr get_modal_drawable() const { return top_modal(); }

	void set_menubar(const MenuPtr& menubar) { m_MenuBar = menubar; }
	MenuPtr get_menubar() const { return m_MenuBar; }

	bool handle_keyboard();

	void draw() const;
	void screen_size_changed(const Size& new_size);

	void calculate_window_sizes(HierarchyNodePtr node, const Rect& area);

	SERIALIZE_THIS
	{
		SERIALIZE(m_Root);
	}
};
