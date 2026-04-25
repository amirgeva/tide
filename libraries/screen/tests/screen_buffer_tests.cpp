#include <gtest/gtest.h>
#include "screen_buffer.h"

namespace
{
    std::string read_row(const ScreenBuffer& b, size_t row)
    {
        std::string out;
        out.reserve(b.width());
        for (size_t c = 0; c < b.width(); ++c)
            out.push_back(static_cast<char>(b.char_at(row, c)));
        return out;
    }

    std::vector<Color> read_row_colors(const ScreenBuffer& b, size_t row)
    {
        std::vector<Color> out;
        out.reserve(b.width());
        for (size_t c = 0; c < b.width(); ++c)
            out.push_back(b.color_at(row, c));
        return out;
    }
}

TEST(ScreenBufferTest, ConstructorSetsDimensions)
{
    ScreenBuffer b(80, 25);
    EXPECT_EQ(b.width(), 80u);
    EXPECT_EQ(b.height(), 25u);
}

TEST(ScreenBufferTest, ConstructorInitializesWithSpaces)
{
    ScreenBuffer b(10, 3);
    for (size_t r = 0; r < 3; ++r)
    {
        EXPECT_EQ(read_row(b, r), std::string(10, ' '));
    }
}

TEST(ScreenBufferTest, ClearFillsAllCellsWithColor)
{
    ScreenBuffer b(5, 2);
    b.clear(7);

    for (size_t r = 0; r < 2; ++r)
    {
        EXPECT_EQ(read_row(b, r), std::string(5, ' '));
        for (size_t c = 0; c < 5; ++c)
            EXPECT_EQ(b.color_at(r, c), 7u) << "row=" << r << " col=" << c;
    }
}

TEST(ScreenBufferTest, SetTextAtOrigin)
{
    ScreenBuffer b(10, 1);
    b.clear(1);
    b.set_text(0, 0, "hello", 3);

    EXPECT_EQ(read_row(b, 0), "hello     ");
    for (size_t c = 0; c < 5; ++c)
        EXPECT_EQ(b.color_at(0, c), 3u);
    for (size_t c = 5; c < 10; ++c)
        EXPECT_EQ(b.color_at(0, c), 1u);
}

TEST(ScreenBufferTest, SetTextInMiddle)
{
    ScreenBuffer b(10, 1);
    b.clear(1);
    b.set_text(0, 3, "ab", 5);

    EXPECT_EQ(read_row(b, 0), "   ab     ");
    std::vector<Color> expected = {1,1,1, 5,5, 1,1,1,1,1};
    EXPECT_EQ(read_row_colors(b, 0), expected);
}

TEST(ScreenBufferTest, SetTextOverlappingExisting)
{
    ScreenBuffer b(10, 1);
    b.clear(1);
    b.set_text(0, 2, "AAAA", 2);  // cols 2..5 -> color 2
    b.set_text(0, 4, "BB", 3);    // cols 4..5 -> color 3

    EXPECT_EQ(read_row(b, 0), "  AABB    ");
    std::vector<Color> expected = {1,1, 2,2, 3,3, 1,1,1,1};
    EXPECT_EQ(read_row_colors(b, 0), expected);
}

TEST(ScreenBufferTest, SetTextFullyReplacingMultipleSegments)
{
    ScreenBuffer b(10, 1);
    b.clear(1);
    b.set_text(0, 2, "AA", 2);
    b.set_text(0, 4, "BB", 3);
    b.set_text(0, 6, "CC", 4);
    // Now replace columns 1..8 with one run
    b.set_text(0, 1, "XXXXXXXX", 5);

    EXPECT_EQ(read_row(b, 0), " XXXXXXXX ");
    for (size_t c = 1; c <= 8; ++c)
        EXPECT_EQ(b.color_at(0, c), 5u) << "col=" << c;
    EXPECT_EQ(b.color_at(0, 0), 1u);
    EXPECT_EQ(b.color_at(0, 9), 1u);
}

TEST(ScreenBufferTest, SetTextClampsAtRightEdge)
{
    ScreenBuffer b(5, 1);
    b.clear(1);
    b.set_text(0, 3, "abcdef", 2);

    EXPECT_EQ(read_row(b, 0), "   ab");
    EXPECT_EQ(b.color_at(0, 0), 1u);
    EXPECT_EQ(b.color_at(0, 2), 1u);
    EXPECT_EQ(b.color_at(0, 3), 2u);
    EXPECT_EQ(b.color_at(0, 4), 2u);
}

TEST(ScreenBufferTest, SetTextIgnoredWhenOutOfBounds)
{
    ScreenBuffer b(5, 2);
    b.clear(1);

    b.set_text(5, 0, "x", 2);   // row out of bounds
    b.set_text(0, 5, "x", 2);   // col out of bounds
    b.set_text(0, 0, "",  2);   // empty text

    EXPECT_EQ(read_row(b, 0), "     ");
    EXPECT_EQ(read_row(b, 1), "     ");
    for (size_t c = 0; c < 5; ++c)
    {
        EXPECT_EQ(b.color_at(0, c), 1u);
        EXPECT_EQ(b.color_at(1, c), 1u);
    }
}

TEST(ScreenBufferTest, ClearAfterWritesResetsAll)
{
    ScreenBuffer b(6, 2);
    b.clear(1);
    b.set_text(0, 0, "hello", 4);
    b.set_text(1, 2, "wo", 5);

    b.clear(9);

    for (size_t r = 0; r < 2; ++r)
    {
        EXPECT_EQ(read_row(b, r), "      ");
        for (size_t c = 0; c < 6; ++c)
            EXPECT_EQ(b.color_at(r, c), 9u);
    }
}

TEST(ScreenBufferTest, SetTextPreservesOtherRows)
{
    ScreenBuffer b(8, 3);
    b.clear(1);
    b.set_text(1, 1, "mid", 2);

    EXPECT_EQ(read_row(b, 0), "        ");
    EXPECT_EQ(read_row(b, 1), " mid    ");
    EXPECT_EQ(read_row(b, 2), "        ");
}

TEST(DoubleBufferTest, GetReturnsMutableBackgroundBuffer)
{
    DoubleBuffer db(6, 1);
    ScreenBuffer& bg = db.get();
    EXPECT_EQ(bg.width(), 6u);
    EXPECT_EQ(bg.height(), 1u);

    bg.clear(1);
    bg.set_text(0, 0, "hey", 3);
    EXPECT_EQ(read_row(bg, 0), "hey   ");
}

// --- Renderer mock & draw_and_swap tests ---

namespace
{
    struct DrawCall
    {
        int x;
        int y;
        Color color;
        std::string text;
    };

    class RecordingRenderer : public IRenderer
    {
    public:
        Color current_color = 0;
        int cursor_x = 0;
        int cursor_y = 0;
        std::vector<DrawCall> calls;
        int refreshes = 0;

        void set_color_pair(Color c) override { current_color = c; }
        void goto_xy(int x, int y) override { cursor_x = x; cursor_y = y; }
        void print(const wchar_t* text) override
        {
            std::string narrow;
            size_t n = 0;
            for (const wchar_t* p = text; *p; ++p, ++n)
                narrow.push_back(static_cast<char>(*p));
            calls.push_back({cursor_x, cursor_y, current_color, std::move(narrow)});
            cursor_x += static_cast<int>(n);
        }
        void refresh() override { ++refreshes; }

        void reset() { calls.clear(); refreshes = 0; }

        // Total characters emitted via print() across all recorded calls.
        size_t chars_written() const
        {
            size_t n = 0;
            for (const auto& c : calls) n += c.text.size();
            return n;
        }
    };
}

TEST(DrawAndSwapTest, NoChangesProducesNoDrawCallsButStillRefreshes)
{
    RecordingRenderer rr;
    DoubleBuffer db(5, 2, &rr);
    // Both buffers start as spaces color 1 -> no cell differs.
    db.draw_and_swap();

    EXPECT_TRUE(rr.calls.empty());
    EXPECT_EQ(rr.refreshes, 1);
}

TEST(DrawAndSwapTest, FirstFrameEmitsEntireRowAcrossColorRuns)
{
    RecordingRenderer rr;
    DoubleBuffer db(10, 1, &rr);

    // The initial foreground buffer is filled with INVALID_COLOR, so every
    // cell of the first frame must be emitted to guarantee the screen
    // matches the buffer.
    db.get().clear(1);
    db.get().set_text(0, 2, "hi", 3);
    db.draw_and_swap();

    ASSERT_EQ(rr.calls.size(), 3u);
    EXPECT_EQ(rr.calls[0].x, 0);
    EXPECT_EQ(rr.calls[0].color, 1u);
    EXPECT_EQ(rr.calls[0].text, "  ");
    EXPECT_EQ(rr.calls[1].x, 2);
    EXPECT_EQ(rr.calls[1].color, 3u);
    EXPECT_EQ(rr.calls[1].text, "hi");
    EXPECT_EQ(rr.calls[2].x, 4);
    EXPECT_EQ(rr.calls[2].color, 1u);
    EXPECT_EQ(rr.calls[2].text, "      ");
    EXPECT_EQ(rr.refreshes, 1);
}

TEST(DrawAndSwapTest, SingleCharChangeWritesSingleChar)
{
    RecordingRenderer rr;
    DoubleBuffer db(10, 1, &rr);

    // Frame 1.
    db.get().clear(1);
    db.get().set_text(0, 0, "hello", 1);
    db.draw_and_swap();
    rr.reset();

    // Frame 2: only position 1 differs ('e' -> 'a').
    db.get().clear(1);
    db.get().set_text(0, 0, "hallo", 1);
    db.draw_and_swap();

    ASSERT_EQ(rr.calls.size(), 1u);
    EXPECT_EQ(rr.calls[0].x, 1);
    EXPECT_EQ(rr.calls[0].y, 0);
    EXPECT_EQ(rr.calls[0].text, "a");
    EXPECT_EQ(rr.chars_written(), 1u);
}

TEST(DrawAndSwapTest, ContiguousSameColorMergedIntoOneCall)
{
    RecordingRenderer rr;
    DoubleBuffer db(10, 1, &rr);

    db.get().clear(1);
    db.get().set_text(0, 0, "hello     ", 1);
    db.draw_and_swap();
    rr.reset();

    // All 5 chars change, same color.
    db.get().clear(1);
    db.get().set_text(0, 0, "HELLO", 1);
    db.draw_and_swap();

    ASSERT_EQ(rr.calls.size(), 1u);
    EXPECT_EQ(rr.calls[0].x, 0);
    EXPECT_EQ(rr.calls[0].text, "HELLO");
}

TEST(DrawAndSwapTest, RunSplitsAtColorBoundary)
{
    RecordingRenderer rr;
    DoubleBuffer db(10, 1, &rr);

    // Prime front by drawing an empty frame.
    db.get().clear(1);
    db.draw_and_swap();
    rr.reset();

    // Frame with two adjacent differing runs: "AA" color 2, then "BB" color 3.
    db.get().clear(1);
    db.get().set_text(0, 0, "AA", 2);
    db.get().set_text(0, 2, "BB", 3);
    db.draw_and_swap();

    ASSERT_EQ(rr.calls.size(), 2u);
    EXPECT_EQ(rr.calls[0].x, 0);
    EXPECT_EQ(rr.calls[0].color, 2u);
    EXPECT_EQ(rr.calls[0].text, "AA");
    EXPECT_EQ(rr.calls[1].x, 2);
    EXPECT_EQ(rr.calls[1].color, 3u);
    EXPECT_EQ(rr.calls[1].text, "BB");
}

TEST(DrawAndSwapTest, NonContiguousChangesEmitSeparateCalls)
{
    RecordingRenderer rr;
    DoubleBuffer db(10, 1, &rr);

    db.get().clear(1);
    db.get().set_text(0, 0, "abcdefghij", 1);
    db.draw_and_swap();
    rr.reset();

    // Change only columns 2 and 7; the cells between them stay the same.
    db.get().clear(1);
    db.get().set_text(0, 0, "abXdefgYij", 1);
    db.draw_and_swap();

    ASSERT_EQ(rr.calls.size(), 2u);
    EXPECT_EQ(rr.calls[0].x, 2);
    EXPECT_EQ(rr.calls[0].text, "X");
    EXPECT_EQ(rr.calls[1].x, 7);
    EXPECT_EQ(rr.calls[1].text, "Y");
}

TEST(DrawAndSwapTest, OnlyChangedRowsAreVisited)
{
    RecordingRenderer rr;
    DoubleBuffer db(5, 4, &rr);

    db.get().clear(1);
    db.get().set_text(0, 0, "row0", 1);
    db.get().set_text(2, 0, "row2", 1);
    db.draw_and_swap();
    rr.reset();

    // Change only row 2, leave rows 0/1/3 identical.
    db.get().clear(1);
    db.get().set_text(0, 0, "row0", 1);
    db.get().set_text(2, 0, "XYZ2", 1);
    db.draw_and_swap();

    // Every emitted call must target row 2 (rows 0/1/3 are untouched).
    ASSERT_FALSE(rr.calls.empty());
    for (const auto& c : rr.calls)
        EXPECT_EQ(c.y, 2);

    // And only the 3 changed chars (cols 0..2) are written; col 3 ('2') stays.
    EXPECT_EQ(rr.chars_written(), 3u);
}

TEST(DrawAndSwapTest, ColorOnlyChangeIsDetected)
{
    RecordingRenderer rr;
    DoubleBuffer db(5, 1, &rr);

    db.get().clear(1);
    db.get().set_text(0, 0, "X", 2);
    db.draw_and_swap();
    rr.reset();

    // Same char 'X' at same column, different color.
    db.get().clear(1);
    db.get().set_text(0, 0, "X", 5);
    db.draw_and_swap();

    ASSERT_EQ(rr.calls.size(), 1u);
    EXPECT_EQ(rr.calls[0].x, 0);
    EXPECT_EQ(rr.calls[0].color, 5u);
    EXPECT_EQ(rr.calls[0].text, "X");
}

TEST(DrawAndSwapTest, SwapMakesPreviousFrameTheFront)
{
    RecordingRenderer rr;
    DoubleBuffer db(5, 1, &rr);

    db.get().clear(1);
    db.get().set_text(0, 0, "abcd", 2);
    db.draw_and_swap();

    rr.reset();

    // Re-draw the identical frame to the (new) background. Since that's the
    // same content the front now holds, no cell should differ.
    db.get().clear(1);
    db.get().set_text(0, 0, "abcd", 2);
    db.draw_and_swap();

    EXPECT_TRUE(rr.calls.empty());
}
