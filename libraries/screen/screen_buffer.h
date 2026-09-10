#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include "types.h"

typedef uint16_t Color; // Color pair index

// Sentinel "no-such-pair" colour used to mark uninitialised buffer cells.
// No real draw ever produces this value, so the diff in DoubleBuffer
// guarantees the very first frame writes every cell to the screen.
constexpr Color INVALID_COLOR = static_cast<Color>(0xFFFF);

// Lenient UTF-8 -> wide-string decoder for display purposes. Every invalid,
// truncated, overlong or out-of-range sequence collapses to a single U+FFFD,
// so the decoded length never exceeds the byte length and column arithmetic
// done on the narrow string remains a safe upper bound.
std::wstring utf8_to_wstring(const std::string& s);

class ScreenBuffer
{
	friend class DoubleBuffer;

	struct ColorText
	{
		Color color;
		std::wstring text;

		bool operator==(const ColorText& o) const { return color == o.color && text == o.text; }
		bool operator!=(const ColorText& o) const { return !(*this == o); }
	};
	typedef std::vector<ColorText> ColorRow;
	typedef std::vector<ColorRow> Buffer;

	size_t m_Width;
	size_t m_Height;
	Buffer m_Buffer;
public:
	ScreenBuffer(size_t width, size_t height);
	void clear(Color color);
	void set_text(size_t row, size_t col, const std::wstring& text, Color color);
	// Convenience overload for narrow strings; the text is decoded as UTF-8.
	void set_text(size_t row, size_t col, const std::string& text, Color color);

	// Ncurses-style box drawing. line_set_index: 0 single-line (┌─┐), 1 double-line (╔═╗).
	void draw_rect(const Rect& r, Color color, int line_set_index = 0);
	void draw_hline(const Rect& enclosing_rect, int y, Color color, int line_set_index = 0);

	size_t width() const { return m_Width; }
	size_t height() const { return m_Height; }
	wchar_t char_at(size_t row, size_t col) const;
	Color color_at(size_t row, size_t col) const;
};

// Abstract sink for draw_and_swap output. The default implementation forwards
// to Screen::* / ncurses; tests can inject a recording mock to verify the diff algorithm.
class IRenderer
{
public:
	virtual ~IRenderer() = default;
	virtual void set_color_pair(Color color) = 0;
	virtual void goto_xy(int x, int y) = 0;
	virtual void print(const wchar_t* text) = 0;
	virtual void refresh() = 0;
};

class DoubleBuffer
{
	std::vector<ScreenBuffer> m_Buffers;
	ScreenBuffer* m_Background;
	IRenderer* m_Renderer;
public:
	DoubleBuffer(size_t width, size_t height, IRenderer* renderer = nullptr);
	ScreenBuffer& get();
	void draw_and_swap();
};
