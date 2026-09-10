#include <gtest/gtest.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include "config.h"

namespace
{
    // get_config_directory() caches HOME on first use, so point it at a
    // private scratch directory before any test in this binary touches it.
    struct IsolatedHome
    {
        std::filesystem::path dir;
        IsolatedHome()
        {
            dir = std::filesystem::temp_directory_path()
                / ("tide_config_tests_" + std::to_string(::getpid()));
            std::filesystem::create_directories(dir);
            ::setenv("HOME", dir.c_str(), 1);
        }
        ~IsolatedHome() { std::filesystem::remove_all(dir); }
    } isolated_home;

    std::string slurp(const std::filesystem::path& p)
    {
        std::ifstream in(p);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
}

TEST(ConfigShortcutsTest, SaveThenLookupAndPreserveOtherSettings)
{
    const auto file = get_config_file();
    {
        std::ofstream out(file);
        out << "{ \"change_debounce_ms\": 250, \"shortcuts\": { \"file.new\": \"F9\" } }";
    }

    EXPECT_EQ(config_shortcut("file.new", "Ctrl+N"), "F9");
    EXPECT_EQ(config_shortcut("file.open", "Ctrl+O"), "Ctrl+O");

    ASSERT_TRUE(save_shortcuts({{"file.open", "F5"}, {"file.save", ""}}));

    // The cache is refreshed: the old override is gone, new ones are visible.
    EXPECT_EQ(config_shortcut("file.new", "Ctrl+N"), "Ctrl+N");
    EXPECT_EQ(config_shortcut("file.open", "Ctrl+O"), "F5");
    EXPECT_EQ(config_shortcut("file.save", "Ctrl+S"), "") << "empty must persist as 'no shortcut'";

    // Dotted ids are stored as single literal keys, other settings survive.
    const std::string json = slurp(file);
    EXPECT_NE(json.find("\"file.open\""), std::string::npos) << json;
    EXPECT_EQ(json.find("\"file\":"), std::string::npos) << "id was split on '.'\n" << json;
    EXPECT_NE(json.find("\"change_debounce_ms\""), std::string::npos) << json;
    EXPECT_NE(json.find("250"), std::string::npos) << json;
}

TEST(ConfigShortcutsTest, SaveWithNoOverridesWritesEmptyBlock)
{
    ASSERT_TRUE(save_shortcuts({}));
    EXPECT_EQ(config_shortcut("file.open", "Ctrl+O"), "Ctrl+O");
    EXPECT_NE(slurp(get_config_file()).find("\"shortcuts\""), std::string::npos);
}

TEST(ConfigColorsTest, TableCoversEveryPairAndDefaultPaletteIsSane)
{
    const auto& entries = color_entries();
    ASSERT_EQ(entries.size(), 21u);
    std::set<int> pairs;
    for (const auto& e : entries) pairs.insert(e.pair);
    EXPECT_EQ(pairs.size(), entries.size()) << "duplicate pair index in color_entries()";

    const Config cfg = default_config();
    ASSERT_EQ(cfg.palette.size(), size_t(PALETTE_SIZE));
    for (short s = 0; s < PALETTE_SIZE; ++s)
    {
        EXPECT_EQ(cfg.palette[size_t(s)].index, s) << "defaults map slot n to xterm colour n";
        EXPECT_EQ(slot_from_name(cfg, slot_name(cfg, s), -1), s);
    }
    EXPECT_EQ(slot_name(cfg, 0), "black");
    EXPECT_EQ(slot_name(cfg, 15), "bright_white");
    EXPECT_EQ(slot_from_name(cfg, "RED", -1), 1) << "names are case-insensitive";
    EXPECT_EQ(slot_from_name(cfg, "no-such-colour", 5), 5);
    EXPECT_EQ(slot_from_name(cfg, "12", -1), 12) << "a bare slot number is accepted";
    EXPECT_EQ(slot_name(cfg, 99), "bright_white") << "out of range clamps rather than crashing";
}

TEST(ConfigColorsTest, RenamedSlotsStillResolveLegacyNames)
{
    Config cfg = default_config();
    cfg.palette[3].name = "orange";
    EXPECT_EQ(slot_from_name(cfg, "orange", -1), 3);
    EXPECT_EQ(slot_from_name(cfg, "yellow", -1), 3) << "old default name keeps working";
    // A user name shadows a default name that now lives elsewhere.
    cfg.palette[9].name = "yellow";
    EXPECT_EQ(slot_from_name(cfg, "yellow", -1), 9);
}

TEST(ConfigColorsTest, SlotNameValidation)
{
    const Config cfg = default_config();
    EXPECT_TRUE(valid_slot_name(cfg, 3, "orange"));
    EXPECT_TRUE(valid_slot_name(cfg, 3, "yellow")) << "keeping your own name is fine";
    EXPECT_TRUE(valid_slot_name(cfg, 3, "c-64_blue"));
    EXPECT_FALSE(valid_slot_name(cfg, 3, "red")) << "taken by another slot";
    EXPECT_FALSE(valid_slot_name(cfg, 3, "Red")) << "uniqueness is case-insensitive";
    EXPECT_FALSE(valid_slot_name(cfg, 3, ""));
    EXPECT_FALSE(valid_slot_name(cfg, 3, "has space"));
    EXPECT_FALSE(valid_slot_name(cfg, 3, std::string(PALETTE_NAME_MAX + 1, 'a')));
}

TEST(ConfigColorsTest, ResolveTerminalColorDegradesGracefully)
{
    Config cfg = default_config();
    cfg.palette[1].index = 196;  // "red" -> a bright 256-colour red
    cfg.palette[9].index = 208;  // "bright_red" -> orange
    EXPECT_EQ(resolve_terminal_color(cfg, 1, 256), 196);
    EXPECT_EQ(resolve_terminal_color(cfg, 9, 256), 208);
    EXPECT_EQ(resolve_terminal_color(cfg, 1, 16), 1) << "16-colour terminal: slot is the colour";
    EXPECT_EQ(resolve_terminal_color(cfg, 9, 16), 9);
    EXPECT_EQ(resolve_terminal_color(cfg, 9, 8), 1) << "8-colour terminal: bright_red -> red";
    EXPECT_EQ(resolve_terminal_color(cfg, 15, 8), 7);
    EXPECT_EQ(resolve_terminal_color(cfg, -1, 256), cfg.palette[0].index) << "bad slot -> slot 0";
}

TEST(ConfigColorsTest, SaveColorsPersistsPaletteAndColorsByName)
{
    const auto file = get_config_file();
    {
        std::ofstream out(file);
        out << "{ \"change_debounce_ms\": 250, \"shortcuts\": { \"file.new\": \"F9\" } }";
    }
    Config cfg = default_config();
    cfg.palette[6] = { "teal", 37 };
    cfg.syntax_keyword = { 6, 4 }; // teal on blue
    cfg.text           = { 7, 0 }; // white on black
    ASSERT_TRUE(save_colors(cfg));

    EXPECT_EQ(get_config().syntax_keyword.fg, 6);
    EXPECT_EQ(get_config().text.bg, 0);
    EXPECT_EQ(get_config().palette[6].name, "teal");
    EXPECT_EQ(get_config().palette[6].index, 37);

    const std::string json = slurp(file);
    EXPECT_NE(json.find("\"palette\""), std::string::npos) << json;
    EXPECT_NE(json.find("\"teal\""), std::string::npos) << json;
    EXPECT_NE(json.find("\"37\""), std::string::npos) << json;
    EXPECT_NE(json.find("\"syntax_keyword\""), std::string::npos) << json;
    EXPECT_NE(json.find("\"fg\": \"teal\""), std::string::npos) << "colors reference the slot's current name\n" << json;
    EXPECT_NE(json.find("\"file.new\": \"F9\""), std::string::npos) << "shortcuts must be preserved\n" << json;
    EXPECT_NE(json.find("250"), std::string::npos) << "debounce must be preserved\n" << json;
}

TEST(ConfigColorsTest, ParseHandlesLegacyFilesRenamesAndDuplicates)
{
    const auto file = std::filesystem::temp_directory_path() / "tide_parse_test.json";
    auto write = [&](const char* json) { std::ofstream(file) << json; };

    // Pre-palette file: no "palette" block, colours by the classic names.
    write("{ \"colors\": { \"text\": { \"fg\": \"cyan\", \"bg\": \"black\" } } }");
    Config a = parse_config_file(file);
    EXPECT_EQ(a.text.fg, 6);
    EXPECT_EQ(a.text.bg, 0);
    EXPECT_EQ(a.palette, default_config().palette);

    // Renamed slot with a 256 index; colours refer to the new name, and one
    // still uses a legacy name.
    write("{ \"palette\": [ {\"name\":\"black\",\"index\":16}, {\"name\":\"red\",\"index\":196},"
          "  {\"name\":\"green\",\"index\":2}, {\"name\":\"orange\",\"index\":208} ],"
          "  \"colors\": { \"text\": { \"fg\": \"orange\", \"bg\": \"black\" },"
          "               \"menu\": { \"fg\": \"yellow\", \"bg\": \"red\" } } }");
    Config b = parse_config_file(file);
    EXPECT_EQ(b.palette[0].index, 16);
    EXPECT_EQ(b.palette[1].index, 196);
    EXPECT_EQ(b.palette[3].name, "orange");
    EXPECT_EQ(b.palette[3].index, 208);
    EXPECT_EQ(b.palette[4].name, "blue") << "slots beyond the array keep defaults";
    EXPECT_EQ(b.text.fg, 3);
    EXPECT_EQ(b.text.bg, 0);
    EXPECT_EQ(b.menu.fg, 3) << "legacy name 'yellow' resolves to the renamed slot";
    EXPECT_EQ(b.menu.bg, 1);

    // Swapped default names must be honoured, duplicates and junk resolved.
    write("{ \"palette\": [ {\"name\":\"blue\",\"index\":4}, {\"name\":\"black\",\"index\":0},"
          "  {\"name\":\"blue\",\"index\":300}, {\"name\":\"bad name!\",\"index\":-5} ] }");
    Config c = parse_config_file(file);
    EXPECT_EQ(c.palette[0].name, "blue");
    EXPECT_EQ(c.palette[1].name, "black");
    EXPECT_EQ(c.palette[2].name, "slot2") << "later duplicate gets a neutral name";
    EXPECT_EQ(c.palette[2].index, 255) << "index clamped";
    EXPECT_EQ(c.palette[3].name, "yellow") << "malformed name ignored, default kept";
    EXPECT_EQ(c.palette[3].index, 0) << "index clamped";
    EXPECT_EQ(c.palette[4].name, "slot4") << "the untouched default 'blue' now collides with slot 0";

    write("this is not json");
    EXPECT_EQ(parse_config_file(file).palette, default_config().palette);
    std::filesystem::remove(file);
}
