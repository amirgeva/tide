#include "output_view.h"

#include <algorithm>

#include "config.h"
#include "keys.h"

namespace
{
	std::vector<xstring> split_lines(const xstring& text)
	{
		std::vector<xstring> out;
		size_t pos = 0;
		while (pos <= text.size())
		{
			size_t nl = text.find('\n', pos);
			xstring line = (nl == std::string::npos)
				? text.substr(pos)
				: text.substr(pos, nl - pos);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			out.push_back(std::move(line));
			if (nl == std::string::npos) break;
			pos = nl + 1;
		}
		return out;
	}
}

OutputView::OutputView(const WindowPtr& window, const xstring& title)
	: m_Window(window)
	, m_Title(title)
{}

void OutputView::clear()
{
	m_Lines.clear();
	m_ScrollOffset = 0;
}

void OutputView::set_lines(std::vector<xstring> lines)
{
	m_Lines = std::move(lines);
	scroll_to_end();
}

void OutputView::append_line(const xstring& line)
{
	m_Lines.push_back(line);
	scroll_to_end();
}

void OutputView::set_text(const xstring& text)
{
	m_Lines = split_lines(text);
	scroll_to_end();
}

void OutputView::append_text(const xstring& text)
{
	auto incoming = split_lines(text);
	m_Lines.insert(m_Lines.end(), incoming.begin(), incoming.end());
	scroll_to_end();
}

void OutputView::scroll_to_end()
{
	if (!m_Window) return;
	Rect area = m_Window->get_client_rect();
	if (area.h <= 0) return;
	int last_visible = std::max(0, int(m_Lines.size()) - area.h);
	m_ScrollOffset = last_visible;
}

void OutputView::draw(ScreenBuffer& buf) const
{
	if (!m_Window) return;
	Rect area = m_Window->get_client_rect();
	if (area.w <= 0 || area.h <= 0) return;

	std::string blank(size_t(area.w), ' ');
	for (int row = 0; row < area.h; ++row)
	{
		int idx = m_ScrollOffset + row;
		buf.set_text(size_t(area.y + row), size_t(area.x), blank, PAIR_TEXT);
		if (idx < 0 || idx >= int(m_Lines.size())) continue;
		const xstring& line = m_Lines[size_t(idx)];
		size_t n = std::min(line.size(), size_t(area.w));
		buf.set_text(size_t(area.y + row), size_t(area.x),
			std::string(line.substr(0, n)), PAIR_TEXT);
	}
}

void OutputView::handle_key(int key)
{
	static const Key UP_K   = get_key("KEY_UP");
	static const Key DOWN_K = get_key("KEY_DOWN");
	static const Key PG_UP  = get_key("KEY_PPAGE");
	static const Key PG_DN  = get_key("KEY_NPAGE");
	static const Key HOME_K = get_key("KEY_HOME");
	static const Key END_K  = get_key("KEY_END");

	if (!m_Window) return;
	Rect area = m_Window->get_client_rect();
	int max_scroll = std::max(0, int(m_Lines.size()) - area.h);

	if      (key == UP_K.value()  ) { if (m_ScrollOffset > 0) --m_ScrollOffset; }
	else if (key == DOWN_K.value()) { if (m_ScrollOffset < max_scroll) ++m_ScrollOffset; }
	else if (key == PG_UP.value() ) { m_ScrollOffset = std::max(0, m_ScrollOffset - std::max(1, area.h - 1)); }
	else if (key == PG_DN.value() ) { m_ScrollOffset = std::min(max_scroll, m_ScrollOffset + std::max(1, area.h - 1)); }
	else if (key == HOME_K.value()) { m_ScrollOffset = 0; }
	else if (key == END_K.value() ) { m_ScrollOffset = max_scroll; }
}

bool OutputView::handle_mouse(const MouseEvent& e)
{
	if (!m_Window) return false;
	Rect area = m_Window->get_client_rect();
	int max_scroll = std::max(0, int(m_Lines.size()) - area.h);
	if (e.type == MouseEvent::WHEEL_UP)
	{
		if (m_ScrollOffset > 0) --m_ScrollOffset;
		return true;
	}
	if (e.type == MouseEvent::WHEEL_DOWN)
	{
		if (m_ScrollOffset < max_scroll) ++m_ScrollOffset;
		return true;
	}
	return false;
}
