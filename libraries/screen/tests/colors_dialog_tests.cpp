#include <gtest/gtest.h>
#include "colors_dialog.h"
#include "keys.h"

namespace
{
    constexpr int ESC = 27;
    constexpr int ALT_F = 160 + 6;
    constexpr int ALT_B = 160 + 2;
    constexpr int ALT_R = 160 + 18;
    constexpr int ALT_O = 160 + 15;
    constexpr int TAB = 9;

    int key(const char* name) { return get_key(name).value(); }

    // The first row is "text" (yellow on blue in the defaults).
    const ColorPair& text_pair(const ColorsDialog& d) { return d.config().text; }
}

TEST(ColorsDialogTest, ListsEveryConfigurablePairAndStartsOnTheFirst)
{
    ColorsDialog dlg(default_config());
    EXPECT_EQ(dlg.selected_index(), 0);
    EXPECT_STREQ(color_entries()[0].key, "text");
    EXPECT_EQ(color_entries().size(), 21u);
    EXPECT_EQ(text_pair(dlg).fg, 3); // yellow
    EXPECT_EQ(text_pair(dlg).bg, 4); // blue
}

TEST(ColorsDialogTest, ArrowsCycleForegroundAndShiftArrowsCycleBackground)
{
    ColorsDialog dlg(default_config());
    dlg.handle_key(key("KEY_RIGHT"));
    EXPECT_EQ(text_pair(dlg).fg, 4);
    dlg.handle_key(key("KEY_LEFT"));
    dlg.handle_key(key("KEY_LEFT"));
    EXPECT_EQ(text_pair(dlg).fg, 2);
    EXPECT_EQ(text_pair(dlg).bg, 4) << "foreground edits must not touch the background";

    dlg.handle_key(key("KEY_SRIGHT"));
    EXPECT_EQ(text_pair(dlg).bg, 5);
    dlg.handle_key(key("KEY_SLEFT"));
    dlg.handle_key(key("KEY_SLEFT"));
    EXPECT_EQ(text_pair(dlg).bg, 3);
    EXPECT_EQ(text_pair(dlg).fg, 2);
}

TEST(ColorsDialogTest, CyclingWrapsAroundTheSixteenPaletteSlots)
{
    Config cfg = default_config();
    cfg.text = {15, 0};
    ColorsDialog dlg(cfg);
    dlg.handle_key(key("KEY_RIGHT"));
    EXPECT_EQ(text_pair(dlg).fg, 0);
    dlg.handle_key(key("KEY_SLEFT"));
    EXPECT_EQ(text_pair(dlg).bg, 15);
}

TEST(ColorsDialogTest, ButtonsEditTheSelectedRowAndKeepTheListFocused)
{
    ColorsDialog dlg(default_config());
    dlg.handle_key(key("KEY_DOWN"));         // row 1 = selection (white on cyan)
    EXPECT_EQ(dlg.selected_index(), 1);
    dlg.handle_key(ALT_F);
    EXPECT_EQ(dlg.config().selection.fg, 8); // white -> bright_black
    dlg.handle_key(ALT_B);
    EXPECT_EQ(dlg.config().selection.bg, 7);
    EXPECT_EQ(text_pair(dlg).fg, 3) << "other rows untouched";

    // Focus stays on the list, so arrows keep editing / navigating rows.
    dlg.handle_key(key("KEY_RIGHT"));
    EXPECT_EQ(dlg.config().selection.fg, 9);
    dlg.handle_key(ALT_R);
    EXPECT_EQ(dlg.config().selection.fg, 7);
    EXPECT_EQ(dlg.config().selection.bg, 6);
    dlg.handle_key(key("KEY_DOWN"));
    EXPECT_EQ(dlg.selected_index(), 2);
}

TEST(ColorsDialogTest, ArrowsMoveFocusOnceTheListIsNotFocused)
{
    ColorsDialog dlg(default_config());
    dlg.handle_key(TAB);                      // list -> Fg button
    dlg.handle_key(key("KEY_RIGHT"));         // Fg -> Bg button, no colour edit
    EXPECT_EQ(text_pair(dlg).fg, 3);
    EXPECT_EQ(text_pair(dlg).bg, 4);
}

TEST(ColorsDialogTest, OkAndCancelCloseWithExpectedResults)
{
    ColorsDialog ok(default_config());
    ok.handle_key(key("KEY_RIGHT"));
    ok.handle_key(ALT_O);
    EXPECT_TRUE(ok.is_done());
    EXPECT_EQ(ok.result(), ColorsDialog::RESULT_OK);
    EXPECT_EQ(ok.config().text.fg, 4);

    ColorsDialog cancel(default_config());
    cancel.handle_key(ESC);
    EXPECT_TRUE(cancel.is_done());
    EXPECT_EQ(cancel.result(), Dialog::RESULT_CANCEL);
}
