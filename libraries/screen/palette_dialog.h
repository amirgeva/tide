#pragma once

#include <functional>

#include "config.h"
#include "dialog.h"

// Settings > Palette: the 16 named colours every "colors" entry refers to.
// Each row shows the slot's name, its xterm-256 index and a swatch in the
// real colour. Left/Right step the index by 1, Shift+Left/Right by 16 (one
// row of the standard 16x16 chart); Enter / the Index button prompt for a
// number; Rename prompts for a new unique name; Reset restores the built-in
// slot. Changes preview live; the caller restores the previous palette if
// the dialog closes with anything other than RESULT_OK.
class PaletteDialog : public Dialog
{
	class SlotList;

	Config                            m_Config;
	std::shared_ptr<SlotList>         m_List;
	std::shared_ptr<Label>            m_Status;
	std::function<void(DrawablePtr)>  m_RequestModal;

	int  current() const;
	void refresh();
	void set_status(const xstring& text);
	void step_index(int delta);
	void set_index(int index);
	void prompt_index();
	void prompt_rename();
	void reset_current();

public:
	enum Result { RESULT_OK = 1 };

	explicit PaletteDialog(const Config& initial);

	// Hook used to push the Index / Rename prompts on top of this dialog.
	// Without it those two actions are unavailable (arrows still work).
	void set_request_modal(std::function<void(DrawablePtr)> cb) { m_RequestModal = std::move(cb); }

	const Config& config() const { return m_Config; }
	int selected_slot() const { return current(); }

	// Apply a typed value as the Index / Rename prompts would; exposed so the
	// flows can be exercised without a modal stack. Return false on rejection.
	bool apply_index_text(const xstring& text);
	bool apply_rename_text(const xstring& text);

	void handle_key(int key) override;
};
