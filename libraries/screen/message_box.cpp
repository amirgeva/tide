#include "message_box.h"

#include <algorithm>
#include <vector>

#include "screen.h"

namespace
{
	std::vector<xstring> wrap_message(const xstring& msg, int max_width)
	{
		std::vector<xstring> lines;
		size_t pos = 0;
		while (pos < msg.size())
		{
			size_t nl = msg.find('\n', pos);
			xstring line = (nl == std::string::npos)
				? msg.substr(pos)
				: msg.substr(pos, nl - pos);
			if (int(line.size()) > max_width)
			{
				// Hard wrap; word-break is overkill for a message box.
				while (int(line.size()) > max_width)
				{
					lines.push_back(line.substr(0, size_t(max_width)));
					line = line.substr(size_t(max_width));
				}
			}
			lines.push_back(line);
			if (nl == std::string::npos) break;
			pos = nl + 1;
		}
		if (lines.empty()) lines.push_back("");
		return lines;
	}

	Rect centered_rect(int w, int h)
	{
		Size screen = Screen::get_size();
		int x = std::max(0, (screen.w - w) / 2);
		int y = std::max(0, (screen.h - h) / 2);
		return Rect{x, y, w, h};
	}
}

MessageBox::MessageBox(const xstring& title, const xstring& message, Type type)
	: Dialog(Rect{0, 0, 0, 0}, title)
{
	// Layout: 2 cols of inner padding on each side; 1 row top/bottom for the
	// border; message lines; 1 blank row; button row; 1 blank row.
	const int max_text_width = 60;
	auto lines = wrap_message(message, max_text_width);

	int text_w = 0;
	for (const auto& l : lines)
		text_w = std::max(text_w, int(l.size()));

	struct ButtonSpec { xstring text; int result; };
	std::vector<ButtonSpec> buttons;
	switch (type)
	{
		case OK:
			buttons.push_back({"&OK", RESULT_OK});
			break;
		case YES_NO:
			buttons.push_back({"&Yes", RESULT_YES});
			buttons.push_back({"&No",  RESULT_NO});
			break;
		case YES_NO_CANCEL:
			buttons.push_back({"&Yes",    RESULT_YES});
			buttons.push_back({"&No",     RESULT_NO});
			buttons.push_back({"&Cancel", RESULT_CANCEL});
			break;
	}

	const int btn_w  = 10;
	const int btn_gap = 2;
	const int buttons_w = int(buttons.size()) * btn_w + int(buttons.size() - 1) * btn_gap;

	// Reserve enough room for title in the top border too.
	const int title_w = int(title.size()) + 4;

	int inner_w = std::max({text_w, buttons_w, title_w});
	int dlg_w   = inner_w + 4; // 2 cols padding on each side
	int dlg_h   = int(lines.size()) + 5; // top border + lines + blank + button row + bottom border

	m_Rect = centered_rect(dlg_w, dlg_h);

	// Message lines.
	for (size_t i = 0; i < lines.size(); ++i)
	{
		Rect r{m_Rect.x + 2, m_Rect.y + 1 + int(i), inner_w, 1};
		make_widget<Label>(r, lines[i]);
	}

	// Buttons centered on the row just above the bottom border.
	int btn_y = m_Rect.y + m_Rect.h - 2;
	int btn_x_start = m_Rect.x + (m_Rect.w - buttons_w) / 2;
	for (size_t i = 0; i < buttons.size(); ++i)
	{
		Rect r{btn_x_start + int(i) * (btn_w + btn_gap), btn_y, btn_w, 1};
		const int result = buttons[i].result;
		make_widget<Button>(r, buttons[i].text, [this, result]() {
			close(result);
		});
	}
}
