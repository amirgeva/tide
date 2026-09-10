#include <gtest/gtest.h>
#include "input_dialog.h"
#include "keys.h"
#include "palette_dialog.h"

namespace
{
    constexpr int ESC = 27;
    constexpr int ENTER = 10;
    constexpr int ALT_I = 160 + 9;
    constexpr int ALT_N = 160 + 14;
    constexpr int ALT_R = 160 + 18;
    constexpr int ALT_O = 160 + 15;

    int key(const char* name) { return get_key(name).value(); }
    const PaletteSlot& slot(const PaletteDialog& d, int i) { return d.config().palette[size_t(i)]; }
}

TEST(PaletteDialogTest, StartsOnSlotZeroWithDefaults)
{
    PaletteDialog dlg(default_config());
    EXPECT_EQ(dlg.selected_slot(), 0);
    EXPECT_EQ(slot(dlg, 0).name, "black");
    EXPECT_EQ(slot(dlg, 0).index, 0);
}

TEST(PaletteDialogTest, ArrowsStepTheIndexAndWrapAround)
{
    PaletteDialog dlg(default_config());
    dlg.handle_key(key("KEY_RIGHT"));
    EXPECT_EQ(slot(dlg, 0).index, 1);
    dlg.handle_key(key("KEY_SRIGHT"));
    EXPECT_EQ(slot(dlg, 0).index, 17);
    dlg.handle_key(key("KEY_SLEFT"));
    dlg.handle_key(key("KEY_LEFT"));
    dlg.handle_key(key("KEY_LEFT"));
    EXPECT_EQ(slot(dlg, 0).index, 255) << "wraps below 0";
    dlg.handle_key(key("KEY_RIGHT"));
    EXPECT_EQ(slot(dlg, 0).index, 0) << "wraps above 255";
    EXPECT_EQ(slot(dlg, 1).index, 1) << "other slots untouched";
}

TEST(PaletteDialogTest, UpDownHomeEndSelectSlots)
{
    PaletteDialog dlg(default_config());
    dlg.handle_key(key("KEY_DOWN"));
    dlg.handle_key(key("KEY_DOWN"));
    EXPECT_EQ(dlg.selected_slot(), 2);
    dlg.handle_key(key("KEY_RIGHT"));
    EXPECT_EQ(slot(dlg, 2).index, 3);
    dlg.handle_key(key("KEY_END"));
    EXPECT_EQ(dlg.selected_slot(), 15);
    dlg.handle_key(key("KEY_DOWN"));
    EXPECT_EQ(dlg.selected_slot(), 15) << "clamped at the last slot";
    dlg.handle_key(key("KEY_HOME"));
    EXPECT_EQ(dlg.selected_slot(), 0);
    dlg.handle_key(key("KEY_UP"));
    EXPECT_EQ(dlg.selected_slot(), 0);
}

TEST(PaletteDialogTest, TypedIndexIsValidated)
{
    PaletteDialog dlg(default_config());
    EXPECT_TRUE(dlg.apply_index_text("208"));
    EXPECT_EQ(slot(dlg, 0).index, 208);
    EXPECT_TRUE(dlg.apply_index_text(" 7 "));
    EXPECT_EQ(slot(dlg, 0).index, 7);
    for (const char* bad : {"", "256", "-1", "abc", "1.5"})
    {
        EXPECT_FALSE(dlg.apply_index_text(bad)) << bad;
        EXPECT_EQ(slot(dlg, 0).index, 7) << bad;
    }
}

TEST(PaletteDialogTest, RenameEnforcesUniquenessAndFormat)
{
    PaletteDialog dlg(default_config());
    dlg.handle_key(key("KEY_DOWN")); // slot 1 = red
    EXPECT_TRUE(dlg.apply_rename_text("crimson"));
    EXPECT_EQ(slot(dlg, 1).name, "crimson");
    EXPECT_FALSE(dlg.apply_rename_text("green")) << "taken by slot 2";
    EXPECT_FALSE(dlg.apply_rename_text("Green")) << "case-insensitive clash";
    EXPECT_FALSE(dlg.apply_rename_text("has space"));
    EXPECT_FALSE(dlg.apply_rename_text(""));
    EXPECT_TRUE(dlg.apply_rename_text("crimson")) << "re-applying the current name is fine";
    EXPECT_EQ(slot(dlg, 1).name, "crimson");
}

TEST(PaletteDialogTest, ResetRestoresDefaultIndexAndNameWhenFree)
{
    PaletteDialog dlg(default_config());
    dlg.handle_key(key("KEY_DOWN"));
    dlg.apply_index_text("196");
    dlg.apply_rename_text("crimson");
    dlg.handle_key(ALT_R);
    EXPECT_EQ(slot(dlg, 1).index, 1);
    EXPECT_EQ(slot(dlg, 1).name, "red");

    // If another slot has since taken "red", Reset keeps the current name.
    dlg.apply_rename_text("crimson");
    dlg.handle_key(key("KEY_DOWN"));
    dlg.apply_rename_text("red");
    dlg.handle_key(key("KEY_UP"));
    dlg.handle_key(ALT_R);
    EXPECT_EQ(slot(dlg, 1).name, "crimson");
    EXPECT_EQ(slot(dlg, 2).name, "red");
}

TEST(PaletteDialogTest, EnterAndIndexButtonOpenAPromptThatAppliesOnOk)
{
    PaletteDialog dlg(default_config());
    DrawablePtr pushed;
    dlg.set_request_modal([&pushed](DrawablePtr d) { pushed = d; });

    dlg.handle_key(ENTER);
    auto prompt = std::dynamic_pointer_cast<InputDialog>(pushed);
    ASSERT_TRUE(prompt);
    EXPECT_EQ(prompt->text(), "0") << "prefilled with the current index";
    // Simulate the user typing a value and pressing OK, then the window
    // manager settling the modal (take_on_done + invoke).
    for (char c : std::string("\x7f" "33")) prompt->handle_key(c);
    prompt->close(InputDialog::RESULT_OK);
    auto cb = prompt->take_on_done();
    ASSERT_TRUE(cb);
    cb(prompt->result());
    EXPECT_EQ(slot(dlg, 0).index, 33);

    pushed.reset();
    dlg.handle_key(ALT_I);
    EXPECT_TRUE(std::dynamic_pointer_cast<InputDialog>(pushed));
    pushed.reset();
    dlg.handle_key(ALT_N);
    prompt = std::dynamic_pointer_cast<InputDialog>(pushed);
    ASSERT_TRUE(prompt);
    EXPECT_EQ(prompt->text(), "black");
}

TEST(PaletteDialogTest, WithoutRequestModalPromptsAreNoOps)
{
    PaletteDialog dlg(default_config());
    dlg.handle_key(ENTER);
    dlg.handle_key(ALT_N);
    EXPECT_FALSE(dlg.is_done());
    EXPECT_EQ(slot(dlg, 0).index, 0);
    EXPECT_EQ(slot(dlg, 0).name, "black");
}

TEST(PaletteDialogTest, OkAndCancelCloseWithExpectedResults)
{
    PaletteDialog ok(default_config());
    ok.handle_key(key("KEY_RIGHT"));
    ok.handle_key(ALT_O);
    EXPECT_TRUE(ok.is_done());
    EXPECT_EQ(ok.result(), PaletteDialog::RESULT_OK);
    EXPECT_EQ(ok.config().palette[0].index, 1);

    PaletteDialog cancel(default_config());
    cancel.handle_key(ESC);
    EXPECT_TRUE(cancel.is_done());
    EXPECT_EQ(cancel.result(), Dialog::RESULT_CANCEL);
}
