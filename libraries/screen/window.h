#pragma once


#include "types.h"
#include "screen.h"
#include "screen_buffer.h"


class Window : public Drawable
{
	xstring							m_Name;
	std::vector<NamedObjectPtr>		m_Tabs;
	size_t							m_ActiveTabIndex{0};
	Rect							m_BorderRect;
	Rect							m_ClientRect;
	bool							m_IsActive{false};

	void draw_tabs(ScreenBuffer& buf, const std::vector<xstring>& tabs, size_t active_tab) const;
	void draw_tabs(ScreenBuffer& buf) const;
	void draw_empty_contents(ScreenBuffer& buf) const;
public:
	Window(const xstring& name="", const Rect& border_rect=Rect(0,0,0,0));

	virtual void draw(ScreenBuffer& buf) const override;
	virtual void place_cursor() const override;

	const xstring& get_name() const;
	const Rect& get_border_rect() const;
	const Rect& get_client_rect() const;
	void set_border_rect(const Rect& r);
	void add_tab(const NamedObjectPtr& tab);
	NamedObjectPtr active_tab() const
	{
		if (m_ActiveTabIndex < m_Tabs.size())
			return m_Tabs[m_ActiveTabIndex];
		return nullptr;
	}
	size_t tab_count() const { return m_Tabs.size(); }
	size_t active_tab_index() const { return m_ActiveTabIndex; }
	NamedObjectPtr tab_at(size_t i) const
	{
		return i < m_Tabs.size() ? m_Tabs[i] : nullptr;
	}
	void close_active_tab();
	void set_active(bool v) { m_IsActive = v; }
	void handle_key(int key);
	bool handle_mouse(const MouseEvent& e) override;

	SERIALIZE_THIS
	{
		SERIALIZE(m_Name);
		SERIALIZE(m_BorderRect);
		m_ClientRect = m_BorderRect.shrinked(Size{1,1});
	}
};

typedef std::shared_ptr<Window> WindowPtr;
