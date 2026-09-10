#include <gtest/gtest.h>
#include "dialog.h"
#include "winmgr.h"

TEST(WindowManagerTest, PopModalReleasesDiscardedDialog)
{
    for (bool done : {false, true})
    {
        WindowManager manager;
        int callback_calls = 0;
        std::weak_ptr<Dialog> weak;
        {
            auto dlg = std::make_shared<Dialog>(Rect{0, 0, 10, 5}, "Test");
            weak = dlg;
            dlg->set_on_done([dlg, &callback_calls](int) { ++callback_calls; });
            if (done) dlg->close(Dialog::RESULT_CANCEL);
            manager.push_modal(dlg);
        }

        manager.pop_modal();

        EXPECT_TRUE(weak.expired()) << "done=" << done;
        EXPECT_FALSE(manager.top_modal());
        EXPECT_EQ(callback_calls, 0);
        manager.pop_modal();
    }
}

TEST(WindowManagerTest, SetModalDrawableReleasesDiscardedStackAndCaptures)
{
    WindowManager manager;
    int callback_calls = 0;
    std::weak_ptr<Dialog> lower_weak, upper_weak;
    std::weak_ptr<int> captured_weak;
    {
        auto lower = std::make_shared<Dialog>(Rect{0, 0, 10, 5}, "Lower");
        auto upper = std::make_shared<Dialog>(Rect{0, 0, 10, 5}, "Upper");
        auto captured = std::make_shared<int>(42);
        lower_weak = lower;
        upper_weak = upper;
        captured_weak = captured;
        lower->set_on_done([lower, captured, &callback_calls](int) { ++callback_calls; });
        upper->set_on_done([upper, &callback_calls](int) { ++callback_calls; });
        manager.push_modal(lower);
        manager.push_modal(upper);
    }
    auto replacement = std::make_shared<Dialog>(Rect{0, 0, 10, 5}, "Replacement");
    replacement->set_on_done([&callback_calls](int) { ++callback_calls; });

    manager.set_modal_drawable(replacement);

    EXPECT_TRUE(lower_weak.expired());
    EXPECT_TRUE(upper_weak.expired());
    EXPECT_TRUE(captured_weak.expired());
    EXPECT_EQ(manager.top_modal(), replacement);
    EXPECT_EQ(callback_calls, 0);
    EXPECT_TRUE(replacement->take_on_done());
    std::weak_ptr<Dialog> replacement_weak = replacement;
    replacement->set_on_done([replacement](int) {});
    replacement.reset();
    manager.set_modal_drawable(nullptr);
    EXPECT_TRUE(replacement_weak.expired());
    EXPECT_FALSE(manager.top_modal());
}

TEST(WindowManagerTest, TakenCompletionCallbackSurvivesPopModal)
{
    WindowManager manager;
    int result = -1;
    auto dlg = std::make_shared<Dialog>(Rect{0, 0, 10, 5}, "Test");
    std::weak_ptr<Dialog> weak = dlg;
    dlg->set_on_done([dlg, &result](int r) { result = r; });
    manager.push_modal(dlg);
    dlg->close(7);
    const int dialog_result = dlg->result();
    auto cb = dlg->take_on_done();
    dlg.reset();

    manager.pop_modal();

    ASSERT_TRUE(cb);
    EXPECT_FALSE(weak.expired());
    EXPECT_EQ(result, -1);
    cb(dialog_result);
    EXPECT_EQ(result, 7);
    cb = nullptr;
    EXPECT_TRUE(weak.expired());
    EXPECT_FALSE(manager.top_modal());
}

TEST(WindowManagerTest, ActivateNextWindowCyclesPanesInLayoutOrder)
{
    WindowManager manager;
    auto editor = manager.find_window("Editor");
    auto output = manager.find_window("Output");
    ASSERT_TRUE(editor && output);
    EXPECT_EQ(manager.get_active_window(), editor) << "Editor is active on startup";

    EXPECT_EQ(manager.activate_next_window(), output);
    EXPECT_EQ(manager.activate_next_window(), editor) << "wraps around";
    EXPECT_EQ(manager.activate_next_window(-1), output) << "backwards wraps too";

    // A left pane is inserted first in layout order: Project -> Editor -> Output.
    auto project = std::make_shared<Window>("Project", Rect{0, 0, 0, 0});
    manager.add_left_pane(project, 25);
    manager.set_active_window(editor);
    EXPECT_EQ(manager.activate_next_window(), output);
    EXPECT_EQ(manager.activate_next_window(), project);
    EXPECT_EQ(manager.activate_next_window(), editor);
    EXPECT_EQ(manager.get_active_window(), editor);

    // An active window that is not part of the layout falls back to the first pane.
    manager.set_active_window(std::make_shared<Window>("Detached", Rect{0, 0, 0, 0}));
    EXPECT_EQ(manager.activate_next_window(), project);
}
