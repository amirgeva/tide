#pragma once

#include <vector>

#include "screen_buffer.h"
#include "types.h"
#include "window.h"
#include "xstring.h"

// Read-only line-buffer view used by the Output window. Intended for build
// output, run output, and similar transient text.
class OutputView : public Drawable, public NamedObject
{
	WindowPtr            m_Window;
	xstring              m_Title;
	std::vector<xstring> m_Lines;
	int                  m_ScrollOffset{0};
public:
	OutputView(const WindowPtr& window, const xstring& title);

	xstring get_name() const override { return m_Title; }
	void    draw(ScreenBuffer& buf) const override;
	void    handle_key(int key) override;
	bool    handle_mouse(const MouseEvent& e) override;

	void clear();
	void set_lines(std::vector<xstring> lines);
	void append_line(const xstring& line);
	// Convenience: split a single string on '\n' (and strips trailing '\r').
	void set_text(const xstring& text);
	void append_text(const xstring& text);

	// Force the bottom of the buffer into view.
	void scroll_to_end();
};
