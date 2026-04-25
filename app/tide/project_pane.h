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

private:
	void build_tree();
	void rebuild_visible();
	void scroll_to_selection();
	void activate(int idx);

	WindowPtr                                            m_Window;
	CMakeProjectPtr                                      m_Project;
	std::shared_ptr<TreeNode>                            m_Root; // hidden virtual root
	std::vector<VisibleEntry>                            m_Visible;
	int                                                  m_SelectedIndex{0};
	int                                                  m_ScrollOffset{0};
	std::string                                          m_ActiveTarget;
	std::function<void(const std::filesystem::path&)>    m_OnOpenFile;
};
