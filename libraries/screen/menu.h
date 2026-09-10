#pragma once

#include <vector>
#include <memory>
#include <functional>
#include <optional>
#include "xstring.h"
#include "types.h"
#include "screen_buffer.h"

using CallbackFunction = std::function<void()>;
using MenuPtr = std::shared_ptr<class Menu>;

class MenuItem
{
	xstring				m_Prefix,m_Postfix;
	char				m_Hotkey{0};
	CallbackFunction	m_Callback;
	MenuPtr				m_Submenu;
	xstring				m_ActionId;
	xstring				m_ShortcutName;
	int					m_ShortcutKey{0};

	void parse_text(const xstring& text);
public:
	MenuItem(const xstring& text, const CallbackFunction& callback);
	MenuItem(const xstring& text, const MenuPtr& submenu);

	MenuPtr get_submenu() const { return m_Submenu; }
	xstring get_text() const;
	char get_hotkey() const;
	void trigger() const;
	Size get_size() const;
	void draw(ScreenBuffer& buf, const Rect& rect, bool vertical,
		bool draw_submenus = true, bool highlighted = false) const;

	// Stable identifier ("file.open") used to look the item up for shortcut
	// configuration. Empty for items that aren't rebindable.
	void set_action_id(const xstring& id) { m_ActionId = id; }
	const xstring& action_id() const { return m_ActionId; }

	// Attach a global shortcut to this item. `display` is shown right-aligned
	// in vertical menus (e.g. "Ctrl+O"); the same string is parsed to derive
	// the ncurses key code that triggers it. Empty string clears.
	void set_shortcut(const xstring& display);
	bool has_shortcut() const { return m_ShortcutKey != 0; }
	int  shortcut_key() const { return m_ShortcutKey; }
	const xstring& shortcut_name() const { return m_ShortcutName; }
};

class Menu : public Drawable
{
	xstring							m_Title;
	std::vector<MenuItem>			m_Items;
	mutable std::optional<Rect>		m_BoundingRect;
	bool							m_Visible{false};
	bool							m_IsSubmenu{true};
	bool							m_ActionTriggered{false};
	int								m_ActiveIndex{0};

	void draw_horizontal(ScreenBuffer& buf) const;
	void draw_vertical(ScreenBuffer& buf) const;

	int visible_submenu_index() const;
	Menu* deepest_visible_submenu();
	void move_active(int delta);
	void activate_current();
	void navigate_menubar_step(int delta);
	void clear_action_triggered_recursive();
public:
	Menu(bool is_submenu = true) : m_IsSubmenu(is_submenu) {}
	void add_item(const xstring& text, const CallbackFunction& callback);
	void add_item(const MenuItem& item);
	const xstring& get_title() const { return m_Title; }
	void set_title(const xstring& title) { m_Title = title; }
	const std::vector<MenuItem>& get_items() const { return m_Items; }
	virtual void draw(ScreenBuffer& buf) const override;
	virtual void handle_key(int key) override;
	virtual bool handle_mouse(const MouseEvent& e) override;
	bool is_visible() const { return m_Visible; }
	bool any_submenu_visible() const;
	void set_visible(bool v);
	void reset_visibility();

	void calculate_rect(const Point& position);

	void activate_menu_by_hotkey(char hotkey);

	// Recursively walk every menu item and trigger the first one whose
	// configured shortcut matches `key`. Returns true on a match.
	bool dispatch_shortcut(int key);

	// Re-bind the item with the given action id (searching submenus) to
	// `display` (empty clears). Returns false if no such item exists. The
	// owner must call calculate_rect() afterwards since item widths change.
	bool set_shortcut(const xstring& action_id, const xstring& display);
	const MenuItem* find_action(const xstring& action_id) const;

	// True after handle_key dispatched a key that triggered an item's callback.
	// The owner (e.g. WindowManager) should observe this to close the modal.
	bool action_triggered() const { return m_ActionTriggered; }
	void clear_action_triggered() { m_ActionTriggered = false; }
};

typedef std::shared_ptr<Menu> MenuPtr;



