#include <gtest/gtest.h>
#include "type_ahead.h"

namespace
{
    const std::vector<std::string> names = {
        "app/",          // 0
        "tide",          // 1
        "build_job.cpp", // 2
        "doc.cpp",       // 3
        "main.cpp",      // 4
        "project_pane.cpp", // 5
        "view.cpp",      // 6
        "Doc.h",         // 7
    };
}

TEST(TypeAheadTest, PrefixMatchIsPreferredOverContains)
{
    // "doc" is contained in "build_job.cpp"? no. In "doc.cpp" (prefix) and "Doc.h" (prefix).
    auto m = type_ahead::find(names, "doc", 0);
    EXPECT_EQ(m.index, 3);
    EXPECT_TRUE(m.prefix);
    EXPECT_EQ(m.offset, 0u);

    // "pane" only appears inside "project_pane.cpp".
    m = type_ahead::find(names, "pane", 0);
    EXPECT_EQ(m.index, 5);
    EXPECT_FALSE(m.prefix);
    EXPECT_EQ(m.offset, 8u);

    // "cpp": several contain it, none start with it -> first containing from start.
    m = type_ahead::find(names, "cpp", 0);
    EXPECT_EQ(m.index, 2);
    EXPECT_FALSE(m.prefix);

    // A later prefix match beats an earlier contains match.
    // "tide" is contained nowhere else, but "ti" -> "tide" (prefix) vs nothing.
    m = type_ahead::find(names, "vi", 0);
    EXPECT_EQ(m.index, 6);
    EXPECT_TRUE(m.prefix);
}

TEST(TypeAheadTest, SearchStartsAtStartAndWraps)
{
    EXPECT_EQ(type_ahead::find(names, "doc", 3).index, 3) << "inclusive start";
    EXPECT_EQ(type_ahead::find(names, "doc", 4).index, 7) << "next after doc.cpp";
    EXPECT_EQ(type_ahead::find(names, "doc", 8).index, 3) << "wraps past the end";
    EXPECT_EQ(type_ahead::find(names, "doc", -1).index, 7) << "negative start wraps too";
}

TEST(TypeAheadTest, CaseInsensitive)
{
    EXPECT_EQ(type_ahead::find(names, "DOC", 0).index, 3);
    EXPECT_EQ(type_ahead::find(names, "doc.H", 0).index, 7);
    EXPECT_EQ(type_ahead::find(names, "MAIN", 0).index, 4);
}

TEST(TypeAheadTest, NoMatchAndEdgeCases)
{
    EXPECT_FALSE(type_ahead::find(names, "zzz", 0).found());
    EXPECT_FALSE(type_ahead::find(names, "", 0).found());
    EXPECT_FALSE(type_ahead::find({}, "a", 0).found());
    EXPECT_EQ(type_ahead::find(names, "app/", 0).index, 0);
}
