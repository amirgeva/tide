#pragma once

#include <filesystem>
#include <string>

#include "dialog.h"

class FileDialog : public Dialog
{
public:
	enum Mode { OPEN, SAVE };
	enum Result { RESULT_OK = 1 };

	FileDialog(const xstring& title,
		Mode mode,
		const std::filesystem::path& start_dir = std::filesystem::path(),
		const std::string& mask = "*");

	std::filesystem::path selected_path() const { return m_SelectedPath; }

	// Hook used by the dialog to push secondary modals (e.g. an overwrite
	// confirmation MessageBox) without losing the FileDialog itself.
	void set_request_modal(std::function<void(DrawablePtr)> cb)
	{ m_RequestModal = std::move(cb); }

private:
	std::shared_ptr<InputField>          m_PathInput;
	std::shared_ptr<ListBox>             m_FileList;
	std::shared_ptr<Label>               m_StatusLabel;
	std::shared_ptr<Label>               m_InfoLabel;
	std::filesystem::path                m_CurrentDir;
	std::string                          m_Mask;
	std::filesystem::path                m_SelectedPath;
	Mode                                 m_Mode;
	std::function<void(DrawablePtr)>     m_RequestModal;

	void refresh_listing();
	void update_input_text();
	void update_info_for(int idx);
	void on_open_pressed();
	void activate_listitem(int idx);
	void attempt_select(const std::filesystem::path& target);
};
