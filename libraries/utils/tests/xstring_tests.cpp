#include <gtest/gtest.h>
#include "xstring.h"

TEST(XstringTest, TrimHandlesWhitespaceAndPreservesOtherContent)
{
    const struct
    {
        const char* input;
        const char* left;
        const char* right;
        const char* both;
    } cases[] = {
        {"", "", "", ""},
        {" ", "", "", ""},
        {"\t", "", "", ""},
        {"\n", "", "", ""},
        {"\r", "", "", ""},
        {" \t\n\r ", "", "", ""},
        {"x", "x", "x", "x"},
        {"word", "word", "word", "word"},
        {" word", "word", " word", "word"},
        {"word ", "word ", "word", "word"},
        {" \t\n\rword \t\n\r", "word \t\n\r", " \t\n\rword", "word"},
        {" left \t right ", "left \t right ", " left \t right", "left \t right"},
        {"\vword\f", "\vword\f", "\vword\f", "\vword\f"},
    };

    for (const auto& c : cases)
    {
        SCOPED_TRACE(::testing::PrintToString(c.input));
        xstring left(c.input), right(c.input), both(c.input);
        EXPECT_EQ(&left.trim_left(), &left);
        EXPECT_EQ(&right.trim_right(), &right);
        EXPECT_EQ(&both.trim(), &both);
        EXPECT_EQ(std::string(left), c.left);
        EXPECT_EQ(std::string(right), c.right);
        EXPECT_EQ(std::string(both), c.both);
    }
}

TEST(XstringTest, ReplaceAllOccurrencesTerminates)
{
    const struct
    {
        const char* input;
        const char* from;
        const char* to;
        const char* expected;
    } cases[] = {
        {"", "", "x", ""},
        {"abc", "", "x", "abc"},
        {"", "a", "b", ""},
        {"hello world", "o", "0", "hell0 w0rld"},
        {"hello", "z", "y", "hello"},
        {"banana", "a", "", "bnn"},
        {"aaaa", "aa", "b", "bb"},
        {"aaa", "a", "aa", "aaaaaa"},
        {"a.b.c", ".", "..", "a..b..c"},
        {"x", "x", "xx", "xx"},
        {"ab", "ab", "cab", "cab"},
        {"abcabc", "abc", "abc", "abcabc"},
    };

    for (const auto& c : cases)
    {
        SCOPED_TRACE(::testing::PrintToString(c.input) + " / " + ::testing::PrintToString(c.from) + " -> " + ::testing::PrintToString(c.to));
        xstring s(c.input);
        EXPECT_EQ(&s.replace(xstring(c.from), xstring(c.to)), &s);
        EXPECT_EQ(std::string(s), c.expected);
    }
}
