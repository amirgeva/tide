#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include "config.h"
#include "state.h"

// HOME is pointed at a private directory by config_tests.cpp's IsolatedHome
// (same test binary), so state.json below is a scratch file.

namespace
{
    std::string slurp(const std::filesystem::path& p)
    {
        std::ifstream in(p);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
}

// Must run before any other ui_state call in this binary: state.json is read
// once and cached, so this is the only chance to exercise the legacy parser.
TEST(UiStateTest, LegacyPathListStillLoads)
{
    const auto file = get_config_directory() / "state.json";
    std::ofstream(file) << "{ \"last_dialog_dir\": \"/tmp\", "
                           "\"open_files\": [ \"/tmp/old_a.cpp\", \"/tmp/old_b.h\" ] }";
    const ui_state::Session r = ui_state::get_session();
    ASSERT_EQ(r.files.size(), 2u);
    EXPECT_EQ(r.files[0].path, "/tmp/old_a.cpp");
    EXPECT_EQ(r.files[1].path, "/tmp/old_b.h");
    EXPECT_EQ(r.files[0].cursor_y, 0);
    EXPECT_EQ(r.active, -1);
    EXPECT_EQ(ui_state::get_last_dialog_dir(), "/tmp");
}

TEST(UiStateTest, SessionRoundTripsPositionsAndActiveTab)
{
    ui_state::Session s;
    s.files.push_back({"/tmp/a.cpp", 4, 120, 0, 100});
    s.files.push_back({"/tmp/b.h", 0, 0, 0, 0});
    s.files.push_back({"/tmp/c.cpp", 17, 3, 5, 0});
    s.active = 2;
    ui_state::set_session(s);

    const ui_state::Session r = ui_state::get_session();
    ASSERT_EQ(r.files.size(), 3u);
    EXPECT_EQ(r.files[0].path, "/tmp/a.cpp");
    EXPECT_EQ(r.files[0].cursor_x, 4);
    EXPECT_EQ(r.files[0].cursor_y, 120);
    EXPECT_EQ(r.files[0].scroll_y, 100);
    EXPECT_EQ(r.files[2].cursor_x, 17);
    EXPECT_EQ(r.files[2].scroll_x, 5);
    EXPECT_EQ(r.active, 2);

    // The path-only view of the same data still works.
    const auto paths = ui_state::get_open_files();
    ASSERT_EQ(paths.size(), 3u);
    EXPECT_EQ(paths[1], "/tmp/b.h");

    const std::string json = slurp(get_config_directory() / "state.json");
    EXPECT_NE(json.find("\"cursor_y\": \"120\""), std::string::npos) << json;
    EXPECT_NE(json.find("\"active_file\": \"2\""), std::string::npos) << json;
}

TEST(UiStateTest, PathOnlySetterClearsPositionsAndActive)
{
    ui_state::set_open_files({"/tmp/x.cpp", "/tmp/y.cpp"});
    const ui_state::Session r = ui_state::get_session();
    ASSERT_EQ(r.files.size(), 2u);
    EXPECT_EQ(r.files[0].cursor_y, 0);
    EXPECT_EQ(r.active, -1);
}

TEST(UiStateTest, ActiveIndexOutOfRangeIsDropped)
{
    ui_state::Session s;
    s.files.push_back({"/tmp/only.cpp", 1, 2, 3, 4});
    s.active = 7;
    ui_state::set_session(s);
    EXPECT_EQ(ui_state::get_session().active, -1);
}
