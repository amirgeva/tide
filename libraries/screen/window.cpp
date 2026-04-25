#include "window.h"

static void normalize_tab_name(xstring& name)
{
	auto p = name.find_last_of('/');
	if (p != std::string::npos)
		name = name.substr(p+1);
}

void Window::draw_tabs(ScreenBuffer& buf, const std::vector<xstring>& tabs, size_t active_tab) const
{
	if (tabs.empty()) return;

	int tab_x = m_BorderRect.x + 2;
	int tab_y = m_BorderRect.y;

	for (size_t i = 0; i < tabs.size(); ++i)
	{
		xstring tab_name = tabs[i];
		normalize_tab_name(tab_name);
		Color color = (i == active_tab) ? 3 : 1;
		std::string label = "[";
		label += std::string(tab_name);
		label += "]";
		buf.set_text(size_t(tab_y), size_t(tab_x), label, color);
		tab_x += int(tab_name.length()) + 2;
	}
}

void Window::draw_tabs(ScreenBuffer& buf) const
{
	if (m_Tabs.empty())
	{
		draw_tabs(buf, {m_Name}, 0);
		draw_empty_contents(buf);
	}
	else
	{
		std::vector<xstring> tab_names;
		for (const auto& tab : m_Tabs)
		{
			tab_names.push_back(tab->get_name());
		}
		draw_tabs(buf, tab_names, m_ActiveTabIndex);
		if (m_ActiveTabIndex < m_Tabs.size())
		{
			const auto& active_tab = m_Tabs[m_ActiveTabIndex];
			auto drawable_tab = std::dynamic_pointer_cast<Drawable>(active_tab);
			if (drawable_tab)
			{
				drawable_tab->draw(buf);
			}
			else
			{
				draw_empty_contents(buf);
			}
		}
		else
		{
			draw_empty_contents(buf);
		}
	}
}

void Window::draw_empty_contents(ScreenBuffer& buf) const
{
	if (m_ClientRect.w <= 0) return;
	std::string line(size_t(m_ClientRect.w), ' ');
	for(int y=m_ClientRect.y; y < m_ClientRect.y + m_ClientRect.h; ++y)
	{
		if (y < 0) continue;
		buf.set_text(size_t(y), size_t(m_ClientRect.x), line, 1);
	}
}

Window::Window(const xstring& name, const Rect& border_rect)
	: m_Name(name)
	, m_BorderRect(border_rect)
	, m_ClientRect(border_rect.shrinked(Size{1,1}))
{
}

const xstring& Window::get_name() const
{
	return m_Name;
}

const Rect& Window::get_border_rect() const
{
	return m_BorderRect;
}

const Rect& Window::get_client_rect() const
{
	return m_ClientRect;
}

void Window::set_border_rect(const Rect& r)
{
	m_BorderRect = r;
	m_ClientRect = r.shrinked(Size{1,1});
}

void Window::place_cursor() const
{
	if (m_ActiveTabIndex < m_Tabs.size())
	{
		const auto& active_tab = m_Tabs[m_ActiveTabIndex];
		auto drawable_tab = std::dynamic_pointer_cast<Drawable>(active_tab);
		if (drawable_tab)
		{
			drawable_tab->place_cursor();
		}
	}
}

void Window::draw(ScreenBuffer& buf) const
{
	buf.draw_rect(m_BorderRect, 1, m_IsActive ? 1 : 0);
	draw_tabs(buf);
}

void Window::add_tab(const NamedObjectPtr& tab)
{
	// If this exact tab is already present, just make it the active one.
	for (size_t i = 0; i < m_Tabs.size(); ++i)
	{
		if (m_Tabs[i] == tab)
		{
			m_ActiveTabIndex = i;
			return;
		}
	}
	m_Tabs.push_back(tab);
	m_ActiveTabIndex = m_Tabs.size() - 1;
}

void Window::close_active_tab()
{
	if (m_ActiveTabIndex < m_Tabs.size())
	{
		m_Tabs.erase(m_Tabs.begin() + m_ActiveTabIndex);
		if (m_ActiveTabIndex >= m_Tabs.size() && m_ActiveTabIndex > 0)
			--m_ActiveTabIndex;
	}
}

void Window::handle_key(int key)
{
	if (m_ActiveTabIndex < m_Tabs.size())
	{
		const auto& active_tab = m_Tabs[m_ActiveTabIndex];
		auto drawable_tab = std::dynamic_pointer_cast<Drawable>(active_tab);
		if (drawable_tab)
		{
			drawable_tab->handle_key(key);
		}
	}
}

bool Window::handle_mouse(const MouseEvent& e)
{
	// Press on the tab/title row: hit-test against tab labels.
	if (e.type == MouseEvent::PRESS && e.y == m_BorderRect.y)
	{
		int tab_x = m_BorderRect.x + 2;
		for (size_t i = 0; i < m_Tabs.size(); ++i)
		{
			xstring name = m_Tabs[i]->get_name();
			normalize_tab_name(name);
			int label_w = 2 + int(name.length()); // brackets included
			if (e.x >= tab_x && e.x < tab_x + label_w)
			{
				m_ActiveTabIndex = i;
				return true;
			}
			tab_x += label_w;
		}
		return true; // clicked on the title row but not on a tab
	}

	if (m_ActiveTabIndex < m_Tabs.size())
	{
		const auto& active_tab = m_Tabs[m_ActiveTabIndex];
		auto drawable_tab = std::dynamic_pointer_cast<Drawable>(active_tab);
		if (drawable_tab)
			return drawable_tab->handle_mouse(e);
	}
	return false;
}
