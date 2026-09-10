#include "file_dialog.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <sstream>
#include <system_error>

#include "message_box.h"
#include "screen.h"
#include "state.h"

namespace fs = std::filesystem;

namespace
{
	Rect centered_rect(int w, int h)
	{
		Size screen = Screen::get_size();
		int x = std::max(0, (screen.w - w) / 2);
		int y = std::max(0, (screen.h - h) / 2);
		return Rect{x, y, w, h};
	}

	// Minimal glob matcher: '*' matches any sequence, '?' matches any single
	// character. Anything else is matched literally. Case-sensitive.
	bool glob_match(const char* pat, const char* str)
	{
		if (*pat == 0) return *str == 0;
		if (*pat == '*')
		{
			if (glob_match(pat + 1, str)) return true;
			return *str != 0 && glob_match(pat, str + 1);
		}
		if (*pat == '?') return *str != 0 && glob_match(pat + 1, str + 1);
		return *pat == *str && glob_match(pat + 1, str + 1);
	}

	bool glob_match(const std::string& pattern, const std::string& name)
	{
		return glob_match(pattern.c_str(), name.c_str());
	}

	// Split a "path/with/mask*.txt" string into (dir, mask). If the trailing
	// component contains glob chars, it's the mask; otherwise mask is "*" and
	// the whole thing is the directory (assuming it exists).
	void split_path_and_mask(const std::string& input, fs::path& dir, std::string& mask)
	{
		fs::path p(input);
		std::string last = p.filename().string();
		bool last_is_glob = last.find_first_of("*?") != std::string::npos;
		if (last_is_glob)
		{
			dir = p.parent_path();
			if (dir.empty()) dir = ".";
			mask = last;
		}
		else
		{
			std::error_code ec;
			if (fs::is_directory(p, ec))
			{
				dir = p;
				mask = "*";
			}
			else
			{
				dir = p.parent_path();
				if (dir.empty()) dir = ".";
				mask = last.empty() ? "*" : last;
			}
		}
	}
}

FileDialog::FileDialog(const xstring& title, Mode mode,
	const fs::path& start_dir, const std::string& mask)
	: Dialog(Rect{0,0,0,0}, title)
	, m_Mask(mask.empty() ? "*" : mask)
	, m_Mode(mode)
{
	// Resolve the starting directory: explicit arg wins, else last-remembered
	// directory from persistent state, else process CWD. Validate each step.
	fs::path resolved = start_dir;
	if (resolved.empty())
		resolved = ui_state::get_last_dialog_dir();
	std::error_code ec;
	if (resolved.empty() || !fs::is_directory(resolved, ec))
		resolved = fs::current_path(ec);
	// Keep the working directory absolute: parent_path() of a single relative
	// component is empty, which would make "../" a dead end.
	m_CurrentDir = fs::absolute(resolved, ec);
	if (ec) m_CurrentDir = resolved;
	Size screen = Screen::get_size();
	int dlg_w = std::min(70, std::max(40, screen.w - 4));
	int dlg_h = std::min(20, std::max(12, screen.h - 4));
	m_Rect = centered_rect(dlg_w, dlg_h);

	const int inner_x   = m_Rect.x + 2;
	const int inner_w   = m_Rect.w - 4;
	const int btn_w     = 12;
	const int btn_col   = m_Rect.x + m_Rect.w - 2 - btn_w;
	const int field_w   = btn_col - inner_x - 2;

	// Row layout (relative to m_Rect.y):
	// 0: top border
	// 1: "Name" label
	// 2: input field
	// 3: blank
	// 4: "Files" label
	// 5..(h-4): file list
	// (h-3): status label
	// (h-2): bottom border (leave clear)
	make_widget<Label>(Rect{inner_x, m_Rect.y + 1, 6, 1}, "Name");
	m_PathInput = make_widget<InputField>(
		Rect{inner_x, m_Rect.y + 2, field_w, 1}, xstring());

	make_widget<Label>(Rect{inner_x, m_Rect.y + 4, 6, 1}, "Files");

	int list_y = m_Rect.y + 5;
	int list_h = m_Rect.h - 8; // leave room for status + bottom border
	if (list_h < 3) list_h = 3;
	m_FileList = make_widget<ListBox>(
		Rect{inner_x, list_y, field_w, list_h});
	m_FileList->set_on_activate([this](int idx) { activate_listitem(idx); });
	m_FileList->set_on_select  ([this](int idx) { update_info_for(idx); });

	m_StatusLabel = make_widget<Label>(
		Rect{inner_x, m_Rect.y + m_Rect.h - 3, inner_w, 1}, xstring());
	m_InfoLabel = make_widget<Label>(
		Rect{inner_x, m_Rect.y + m_Rect.h - 2, inner_w, 1}, xstring());

	// Buttons stacked on the right. Label depends on the mode.
	const xstring primary_label = (m_Mode == SAVE) ? "&Save" : "&Open";
	auto primary_btn = make_widget<Button>(
		Rect{btn_col, m_Rect.y + 2, btn_w, 1}, primary_label,
		[this]() { on_open_pressed(); });
	(void)primary_btn;
	make_widget<Button>(
		Rect{btn_col, m_Rect.y + 5, btn_w, 1}, "&Cancel",
		[this]() { close(RESULT_CANCEL); });

	// Make Enter from a non-button widget fall back to "Open". The buttons
	// themselves consume Enter directly. Widget indices in add order:
	// 0 Name label, 1 input, 2 Files label, 3 list, 4 status, 5 info,
	// 6 Open, 7 Cancel.
	m_DefaultIndex = 6;

	update_input_text();
	refresh_listing();
}

void FileDialog::update_input_text()
{
	if (!m_PathInput) return;
	std::string s = (m_CurrentDir / m_Mask).string();
	m_PathInput->set_text(s);
}

void FileDialog::refresh_listing()
{
	std::vector<std::string> dirs;
	std::vector<std::string> files;

	std::error_code ec;
	if (fs::exists(m_CurrentDir, ec) && fs::is_directory(m_CurrentDir, ec))
	{
		for (const auto& entry : fs::directory_iterator(m_CurrentDir, ec))
		{
			std::string name = entry.path().filename().string();
			std::error_code ec2;
			if (entry.is_directory(ec2))
				dirs.push_back(name + "/");
			else if (entry.is_regular_file(ec2))
			{
				if (glob_match(m_Mask, name))
					files.push_back(name);
			}
		}
	}

	std::sort(dirs.begin(),  dirs.end());
	std::sort(files.begin(), files.end());

	std::vector<xstring> items;
	items.reserve(dirs.size() + files.size() + 1);
	items.push_back("../");
	for (auto& d : dirs)  items.push_back(d);
	for (auto& f : files) items.push_back(f);

	if (m_FileList)
		m_FileList->set_items(std::move(items));

	if (m_StatusLabel)
	{
		std::string status = m_CurrentDir.string();
		if (int(status.size()) > m_StatusLabel->get_rect().w)
			status = "..." + status.substr(status.size()
				- size_t(m_StatusLabel->get_rect().w - 3));
		m_StatusLabel->set_text(status);
	}
	update_info_for(m_FileList ? m_FileList->selected_index() : -1);

	// Remember this directory so the next dialog opens here.
	std::error_code ec_save;
	if (fs::is_directory(m_CurrentDir, ec_save))
		ui_state::set_last_dialog_dir(m_CurrentDir);
}

void FileDialog::update_info_for(int idx)
{
	if (!m_InfoLabel || !m_FileList) return;
	if (idx < 0 || idx >= int(m_FileList->items().size()))
	{
		m_InfoLabel->set_text(xstring());
		return;
	}
	const xstring& item = m_FileList->items()[size_t(idx)];

	if (item == "../")
	{
		m_InfoLabel->set_text("..  Parent directory");
		return;
	}
	if (!item.empty() && item.back() == '/')
	{
		m_InfoLabel->set_text(std::string(item) + "  Directory");
		return;
	}

	std::error_code ec;
	auto full = m_CurrentDir / std::string(item);
	if (!fs::exists(full, ec))
	{
		m_InfoLabel->set_text(xstring());
		return;
	}
	auto sz = fs::file_size(full, ec);
	auto ftime = fs::last_write_time(full, ec);
	std::ostringstream os;
	os << item << "  " << (ec ? 0 : sz) << " bytes";

	// file_clock -> system_clock is messy; use the now-difference trick to
	// get a stable human-readable timestamp without depending on C++20.
	using namespace std::chrono;
	auto sctp = time_point_cast<system_clock::duration>(
		ftime - fs::file_time_type::clock::now() + system_clock::now());
	std::time_t t = system_clock::to_time_t(sctp);
	std::tm tm{};
#if defined(_WIN32)
	localtime_s(&tm, &t);
#else
	localtime_r(&t, &tm);
#endif
	char tbuf[32];
	if (std::strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M", &tm))
		os << "   " << tbuf;

	m_InfoLabel->set_text(os.str());
}

void FileDialog::activate_listitem(int idx)
{
	if (!m_FileList) return;
	if (idx < 0 || idx >= int(m_FileList->items().size())) return;
	const xstring& item = m_FileList->items()[size_t(idx)];

	if (item == "../")
	{
		auto parent = m_CurrentDir.parent_path();
		if (!parent.empty()) m_CurrentDir = parent;
		update_input_text();
		refresh_listing();
		return;
	}
	if (!item.empty() && item.back() == '/')
	{
		std::string sub(item.begin(), item.end() - 1);
		m_CurrentDir = m_CurrentDir / sub;
		update_input_text();
		refresh_listing();
		return;
	}
	// Regular file: hand off to the mode-aware select path.
	attempt_select(m_CurrentDir / std::string(item));
}

void FileDialog::attempt_select(const fs::path& target)
{
	std::error_code ec;
	if (m_Mode == OPEN)
	{
		if (fs::is_regular_file(target, ec))
		{
			m_SelectedPath = target;
			close(RESULT_OK);
		}
		// Else: silently stay open (file doesn't exist for OPEN).
		return;
	}

	// SAVE mode.
	if (fs::exists(target, ec))
	{
		// If a "request additional modal" hook is installed, use a real
		// MessageBox; otherwise just overwrite (no UI for confirmation).
		if (m_RequestModal)
		{
			fs::path target_copy = target;
			auto confirm = std::make_shared<MessageBox>("Confirm",
				"File '" + target.filename().string() + "' exists. Overwrite?",
				MessageBox::YES_NO);
			confirm->set_on_done([this, target_copy](int r) {
				if (r == MessageBox::RESULT_YES)
				{
					m_SelectedPath = target_copy;
					close(RESULT_OK);
				}
				// On NO/Cancel: stay open, let the user pick again.
			});
			m_RequestModal(confirm);
			return;
		}
	}
	m_SelectedPath = target;
	close(RESULT_OK);
}

void FileDialog::on_open_pressed()
{
	// If the user typed something different in the path field, parse it.
	std::string typed = m_PathInput ? std::string(m_PathInput->text()) : std::string();
	std::string current_combined = (m_CurrentDir / m_Mask).string();
	if (!typed.empty() && typed != current_combined)
	{
		fs::path dir;
		std::string mask;
		split_path_and_mask(typed, dir, mask);
		bool mask_is_glob = mask.find_first_of("*?") != std::string::npos;
		std::error_code ec;
		fs::path resolved_dir = dir.is_absolute() ? dir : (m_CurrentDir / dir);
		fs::path canon = fs::weakly_canonical(resolved_dir, ec);
		if (ec) canon = resolved_dir;

		if (mask_is_glob)
		{
			// Just refresh the listing under the typed pattern.
			m_CurrentDir = canon;
			m_Mask = mask;
			update_input_text();
			refresh_listing();
			return;
		}

		fs::path candidate = canon / mask;
		if (fs::is_directory(candidate, ec))
		{
			m_CurrentDir = candidate;
			update_input_text();
			refresh_listing();
			return;
		}
		// Otherwise treat the typed input as a file target. attempt_select
		// handles OPEN's "must exist" check and SAVE's overwrite confirm.
		attempt_select(candidate);
		return;
	}

	// No new typing — operate on the currently-selected list entry.
	if (m_FileList)
		activate_listitem(m_FileList->selected_index());
}
