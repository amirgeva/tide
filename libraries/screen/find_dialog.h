#pragma once

#include "dialog.h"

struct FindOptions
{
	bool case_sensitive{true};
	bool whole_word{false};
	bool regex{false};
};

class FindDialog : public Dialog
{
	std::shared_ptr<InputField> m_Input;
	std::shared_ptr<Checkbox>   m_CbCase;
	std::shared_ptr<Checkbox>   m_CbWord;
	std::shared_ptr<Checkbox>   m_CbRegex;
public:
	enum Result { RESULT_OK = 1 };

	FindDialog(const xstring& initial_term, const FindOptions& initial_opts);

	xstring     term() const { return m_Input ? m_Input->text() : xstring(); }
	FindOptions options() const;
};
