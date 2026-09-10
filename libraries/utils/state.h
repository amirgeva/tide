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

	// One editor tab as remembered between sessions: the file plus where the
	// user was in it. Positions are logical (line / character index) and are
	// clamped by the editor on restore, so a file edited outside tide still
	// reopens sensibly.
	struct OpenFile
	{
		std::filesystem::path path;
		int cursor_x{0};
		int cursor_y{0};
		int scroll_x{0};
		int scroll_y{0};
	};

	struct Session
	{
		std::vector<OpenFile> files;
		int active{-1}; // index into files of the tab that had focus; -1 = unknown
	};

	// Reads either the current format (array of objects) or the legacy one
	// (array of path strings, all positions zero).
	Session get_session();
	void set_session(const Session& s);

	// Convenience wrappers kept for callers that only care about the paths.
	std::vector<std::filesystem::path> get_open_files();
	void set_open_files(const std::vector<std::filesystem::path>& files);
}
