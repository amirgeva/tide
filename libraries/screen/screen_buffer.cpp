#include "screen_buffer.h"
#include "screen.h"
#include <algorithm>
#include <ncursesw/curses.h>

std::wstring utf8_to_wstring(const std::string& s)
{
    std::wstring out;
    out.reserve(s.size());
    const size_t n = s.size();
    size_t i = 0;
    while (i < n)
    {
        const unsigned char lead = static_cast<unsigned char>(s[i]);
        if (lead < 0x80) { out.push_back(static_cast<wchar_t>(lead)); ++i; continue; }

        // Determine expected sequence length and the payload bits of the lead byte.
        size_t len = 0;
        uint32_t cp = 0;
        if      ((lead & 0xE0) == 0xC0) { len = 2; cp = lead & 0x1F; }
        else if ((lead & 0xF0) == 0xE0) { len = 3; cp = lead & 0x0F; }
        else if ((lead & 0xF8) == 0xF0) { len = 4; cp = lead & 0x07; }
        else { out.push_back(L'\uFFFD'); ++i; continue; } // stray continuation or invalid lead

        // Consume continuation bytes; stop at the first byte that isn't one.
        size_t k = 1;
        for (; k < len && i + k < n; ++k)
        {
            const unsigned char c = static_cast<unsigned char>(s[i + k]);
            if ((c & 0xC0) != 0x80) break;
            cp = (cp << 6) | (c & 0x3F);
        }

        const bool complete = (k == len);
        const bool overlong = complete && ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000));
        const bool surrogate = complete && cp >= 0xD800 && cp <= 0xDFFF;
        const bool too_big = complete && cp > 0x10FFFF;

        if (complete && !overlong && !surrogate && !too_big)
            out.push_back(static_cast<wchar_t>(cp));
        else
            out.push_back(L'\uFFFD');
        i += k; // an invalid/truncated sequence becomes exactly one cell
    }
    return out;
}

// --- ScreenBuffer ---

ScreenBuffer::ScreenBuffer(size_t width, size_t height)
    : m_Width(width), m_Height(height)
{
    m_Buffer.resize(height);
    clear(INVALID_COLOR);
}

void ScreenBuffer::clear(Color color)
{
    for (auto& row : m_Buffer)
    {
        row.clear();
        row.push_back({color, std::wstring(m_Width, L' ')});
    }
}

void ScreenBuffer::set_text(size_t row, size_t col, const std::wstring& text, Color color)
{
    if (row >= m_Height || col >= m_Width || text.empty())
        return;

    size_t len = std::min(text.size(), m_Width - col);
    size_t end_col = col + len;

    ColorRow new_row;
    size_t pos = 0;
    bool inserted = false;

    for (const auto& seg : m_Buffer[row])
    {
        size_t seg_end = pos + seg.text.size();

        if (seg_end <= col)
        {
            new_row.push_back(seg);
        }
        else if (pos >= end_col)
        {
            if (!inserted)
            {
                new_row.push_back({color, text.substr(0, len)});
                inserted = true;
            }
            new_row.push_back(seg);
        }
        else
        {
            if (pos < col)
            {
                new_row.push_back({seg.color, seg.text.substr(0, col - pos)});
            }
            if (!inserted)
            {
                new_row.push_back({color, text.substr(0, len)});
                inserted = true;
            }
            if (seg_end > end_col)
            {
                new_row.push_back({seg.color, seg.text.substr(end_col - pos)});
            }
        }

        pos = seg_end;
    }

    if (!inserted)
    {
        new_row.push_back({color, text.substr(0, len)});
    }

    m_Buffer[row] = std::move(new_row);
}

void ScreenBuffer::set_text(size_t row, size_t col, const std::string& text, Color color)
{
    set_text(row, col, utf8_to_wstring(text), color);
}

wchar_t ScreenBuffer::char_at(size_t row, size_t col) const
{
    if (row >= m_Height || col >= m_Width) return L'\0';
    size_t pos = 0;
    for (const auto& seg : m_Buffer[row])
    {
        if (col < pos + seg.text.size())
            return seg.text[col - pos];
        pos += seg.text.size();
    }
    return L'\0';
}

Color ScreenBuffer::color_at(size_t row, size_t col) const
{
    if (row >= m_Height || col >= m_Width) return 0;
    size_t pos = 0;
    for (const auto& seg : m_Buffer[row])
    {
        if (col < pos + seg.text.size())
            return seg.color;
        pos += seg.text.size();
    }
    return 0;
}

// Box-drawing glyphs. Indices:
// 0 tl, 1 tr, 2 bl, 3 br, 4 h, 5 v, 6 top_t, 7 bottom_t, 8 left_t, 9 right_t, 10 cross
static const wchar_t* line_set(int index)
{
    static const wchar_t single[] = L"\u250C\u2510\u2514\u2518\u2500\u2502\u252C\u2534\u251C\u2524\u253C";
    static const wchar_t dbl[]    = L"\u2554\u2557\u255A\u255D\u2550\u2551\u2566\u2569\u2560\u2563\u256C";
    return (index == 1) ? dbl : single;
}

void ScreenBuffer::draw_rect(const Rect& r, Color color, int line_set_index)
{
    if (r.w <= 0 || r.h <= 0) return;
    const wchar_t* ls = line_set(line_set_index);

    int x0 = r.x;
    int y0 = r.y;
    int x1 = r.x + r.w - 1;
    int y1 = r.y + r.h - 1;
    if (x0 > x1 || y0 > y1) return;

    auto put = [&](int y, int x, wchar_t ch)
    {
        if (y < 0 || x < 0) return;
        set_text(size_t(y), size_t(x), std::wstring(1, ch), color);
    };

    put(y0, x0, ls[0]);
    put(y0, x1, ls[1]);
    put(y1, x0, ls[2]);
    put(y1, x1, ls[3]);

    if (x1 - x0 > 1)
    {
        std::wstring h(size_t(x1 - x0 - 1), ls[4]);
        if (y0 >= 0 && x0 + 1 >= 0)
            set_text(size_t(y0), size_t(x0 + 1), h, color);
        if (y1 >= 0 && x0 + 1 >= 0)
            set_text(size_t(y1), size_t(x0 + 1), h, color);
    }

    if (y1 - y0 > 1)
    {
        for (int y = y0 + 1; y < y1; ++y)
        {
            put(y, x0, ls[5]);
            put(y, x1, ls[5]);
        }
    }
}

void ScreenBuffer::draw_hline(const Rect& r, int y, Color color, int line_set_index)
{
    if (r.w <= 2) return;
    const wchar_t* ls = line_set(line_set_index);

    int x0 = r.x;
    int x1 = r.x + r.w - 1;
    if (y < 0) return;

    if (x0 >= 0)
        set_text(size_t(y), size_t(x0), std::wstring(1, ls[8]), color);
    if (x1 >= 0)
        set_text(size_t(y), size_t(x1), std::wstring(1, ls[9]), color);
    if (x1 - x0 > 1 && x0 + 1 >= 0)
        set_text(size_t(y), size_t(x0 + 1), std::wstring(size_t(x1 - x0 - 1), ls[4]), color);
}

// --- DoubleBuffer ---

namespace
{
    class ScreenRenderer : public IRenderer
    {
    public:
        void set_color_pair(Color color) override { Screen::set_color_pair(static_cast<short>(color)); }
        void goto_xy(int x, int y) override { Screen::goto_xy(x, y); }
        void print(const wchar_t* text) override { addwstr(text); }
        void refresh() override { Screen::refresh(); }
    };

    ScreenRenderer& default_renderer()
    {
        static ScreenRenderer instance;
        return instance;
    }
}

DoubleBuffer::DoubleBuffer(size_t width, size_t height, IRenderer* renderer)
    : m_Renderer(renderer ? renderer : &default_renderer())
{
    m_Buffers.reserve(2);
    m_Buffers.emplace_back(width, height);
    m_Buffers.emplace_back(width, height);
    m_Background = &m_Buffers[1];
}

ScreenBuffer& DoubleBuffer::get()
{
    return *m_Background;
}

void DoubleBuffer::draw_and_swap()
{
    ScreenBuffer& bg = *m_Background;
    ScreenBuffer& fg = (m_Background == &m_Buffers[0]) ? m_Buffers[1] : m_Buffers[0];

    std::vector<Color> bg_colors, fg_colors;
    std::wstring bg_chars, fg_chars;

    auto expand = [](const ScreenBuffer::ColorRow& row, size_t width,
                     std::vector<Color>& out_colors, std::wstring& out_chars)
    {
        out_colors.assign(width, 0);
        out_chars.assign(width, L' ');
        size_t c = 0;
        for (const auto& seg : row)
        {
            for (wchar_t ch : seg.text)
            {
                if (c >= width) return;
                out_colors[c] = seg.color;
                out_chars[c] = ch;
                ++c;
            }
        }
    };

    for (size_t row = 0; row < bg.m_Height; ++row)
    {
        if (bg.m_Buffer[row] == fg.m_Buffer[row])
            continue;

        expand(bg.m_Buffer[row], bg.m_Width, bg_colors, bg_chars);
        expand(fg.m_Buffer[row], fg.m_Width, fg_colors, fg_chars);

        size_t col = 0;
        while (col < bg.m_Width)
        {
            if (bg_colors[col] == fg_colors[col] && bg_chars[col] == fg_chars[col])
            {
                ++col;
                continue;
            }

            size_t run_start = col;
            Color run_color = bg_colors[col];
            std::wstring run_text;
            run_text.push_back(bg_chars[col]);
            ++col;

            while (col < bg.m_Width
                && bg_colors[col] == run_color
                && !(bg_colors[col] == fg_colors[col] && bg_chars[col] == fg_chars[col]))
            {
                run_text.push_back(bg_chars[col]);
                ++col;
            }

            m_Renderer->set_color_pair(run_color);
            m_Renderer->goto_xy(static_cast<int>(run_start), static_cast<int>(row));
            m_Renderer->print(run_text.c_str());
        }
    }

    m_Renderer->refresh();

    m_Background = &fg;
}
