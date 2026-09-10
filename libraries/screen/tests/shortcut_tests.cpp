#include <gtest/gtest.h>
#include "keys.h"
#include "menu.h"
#include "shortcut.h"

namespace
{
    int fkey(int n) { return get_key("KEY_F(" + std::to_string(n) + ")").value(); }
}

TEST(ShortcutTest, ParsesModifierAndFunctionKeys)
{
    EXPECT_EQ(shortcut_key_from_display("Ctrl+O"), 15);
    EXPECT_EQ(shortcut_key_from_display("ctrl+o"), 15);
    EXPECT_EQ(shortcut_key_from_display("Alt+F"), 160 + 6);
    EXPECT_EQ(shortcut_key_from_display("F3"), fkey(3));
    EXPECT_EQ(shortcut_key_from_display("Esc"), 27);
    EXPECT_EQ(shortcut_key_from_display(""), 0);
    EXPECT_EQ(shortcut_key_from_display("Ctrl+"), 0);
    EXPECT_EQ(shortcut_key_from_display("Bogus"), 0);
}

TEST(ShortcutTest, BindableKeysRoundTripThroughDisplay)
{
    for (int k = 1; k <= 26; ++k)
    {
        if (!is_bindable_shortcut_key(k)) continue;
        EXPECT_EQ(shortcut_key_from_display(shortcut_display_from_key(k)), k) << k;
    }
    for (int k = 161; k <= 186; ++k)
        EXPECT_EQ(shortcut_key_from_display(shortcut_display_from_key(k)), k) << k;
    for (int n = 1; n <= 12; ++n)
    {
        const int k = fkey(n);
        EXPECT_EQ(shortcut_display_from_key(k), xstring("F") + xstring(n));
        EXPECT_EQ(shortcut_key_from_display(shortcut_display_from_key(k)), k) << n;
    }
    EXPECT_EQ(shortcut_display_from_key(15), "Ctrl+O");
    EXPECT_EQ(shortcut_display_from_key(166), "Alt+F");
    EXPECT_EQ(shortcut_display_from_key(get_key("KEY_UP").value()), "");
}

TEST(ShortcutTest, OnlyModifierOrFunctionKeysAreBindable)
{
    EXPECT_TRUE(is_bindable_shortcut_key(15));        // Ctrl+O
    EXPECT_TRUE(is_bindable_shortcut_key(1));         // Ctrl+A
    EXPECT_TRUE(is_bindable_shortcut_key(26));        // Ctrl+Z
    EXPECT_TRUE(is_bindable_shortcut_key(161));       // Alt+A
    EXPECT_TRUE(is_bindable_shortcut_key(186));       // Alt+Z
    EXPECT_TRUE(is_bindable_shortcut_key(fkey(1)));
    EXPECT_TRUE(is_bindable_shortcut_key(fkey(12)));

    EXPECT_FALSE(is_bindable_shortcut_key(8));        // Ctrl+H / Backspace
    EXPECT_FALSE(is_bindable_shortcut_key(9));        // Ctrl+I / Tab
    EXPECT_FALSE(is_bindable_shortcut_key(10));       // Ctrl+J / Enter
    EXPECT_FALSE(is_bindable_shortcut_key(13));       // Ctrl+M / CR
    EXPECT_FALSE(is_bindable_shortcut_key(27));       // Esc
    EXPECT_FALSE(is_bindable_shortcut_key('a'));
    EXPECT_FALSE(is_bindable_shortcut_key('1'));
    EXPECT_FALSE(is_bindable_shortcut_key(' '));
    EXPECT_FALSE(is_bindable_shortcut_key(0));
    EXPECT_FALSE(is_bindable_shortcut_key(get_key("KEY_UP").value()));
    EXPECT_FALSE(is_bindable_shortcut_key(fkey(13)));
}

TEST(MenuTest, SetShortcutRebindsByActionIdAcrossSubmenus)
{
    int fired = 0;
    auto menubar = std::make_shared<Menu>(false);
    auto file = std::make_shared<Menu>();
    file->set_title("File");
    MenuItem open("&Open", [&fired]() { ++fired; });
    open.set_action_id("file.open");
    open.set_shortcut("Ctrl+O");
    file->add_item(open);
    menubar->add_item(MenuItem{"&File", file});

    ASSERT_NE(menubar->find_action("file.open"), nullptr);
    EXPECT_EQ(menubar->find_action("file.open")->shortcut_name(), "Ctrl+O");
    EXPECT_EQ(menubar->find_action("nope"), nullptr);
    EXPECT_TRUE(menubar->dispatch_shortcut(15));
    EXPECT_EQ(fired, 1);

    EXPECT_TRUE(menubar->set_shortcut("file.open", "F5"));
    EXPECT_FALSE(menubar->dispatch_shortcut(15));
    EXPECT_TRUE(menubar->dispatch_shortcut(fkey(5)));
    EXPECT_EQ(fired, 2);
    EXPECT_EQ(menubar->find_action("file.open")->shortcut_name(), "F5");

    EXPECT_TRUE(menubar->set_shortcut("file.open", ""));
    EXPECT_FALSE(menubar->find_action("file.open")->has_shortcut());
    EXPECT_FALSE(menubar->dispatch_shortcut(fkey(5)));
    EXPECT_FALSE(menubar->set_shortcut("nope", "F6"));
}
