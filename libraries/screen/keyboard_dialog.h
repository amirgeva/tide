#pragma once

#include <vector>

#include "dialog.h"

// One rebindable IDE command as shown in the Keyboard dialog.
struct ShortcutCommand
{
	xstring id;               // stable action id, e.g. "file.open"
	xstring label;            // human-readable, e.g. "File > Open"
	xstring shortcut;         // current display string ("Ctrl+O"); empty = none
	xstring default_shortcut; // what Reset restores
};

// Settings > Keyboard: a list of commands with their shortcuts. Enter (or the
// Assign button) on a row enters capture mode; the next bindable keypress
// becomes that command's shortcut. Assigning a key already used by another
// command steals it from that command. Clear removes the binding, Reset
// restores the default. OK closes with RESULT_OK and the edited commands are
// available via commands(); Cancel / Esc discards everything.
class KeyboardDialog : public Dialog
{
	std::vector<ShortcutCommand> m_Commands;
	std::shared_ptr<ListBox>     m_List;
	std::shared_ptr<Label>       m_Status;
	int                          m_LabelWidth{0};
	bool                         m_Capturing{false};

	int  current_index() const;
	void refresh_list();
	void set_status(const xstring& text);
	void begin_capture();
	void assign_key(int key);
	void clear_current();
	void reset_current();

public:
	enum Result { RESULT_OK = 1 };

	explicit KeyboardDialog(std::vector<ShortcutCommand> commands);

	const std::vector<ShortcutCommand>& commands() const { return m_Commands; }
	bool capturing() const { return m_Capturing; }
	int  selected_index() const { return current_index(); }

	void handle_key(int key) override;
	bool handle_mouse(const MouseEvent& e) override;
};
