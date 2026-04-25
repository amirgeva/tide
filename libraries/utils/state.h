#pragma once

#include <filesystem>
#include <vector>

// Small persistent UI state stored in ~/.config/tide/state.json. Distinct
// from config.json so user-edited preferences are never overwritten by
// transient state changes.
namespace ui_state
{
	std::filesystem::path get_last_dialog_dir();
	void set_last_dialog_dir(const std::filesystem::path& p);

	std::vector<std::filesystem::path> get_open_files();
	void set_open_files(const std::vector<std::filesystem::path>& files);
}
