#pragma once

#include "dialog.h"

// Generic "pick one of these strings" dialog. The selected index is exposed
// via selected_index() after the dialog closes with RESULT_OK; selected_text()
// returns the corresponding string.
class SelectDialog : public Dialog
{
	std::shared_ptr<ListBox> m_List;
	std::vector<xstring>     m_Items;
	int                      m_PickedIndex{-1};
	xstring                  m_PickedText;

public:
	enum Result { RESULT_OK = 1 };

	SelectDialog(const xstring& title, const xstring& prompt,
		std::vector<xstring> items, int initial_index = 0);

	int     selected_index() const { return m_PickedIndex; }
	xstring selected_text()  const { return m_PickedText; }
};
