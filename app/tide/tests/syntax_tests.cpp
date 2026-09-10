#include <gtest/gtest.h>
#include "syntax.h"

namespace
{
    // Render a classification as a string of letters aligned with the input:
    // K keyword, C comment, S string, N number, '.' plain.
    std::string classify(const std::string& line, LexState& st)
    {
        std::string out;
        for (LexClass c : lex_cpp_line(line, st))
            out.push_back(c == LexClass::Keyword ? 'K' : c == LexClass::Comment ? 'C'
                : c == LexClass::String ? 'S' : c == LexClass::Number ? 'N' : '.');
        return out;
    }
    std::string classify(const std::string& line)
    {
        LexState st;
        return classify(line, st);
    }
}

TEST(SyntaxTest, KeywordsAreWholeWordsOnly)
{
    EXPECT_EQ(classify("namespace fs = std::filesystem;"),
                       "KKKKKKKKK......................");
    EXPECT_EQ(classify("return_value = returned;"),
                       "........................");   // not `return`
    EXPECT_EQ(classify("if (x) return 0; else while(1) {}"),
                       "KK.....KKKKKK.N..KKKK.KKKKK.N....");
    EXPECT_EQ(classify("static_cast<int>(this)"),
                       "KKKKKKKKKKK.KKK..KKKK.");
    EXPECT_TRUE(is_cpp_keyword("nullptr"));
    EXPECT_TRUE(is_cpp_keyword("override"));
    EXPECT_FALSE(is_cpp_keyword("string"));
    EXPECT_FALSE(is_cpp_keyword("Namespace"));
}

TEST(SyntaxTest, LineCommentsRunToEndOfLineAndSwallowEverything)
{
    EXPECT_EQ(classify("int x = 1; // return \"s\" 42"),
                       "KKK.....N..CCCCCCCCCCCCCCCC");
    EXPECT_EQ(classify("std::string url = \"http://x\"; // not a comment inside"),
                       "..................SSSSSSSSSS..CCCCCCCCCCCCCCCCCCCCCCC");
}

TEST(SyntaxTest, BlockCommentsSpanLinesViaState)
{
    LexState st;
    EXPECT_EQ(classify("int a; /* start", st), "KKK....CCCCCCCC");
    EXPECT_TRUE(st.in_block_comment);
    EXPECT_EQ(classify("  still int here", st), "CCCCCCCCCCCCCCCC");
    EXPECT_EQ(classify("end */ int b; /* c */ 7", st), "CCCCCC.KKK....CCCCCCC.N");
    EXPECT_FALSE(st.in_block_comment);
}

TEST(SyntaxTest, StringAndCharLiteralsHonourEscapesAndPrefixes)
{
    EXPECT_EQ(classify("f(\"a\\\"b\", 'c', '\\'', L\"w\", u8\"x\")"),
                       "..SSSSSS..SSS..SSSS..SSSS..SSSSS.");
    EXPECT_EQ(classify("const char* s = \"unterminated"),
                       "KKKKK.KKKK......SSSSSSSSSSSSS");
    EXPECT_EQ(classify("char q = '\"'; int n = 2;"),
                       "KKKK.....SSS..KKK.....N.");
}

TEST(SyntaxTest, RawStringsIgnoreQuotesAndSpanLines)
{
    EXPECT_EQ(classify("auto r = R\"(a \" b // c)\"; int z;"),
                       "KKKK.....SSSSSSSSSSSSSSS..KKK...");
    LexState st;
    EXPECT_EQ(classify("s = R\"xy(first", st), "....SSSSSSSSSS");
    EXPECT_EQ(st.raw_terminator, ")xy\"");
    EXPECT_EQ(classify("  \" not the end )x\" ", st), "SSSSSSSSSSSSSSSSSSSS");
    EXPECT_EQ(classify("tail)xy\"; return", st), "SSSSSSSS..KKKKKK");
    EXPECT_TRUE(st.raw_terminator.empty());
}

TEST(SyntaxTest, NumbersInAllTheUsualSpellings)
{
    EXPECT_EQ(classify("x = 42 + 0x1F + 0b101 + 1'000 + 3.14e-2f + .5 + 7u;"),
                       "....NN...NNNN...NNNNN...NNNNN...NNNNNNNN...NN...NN.");
    EXPECT_EQ(classify("var123 = a2b;"),
                       "............."); // digits glued to identifiers are not numbers
    EXPECT_EQ(classify("p->x1 = obj.y2;"),
                       "..............."); // ...also after '.' and '->'
}

TEST(SyntaxTest, EmptyAndWhitespaceLines)
{
    EXPECT_EQ(classify(""), "");
    EXPECT_EQ(classify("   \t "), ".....");
}

TEST(SyntaxTest, RecognisesCppSourceExtensionsCaseInsensitively)
{
    for (const char* p : {"a.cpp", "a.h", "a.hpp", "a.cc", "a.cxx", "a.C", "a.HPP", "dir/x.inl"})
        EXPECT_TRUE(is_cpp_source(p)) << p;
    for (const char* p : {"a.py", "a.txt", "a", "CMakeLists.txt", "a.json", "a.md"})
        EXPECT_FALSE(is_cpp_source(p)) << p;
}
