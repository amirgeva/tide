#pragma once

#include "dialog.h"

class InputDialog : public Dialog
{
	std::shared_ptr<InputField> m_Input;
public:
	enum Result { RESULT_OK = 1 };

	InputDialog(const xstring& title, const xstring& prompt,
		const xstring& initial = xstring());

	xstring text() const { return m_Input ? m_Input->text() : xstring(); }
};
