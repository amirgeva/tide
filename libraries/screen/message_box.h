#pragma once

#include "dialog.h"

class MessageBox : public Dialog
{
public:
	enum Type { OK, YES_NO, YES_NO_CANCEL };

	enum Result
	{
		RESULT_OK     = 1,
		RESULT_YES    = 1,
		RESULT_NO     = 2
		// RESULT_CANCEL inherited from Dialog (= 0)
	};

	// Constructs the dialog centered on the current screen.
	MessageBox(const xstring& title, const xstring& message, Type type);
};
