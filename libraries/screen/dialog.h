#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "screen_buffer.h"
#include "types.h"
#include "xstring.h"

class Widget
{
protected:
	Rect m_Rect;
public:
	explicit Widget(const Rect& r) : m_Rect(r) {}
	virtual ~Widget() = default;

	const Rect& get_rect() const { return m_Rect; }

	// Most widgets are focusable; static widgets like Label override to false.
	virtual bool is_focusable() const { return true; }

	// Hotkey letter ('&X' style); 0 means none. Used for Alt+letter activation.
	virtual char get_hotkey() const { return 0; }

	virtual void draw(ScreenBuffer& buf, bool focused) const = 0;

	// Returns true if the key was consumed by the widget.
	virtual bool handle_key(int key) { (void)key; return false; }

	// Returns true if the mouse event was consumed by the widget.
	virtual bool handle_mouse(const MouseEvent& e) { (void)e; return false; }

	// Default activation (Enter / Space / hotkey). Override for buttons.
	virtual void activate() {}
};

using WidgetPtr = std::shared_ptr<Widget>;

class Label : public Widget
{
	xstring m_Text;
public:
	Label(const Rect& r, const xstring& text) : Widget(r), m_Text(text) {}
	bool is_focusable() const override { return false; }
	const xstring& text() const { return m_Text; }
	void set_text(const xstring& t) { m_Text = t; }
	void draw(ScreenBuffer& buf, bool focused) const override;
};

class Button : public Widget
{
	xstring                  m_Prefix;
	xstring                  m_Postfix;
	char                     m_Hotkey{0};
	std::function<void()>    m_OnClick;
public:
	Button(const Rect& r, const xstring& text, std::function<void()> on_click);
	char get_hotkey() const override { return m_Hotkey; }
	void draw(ScreenBuffer& buf, bool focused) const override;
	bool handle_key(int key) override;
	bool handle_mouse(const MouseEvent& e) override;
	void activate() override { if (m_OnClick) m_OnClick(); }
};

class InputField : public Widget
{
	xstring                                m_Text;
	int                                    m_Cursor{0};
	int                                    m_ScrollOffset{0};
	int                                    m_MaxLength{4096};
	int                                    m_SelAnchor{-1}; // -1 = no selection
	std::function<void(const xstring&)>    m_OnChanged;

	void scroll_to_cursor();
	bool has_selection() const { return m_SelAnchor >= 0 && m_SelAnchor != m_Cursor; }
	int sel_min() const { return std::min(m_SelAnchor, m_Cursor); }
	int sel_max() const { return std::max(m_SelAnchor, m_Cursor); }
	void delete_selection();
public:
	InputField(const Rect& r, const xstring& initial = xstring());

	const xstring& text() const { return m_Text; }
	void set_text(const xstring& t);
	void set_on_changed(std::function<void(const xstring&)> cb) { m_OnChanged = std::move(cb); }

	// Selects the whole text and parks the cursor at the end. The next
	// printable key the field receives will replace the selection.
	void select_all();
	void clear_selection() { m_SelAnchor = -1; }

	// Screen position where the cursor should be placed.
	Point cursor_screen_pos() const;

	void draw(ScreenBuffer& buf, bool focused) const override;
	bool handle_key(int key) override;
	bool handle_mouse(const MouseEvent& e) override;
};

class Checkbox : public Widget
{
	xstring m_Prefix;
	xstring m_Postfix;
	char    m_Hotkey{0};
	bool    m_Checked{false};
public:
	Checkbox(const Rect& r, const xstring& label_with_hotkey, bool initial = false);
	bool checked() const { return m_Checked; }
	void set_checked(bool v) { m_Checked = v; }
	void toggle() { m_Checked = !m_Checked; }
	char get_hotkey() const override { return m_Hotkey; }
	void draw(ScreenBuffer& buf, bool focused) const override;
	bool handle_key(int key) override;
	bool handle_mouse(const MouseEvent& e) override;
	void activate() override { toggle(); }
};

class ListBox : public Widget
{
	std::vector<xstring>            m_Items;
	int                             m_SelectedIndex{0};
	int                             m_ScrollOffset{0};
	int                             m_LastClickedIndex{-1};
	std::function<void(int)>        m_OnActivate;  // Enter on item
	std::function<void(int)>        m_OnSelect;    // selection moved

	void scroll_to_selection();
public:
	explicit ListBox(const Rect& r) : Widget(r) {}

	void set_items(std::vector<xstring> items);
	const std::vector<xstring>& items() const { return m_Items; }

	int selected_index() const { return m_SelectedIndex; }
	xstring selected_item() const;

	void set_on_activate(std::function<void(int)> cb) { m_OnActivate = std::move(cb); }
	void set_on_select(std::function<void(int)> cb) { m_OnSelect = std::move(cb); }

	void draw(ScreenBuffer& buf, bool focused) const override;
	bool handle_key(int key) override;
	bool handle_mouse(const MouseEvent& e) override;
};

using DialogCallback = std::function<void(int)>;

class Dialog : public Drawable
{
protected:
	Rect                       m_Rect;
	xstring                    m_Title;
	std::vector<WidgetPtr>     m_Widgets;
	int                        m_FocusIndex{-1};
	int                        m_DefaultIndex{-1};
	int                        m_Result{0};
	bool                       m_Done{false};
	DialogCallback             m_OnDone;

	void focus_first();
	void focus_step(int delta);
	int  find_widget_by_hotkey(char letter) const;

public:
	// Result code conventions used by the framework.
	static constexpr int RESULT_CANCEL = 0;

	Dialog(const Rect& rect, const xstring& title);

	void add_widget(WidgetPtr w);
	template<typename W, typename... Args>
	std::shared_ptr<W> make_widget(Args&&... args)
	{
		auto w = std::make_shared<W>(std::forward<Args>(args)...);
		add_widget(w);
		return w;
	}

	// The "default" widget is activated when Enter is pressed and the focused
	// widget didn't consume the key (e.g. an input field). Pass -1 to disable.
	void set_default_widget(int idx) { m_DefaultIndex = idx; }

	void set_on_done(DialogCallback cb) { m_OnDone = std::move(cb); }
	DialogCallback take_on_done() { return std::move(m_OnDone); }

	bool is_done() const { return m_Done; }
	int  result() const { return m_Result; }
	void close(int result) { m_Result = result; m_Done = true; }

	void draw(ScreenBuffer& buf) const override;
	void place_cursor() const override;
	bool wants_cursor() const override;
	void handle_key(int key) override;
	bool handle_mouse(const MouseEvent& e) override;
};

using DialogPtr = std::shared_ptr<Dialog>;
