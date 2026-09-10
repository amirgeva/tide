#include <gtest/gtest.h>
#include "screen_buffer.h"

namespace
{
    constexpr wchar_t R = L'\uFFFD'; // replacement character

    std::wstring row(const ScreenBuffer& b, size_t r, size_t n)
    {
        std::wstring out;
        for (size_t c = 0; c < n; ++c) out.push_back(b.char_at(r, c));
        return out;
    }
}

TEST(Utf8DecodeTest, AsciiIsIdentity)
{
    EXPECT_EQ(utf8_to_wstring(""), L"");
    EXPECT_EQ(utf8_to_wstring("hello.cpp"), L"hello.cpp");
}

TEST(Utf8DecodeTest, MultiByteSequencesDecodeToOneCodepointEach)
{
    EXPECT_EQ(utf8_to_wstring("caf\xC3\xA9"), L"caf\u00E9");                      // 2-byte
    EXPECT_EQ(utf8_to_wstring("\xE2\x94\x80"), L"\u2500");                         // 3-byte
    EXPECT_EQ(utf8_to_wstring("\xF0\x9F\x98\x80"), L"\U0001F600");                 // 4-byte
    EXPECT_EQ(utf8_to_wstring("\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"), L"\u043F\u0440\u0438\u0432\u0435\u0442");
}

TEST(Utf8DecodeTest, InvalidSequencesBecomeSingleReplacementChar)
{
    // A lone continuation byte, a stray lead byte at end-of-input, a lead byte
    // followed by a non-continuation byte, and overlong / out-of-range forms
    // each collapse to exactly one U+FFFD so column counts never exceed byte counts.
    EXPECT_EQ(utf8_to_wstring("\x80"), std::wstring(1, R));
    EXPECT_EQ(utf8_to_wstring("a\xC3"), std::wstring(L"a") + R);
    EXPECT_EQ(utf8_to_wstring("\xE2\x94"), std::wstring(1, R));
    EXPECT_EQ(utf8_to_wstring("\xC3" "x"), std::wstring(1, R) + L"x");
    EXPECT_EQ(utf8_to_wstring("\xFF"), std::wstring(1, R));
    EXPECT_EQ(utf8_to_wstring("\xC0\xAF"), std::wstring(1, R));         // overlong '/'
    EXPECT_EQ(utf8_to_wstring("\xED\xA0\x80"), std::wstring(1, R));     // UTF-16 surrogate
    EXPECT_EQ(utf8_to_wstring("\xF4\x90\x80\x80"), std::wstring(1, R)); // > U+10FFFF
}

TEST(Utf8DecodeTest, DecodedLengthNeverExceedsByteLength)
{
    const char* inputs[] = {"abc", "\xC3\xA9", "\x80\x80\x80", "\xF0\x9F", "a\xE2\x94" "b", "\xC3\xA9\xC3"};
    for (const char* in : inputs)
        EXPECT_LE(utf8_to_wstring(in).size(), std::string(in).size()) << in;
}

TEST(ScreenBufferTest, NarrowSetTextDecodesUtf8)
{
    ScreenBuffer b(8, 1);
    b.clear(1);
    b.set_text(0, 0, std::string("caf\xC3\xA9.h"), 2);
    EXPECT_EQ(row(b, 0, 8), L"caf\u00E9.h  ");
    EXPECT_EQ(b.color_at(0, 3), 2u);
    EXPECT_EQ(b.color_at(0, 5), 2u);
    EXPECT_EQ(b.color_at(0, 6), 1u);
}
