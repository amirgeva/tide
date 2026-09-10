#include <gtest/gtest.h>
#include "keyboard_dialog.h"
#include "keys.h"

namespace
{
    constexpr int ENTER = 10;
    constexpr int ESC   = 27;
    constexpr int CTRL_O = 15;
    constexpr int CTRL_S = 19;
    constexpr int ALT_L = 160 + 12; // C&lear
    constexpr int ALT_R = 160 + 18; // &Reset
    constexpr int ALT_O = 160 + 15; // &OK
    constexpr int ALT_A = 160 + 1;  // &Assign

    std::vector<ShortcutCommand> sample()
    {
        return {
            {"file.new",  "File > New",  "Ctrl+N", "Ctrl+N"},
            {"file.open", "File > Open", "Ctrl+O", "Ctrl+O"},
            {"file.save", "File > Save", "Ctrl+S", "Ctrl+S"},
        };
    }

    int down_key() { return get_key("KEY_DOWN").value(); }
    int f5_key()   { return get_key("KEY_F(5)").value(); }
}

TEST(KeyboardDialogTest, EnterStartsCaptureAndEscCancelsIt)
{
    KeyboardDialog dlg(sample());
    EXPECT_FALSE(dlg.capturing());
    dlg.handle_key(ENTER);
    EXPECT_TRUE(dlg.capturing());
    dlg.handle_key(ESC);
    EXPECT_FALSE(dlg.capturing());
    EXPECT_FALSE(dlg.is_done()) << "Esc during capture must not close the dialog";
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+N");
}

TEST(KeyboardDialogTest, CapturedKeyIsAssignedToSelectedCommand)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(down_key());
    EXPECT_EQ(dlg.selected_index(), 1);
    dlg.handle_key(ENTER);
    dlg.handle_key(f5_key());
    EXPECT_FALSE(dlg.capturing());
    EXPECT_EQ(dlg.commands()[1].shortcut, "F5");
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+N");
    EXPECT_EQ(dlg.commands()[2].shortcut, "Ctrl+S");
}

TEST(KeyboardDialogTest, AssignButtonHotkeyAlsoStartsCapture)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(ALT_A);
    EXPECT_TRUE(dlg.capturing());
    dlg.handle_key(CTRL_O);
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+O");
}

TEST(KeyboardDialogTest, AssigningAUsedKeyStealsItFromTheOtherCommand)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(ENTER);
    dlg.handle_key(CTRL_O); // Ctrl+O currently belongs to file.open
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+O");
    EXPECT_EQ(dlg.commands()[1].shortcut, "");
}

TEST(KeyboardDialogTest, NonBindableKeysAreRejectedAndCaptureContinues)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(ENTER);
    for (int k : {int('a'), int('1'), 9, ENTER, 8, get_key("KEY_UP").value()})
    {
        dlg.handle_key(k);
        EXPECT_TRUE(dlg.capturing()) << k;
        EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+N") << k;
    }
    dlg.handle_key(CTRL_S);
    EXPECT_FALSE(dlg.capturing());
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+S");
    EXPECT_EQ(dlg.commands()[2].shortcut, "");
}

TEST(KeyboardDialogTest, ClearAndResetOperateOnSelectedCommand)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(ALT_L);
    EXPECT_EQ(dlg.commands()[0].shortcut, "");
    dlg.handle_key(ALT_R);
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+N");

    // Reset steals the default back if another command has taken it.
    dlg.handle_key(down_key());
    dlg.handle_key(ENTER);
    dlg.handle_key(14); // Ctrl+N -> file.open, clearing file.new
    EXPECT_EQ(dlg.commands()[1].shortcut, "Ctrl+N");
    EXPECT_EQ(dlg.commands()[0].shortcut, "");
    dlg.handle_key(get_key("KEY_UP").value());
    dlg.handle_key(ALT_R);
    EXPECT_EQ(dlg.commands()[0].shortcut, "Ctrl+N");
    EXPECT_EQ(dlg.commands()[1].shortcut, "");
}

TEST(KeyboardDialogTest, ButtonsReturnFocusToTheListSoArrowsKeepNavigatingRows)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(ALT_L);        // Clear via hotkey
    dlg.handle_key(down_key());   // must move the list selection, not the focus
    EXPECT_EQ(dlg.selected_index(), 1);
    dlg.handle_key(ALT_R);
    dlg.handle_key(down_key());
    EXPECT_EQ(dlg.selected_index(), 2);
    dlg.handle_key(ENTER);        // ...and Enter still starts capture, not OK
    EXPECT_TRUE(dlg.capturing());
    EXPECT_FALSE(dlg.is_done());
}

TEST(KeyboardDialogTest, OkAndCancelCloseWithExpectedResults)
{
    KeyboardDialog ok(sample());
    ok.handle_key(ENTER);
    ok.handle_key(f5_key());
    ok.handle_key(ALT_O);
    EXPECT_TRUE(ok.is_done());
    EXPECT_EQ(ok.result(), KeyboardDialog::RESULT_OK);
    EXPECT_EQ(ok.commands()[0].shortcut, "F5");

    KeyboardDialog cancel(sample());
    cancel.handle_key(ESC);
    EXPECT_TRUE(cancel.is_done());
    EXPECT_EQ(cancel.result(), Dialog::RESULT_CANCEL);
}

TEST(KeyboardDialogTest, MouseIsSwallowedWhileCapturing)
{
    KeyboardDialog dlg(sample());
    dlg.handle_key(ENTER);
    MouseEvent e{};
    e.type = MouseEvent::PRESS;
    e.button = 1;
    e.x = -100; e.y = -100;
    EXPECT_TRUE(dlg.handle_mouse(e));
    EXPECT_TRUE(dlg.capturing());
    EXPECT_FALSE(dlg.is_done());
}

TEST(KeyboardDialogTest, EmptyCommandListIsHarmless)
{
    KeyboardDialog dlg({});
    dlg.handle_key(ENTER);
    EXPECT_FALSE(dlg.capturing());
    dlg.handle_key(ALT_L);
    dlg.handle_key(ALT_R);
    EXPECT_TRUE(dlg.commands().empty());
    dlg.handle_key(ALT_O);
    EXPECT_TRUE(dlg.is_done());
}
