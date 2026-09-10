#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "cmake_project.h"
#include "screen_buffer.h"
#include "types.h"
#include "window.h"
#include "xstring.h"

class ProjectPane : public Drawable, public NamedObject
{
public:
	struct TreeNode
	{
		enum Kind { DIRECTORY, TARGET, FILE };
		Kind                                       kind{DIRECTORY};
		std::string                                name;
		std::filesystem::path                      full_path; // file abs path or dir abs path
		bool                                       collapsed{false};
		std::vector<std::shared_ptr<TreeNode>>     children;
	};

	struct VisibleEntry
	{
		TreeNode*    node{nullptr};
		std::wstring prefix; // box-drawing run that precedes the row's text
	};

	ProjectPane(const WindowPtr& window, CMakeProjectPtr project);

	void set_on_open_file(std::function<void(const std::filesystem::path&)> cb)
	{ m_OnOpenFile = std::move(cb); }

	xstring get_name() const override { return "Project"; }
	void    draw(ScreenBuffer& buf) const override;
	void    handle_key(int key) override;
	bool    handle_mouse(const MouseEvent& e) override;

	// Build-target hooks used by the Build menu.
	const std::string& active_target() const { return m_ActiveTarget; }
	void set_active_target(const std::string& name);
	// Returns the name of the TARGET node currently under the selection,
	// or empty string when the selected row isn't a target.
	std::string selected_target_name() const;
	CMakeProjectPtr project() const { return m_Project; }

	// Type-to-find. Printable keys typed into the pane accumulate a search
	// string; the selection jumps to the first visible item whose name
	// starts with it (or, failing that, contains it). Backspace edits the
	// string; Esc, Enter or any navigation key (arrows, Home/End, paging)
	// ends the search so the next keystroke starts a new one. find_next()
	// (Edit > Find Next / F3) moves to the following match, wrapping
	// around. Returns false when nothing matches.
	bool find_next();
	const std::string& search_text() const { return m_Search; }
	bool searching() const { return !m_Search.empty(); }
	void clear_search();

private:
	void build_tree();
	void rebuild_visible();
	void scroll_to_selection();
	void activate(int idx);
	// Run the search from `start` (a visible index, wrapping) and move the
	// selection to the result. Returns false when nothing matches.
	bool search_from(int start);

	WindowPtr                                            m_Window;
	CMakeProjectPtr                                      m_Project;
	std::shared_ptr<TreeNode>                            m_Root; // hidden virtual root
	std::vector<VisibleEntry>                            m_Visible;
	int                                                  m_SelectedIndex{0};
	int                                                  m_ScrollOffset{0};
	std::string                                          m_ActiveTarget;
	std::function<void(const std::filesystem::path&)>    m_OnOpenFile;
	std::string                                          m_Search;
	bool                                                 m_SearchFailed{false};
	size_t                                               m_MatchOffset{0}; // within the selected name
	size_t                                               m_MatchLength{0}; // 0 = no highlight
};
