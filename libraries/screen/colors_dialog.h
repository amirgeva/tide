#pragma once

#include "config.h"
#include "dialog.h"

// Settings > Colors: every configurable colour pair in a list, with a live
// swatch of the selected one. Left/Right cycle the foreground, Shift+Left/
// Right (or the Bg button) cycle the background, Reset restores the built-in
// default for the selected pair. Every change is applied to the terminal
// immediately as a preview; the caller restores the original palette if the
// dialog closes with anything other than RESULT_OK.
class ColorsDialog : public Dialog
{
	class Swatch;

	Config                   m_Config;
	std::shared_ptr<ListBox> m_List;
	std::shared_ptr<Swatch>  m_Swatch;
	std::shared_ptr<Label>   m_Status;
	int                      m_DescWidth{0};

	int  current_index() const;
	ColorPair* current_pair();
	void refresh_list();
	void changed();
	void cycle_fg(int delta);
	void cycle_bg(int delta);
	void reset_current();

public:
	enum Result { RESULT_OK = 1 };

	explicit ColorsDialog(const Config& initial);

	const Config& config() const { return m_Config; }
	int selected_index() const { return current_index(); }

	void handle_key(int key) override;
};
