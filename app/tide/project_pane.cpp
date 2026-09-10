#include "project_pane.h"

#include <algorithm>
#include <system_error>

#include "config.h"
#include "keys.h"
#include "type_ahead.h"

namespace fs = std::filesystem;

namespace
{
	// Helpers for the tree-line glyphs.
	const std::wstring kBranchLast = L"└── ";
	const std::wstring kBranch     = L"├── ";
	const std::wstring kPipe       = L"│   ";
	const std::wstring kBlank      = L"    ";
	const std::wstring kCollapsed  = L"[+] ";
	const std::wstring kExpanded   = L"[-] ";
	const std::wstring kFileLead   = L"    "; // align files with collapsibles' "[+/-] "

	std::shared_ptr<ProjectPane::TreeNode> find_or_create_dir(
		ProjectPane::TreeNode* parent, const std::string& name,
		const fs::path& full)
	{
		for (auto& c : parent->children)
			if (c->kind == ProjectPane::TreeNode::DIRECTORY && c->name == name)
				return c;
		auto n = std::make_shared<ProjectPane::TreeNode>();
		n->kind      = ProjectPane::TreeNode::DIRECTORY;
		n->name      = name;
		n->full_path = full;
		parent->children.push_back(n);
		return n;
	}

	int kind_order(ProjectPane::TreeNode::Kind k)
	{
		switch (k)
		{
			case ProjectPane::TreeNode::DIRECTORY: return 0;
			case ProjectPane::TreeNode::TARGET:    return 1;
			case ProjectPane::TreeNode::FILE:      return 2;
		}
		return 3;
	}

	void sort_recursive(ProjectPane::TreeNode* node)
	{
		std::sort(node->children.begin(), node->children.end(),
			[](const auto& a, const auto& b) {
				int ka = kind_order(a->kind);
				int kb = kind_order(b->kind);
				if (ka != kb) return ka < kb;
				return a->name < b->name;
			});
		for (auto& c : node->children) sort_recursive(c.get());
	}
}

ProjectPane::ProjectPane(const WindowPtr& window, CMakeProjectPtr project)
	: m_Window(window)
	, m_Project(std::move(project))
{
	if (m_Project)
		m_ActiveTarget = CMakeProject::load_saved_active_target(m_Project->root());
	build_tree();
	rebuild_visible();
}

void ProjectPane::set_active_target(const std::string& name)
{
	m_ActiveTarget = name;
	if (m_Project)
		CMakeProject::save_active_target(m_Project->root(), name);
}

void ProjectPane::build_tree()
{
	m_Root = std::make_shared<TreeNode>();
	m_Root->kind = TreeNode::DIRECTORY;
	m_Root->full_path = m_Project ? m_Project->root() : fs::path();

	if (!m_Project) return;

	for (const auto& target : m_Project->targets())
	{
		// Walk the source_dir chain (relative to root), creating dir nodes.
		TreeNode* cur = m_Root.get();
		fs::path acc = m_Root->full_path;
		if (!target.source_dir.empty())
		{
			for (const auto& part : target.source_dir)
			{
				const std::string s = part.string();
				if (s.empty() || s == ".") continue;
				acc /= s;
				cur = find_or_create_dir(cur, s, acc).get();
			}
		}
		auto target_node = std::make_shared<TreeNode>();
		target_node->kind      = TreeNode::TARGET;
		target_node->name      = target.name;
		target_node->full_path = acc;
		for (const auto& f : target.files)
		{
			auto file_node = std::make_shared<TreeNode>();
			file_node->kind      = TreeNode::FILE;
			file_node->name      = f.filename().string();
			file_node->full_path = f;
			target_node->children.push_back(file_node);
		}
		for (const auto& h : target.headers)
		{
			auto file_node = std::make_shared<TreeNode>();
			file_node->kind      = TreeNode::FILE;
			file_node->name      = h.filename().string();
			file_node->full_path = h;
			target_node->children.push_back(file_node);
		}
		cur->children.push_back(target_node);
	}

	sort_recursive(m_Root.get());
}

void ProjectPane::rebuild_visible()
{
	m_Visible.clear();
	if (!m_Root) return;

	// Walk children of the virtual root with no prefix at depth 0.
	// is_last refers to whether the current node is the last sibling.
	std::function<void(TreeNode*, const std::wstring&, bool)> walk;
	walk = [&](TreeNode* node, const std::wstring& parent_prefix, bool is_last)
	{
		std::wstring my_prefix = parent_prefix
			+ (is_last ? kBranchLast : kBranch);
		bool collapsible = (node->kind != TreeNode::FILE && !node->children.empty());
		if (collapsible)
			my_prefix += node->collapsed ? kCollapsed : kExpanded;
		else
			my_prefix += kFileLead;

		m_Visible.push_back({node, my_prefix});

		if (node->collapsed) return;
		const std::wstring child_prefix = parent_prefix
			+ (is_last ? kBlank : kPipe);
		for (size_t i = 0; i < node->children.size(); ++i)
		{
			bool last = (i + 1 == node->children.size());
			walk(node->children[i].get(), child_prefix, last);
		}
	};

	for (size_t i = 0; i < m_Root->children.size(); ++i)
	{
		bool last = (i + 1 == m_Root->children.size());
		walk(m_Root->children[i].get(), L"", last);
	}

	if (m_SelectedIndex >= int(m_Visible.size()))
		m_SelectedIndex = std::max(0, int(m_Visible.size()) - 1);
}

void ProjectPane::scroll_to_selection()
{
	if (!m_Window) return;
	Rect area = m_Window->get_client_rect();
	// The bottom row is taken by the "Find:" status while searching.
	const int rows = area.h - (searching() ? 1 : 0);
	if (rows <= 0) return;
	if (m_SelectedIndex < m_ScrollOffset)
		m_ScrollOffset = m_SelectedIndex;
	if (m_SelectedIndex >= m_ScrollOffset + rows)
		m_ScrollOffset = m_SelectedIndex - rows + 1;
	if (m_ScrollOffset < 0) m_ScrollOffset = 0;
}

void ProjectPane::draw(ScreenBuffer& buf) const
{
	if (!m_Window) return;
	Rect area = m_Window->get_client_rect();
	if (area.w <= 0 || area.h <= 0) return;

	const std::wstring blank(size_t(area.w), L' ');

	// While a type-to-find is active the bottom row shows the search text.
	int rows = area.h;
	if (searching())
	{
		--rows;
		std::string status = "Find: " + m_Search;
		if (m_SearchFailed) status += "  (not found)";
		if (int(status.size()) > area.w) status.resize(size_t(area.w));
		status.resize(size_t(area.w), ' ');
		buf.set_text(size_t(area.y + area.h - 1), size_t(area.x), status,
			m_SearchFailed ? Color(PAIR_ACTIVE_TARGET) : Color(PAIR_DIALOG_INPUT));
	}

	for (int row = 0; row < rows; ++row)
	{
		int idx = m_ScrollOffset + row;
		const bool selected = (idx == m_SelectedIndex);

		// Default base color is the editor/text palette. Target rows get a
		// dedicated colour, the active target gets a stronger highlight, and
		// the selected row uses PAIR_SELECTION regardless of kind.
		Color base = PAIR_TEXT;
		const TreeNode* node = (idx >= 0 && idx < int(m_Visible.size()))
			? m_Visible[size_t(idx)].node : nullptr;
		if (node && node->kind == TreeNode::TARGET)
		{
			const bool is_active = (!m_ActiveTarget.empty()
				&& node->name == m_ActiveTarget);
			base = is_active ? PAIR_ACTIVE_TARGET : PAIR_TARGET;
		}
		const Color row_color = selected ? Color(PAIR_SELECTION) : base;

		buf.set_text(size_t(area.y + row), size_t(area.x), blank, row_color);
		if (!node) continue;
		const VisibleEntry& v = m_Visible[size_t(idx)];

		std::wstring line = v.prefix;
		std::string  name = v.node->name;
		if (v.node->kind == TreeNode::DIRECTORY) name += "/";
		line += utf8_to_wstring(name);
		if (int(line.size()) > area.w) line.resize(size_t(area.w));
		buf.set_text(size_t(area.y + row), size_t(area.x), line, row_color);

		// Highlight the part of the selected name that matched the search.
		// Names are ASCII-indexed by the matcher; only recolour when the
		// decoded name is the same length so columns line up.
		if (selected && m_MatchLength > 0)
		{
			const std::wstring wname = utf8_to_wstring(v.node->name);
			if (wname.size() == v.node->name.size()
				&& m_MatchOffset + m_MatchLength <= wname.size())
			{
				const int col = int(v.prefix.size() + m_MatchOffset);
				if (col < area.w)
				{
					std::wstring part = wname.substr(m_MatchOffset, m_MatchLength);
					if (col + int(part.size()) > area.w) part.resize(size_t(area.w - col));
					buf.set_text(size_t(area.y + row), size_t(area.x + col), part,
						Color(PAIR_BUTTON_FOCUSED));
				}
			}
		}
	}
}

std::string ProjectPane::selected_target_name() const
{
	if (m_SelectedIndex < 0 || m_SelectedIndex >= int(m_Visible.size())) return {};
	const TreeNode* n = m_Visible[size_t(m_SelectedIndex)].node;
	if (!n || n->kind != TreeNode::TARGET) return {};
	return n->name;
}

bool ProjectPane::search_from(int start)
{
	std::vector<std::string> names;
	names.reserve(m_Visible.size());
	for (const auto& v : m_Visible)
		names.push_back(v.node ? v.node->name : std::string());
	const TypeAheadMatch m = type_ahead::find(names, m_Search, start);
	m_SearchFailed = !m.found();
	if (!m.found())
	{
		m_MatchLength = 0;
		return false;
	}
	m_SelectedIndex = m.index;
	m_MatchOffset   = m.offset;
	m_MatchLength   = m_Search.size();
	scroll_to_selection();
	return true;
}

bool ProjectPane::find_next()
{
	if (m_Search.empty() || m_Visible.empty()) return false;
	return search_from(m_SelectedIndex + 1);
}

void ProjectPane::clear_search()
{
	m_Search.clear();
	m_SearchFailed = false;
	m_MatchLength  = 0;
}

void ProjectPane::activate(int idx)
{
	if (idx < 0 || idx >= int(m_Visible.size())) return;
	TreeNode* node = m_Visible[size_t(idx)].node;
	if (!node) return;
	if (node->kind == TreeNode::FILE)
	{
		if (m_OnOpenFile) m_OnOpenFile(node->full_path);
		return;
	}
	// DIRECTORY or TARGET: toggle collapse.
	if (!node->children.empty())
	{
		node->collapsed = !node->collapsed;
		rebuild_visible();
		scroll_to_selection();
	}
}

void ProjectPane::handle_key(int key)
{
	static const Key UP_K   = get_key("KEY_UP");
	static const Key DOWN_K = get_key("KEY_DOWN");
	static const Key PG_UP  = get_key("KEY_PPAGE");
	static const Key PG_DN  = get_key("KEY_NPAGE");
	static const Key HOME_K = get_key("KEY_HOME");
	static const Key END_K  = get_key("KEY_END");
	static const Key LEFT_K = get_key("KEY_LEFT");
	static const Key RIGHT_K= get_key("KEY_RIGHT");
	static const Key BKSP_K = get_key("KEY_BACKSPACE");
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;
	constexpr int ESC      = 27;

	if (m_Visible.empty()) return;
	const int last = int(m_Visible.size()) - 1;

	// Type-to-find: printable characters (other than space, which activates)
	// extend the search string and re-run it from the current selection so
	// the selection stays put while it still matches the longer text.
	if (key > ' ' && key < 127)
	{
		m_Search.push_back(char(key));
		search_from(m_SelectedIndex);
		return;
	}
	if (key == BKSP_K.value() || key == 127 || key == 8)
	{
		if (m_Search.empty()) return;
		m_Search.pop_back();
		if (m_Search.empty()) clear_search();
		else search_from(m_SelectedIndex);
		return;
	}
	if (key == ESC)
	{
		clear_search();
		return;
	}
	// Moving the selection by hand ends the search: the next typed character
	// starts a fresh one rather than appending to the old text.
	clear_search();

	if (key == UP_K.value())
	{
		if (m_SelectedIndex > 0) --m_SelectedIndex;
	}
	else if (key == DOWN_K.value())
	{
		if (m_SelectedIndex < last) ++m_SelectedIndex;
	}
	else if (key == PG_UP.value())
	{
		Rect area = m_Window->get_client_rect();
		m_SelectedIndex = std::max(0, m_SelectedIndex - std::max(1, area.h - 1));
	}
	else if (key == PG_DN.value())
	{
		Rect area = m_Window->get_client_rect();
		m_SelectedIndex = std::min(last, m_SelectedIndex + std::max(1, area.h - 1));
	}
	else if (key == HOME_K.value()) m_SelectedIndex = 0;
	else if (key == END_K.value())  m_SelectedIndex = last;
	else if (key == LEFT_K.value())
	{
		// Collapse selected node, or jump to its parent if already collapsed/leaf.
		if (m_SelectedIndex >= 0 && m_SelectedIndex < int(m_Visible.size()))
		{
			TreeNode* node = m_Visible[size_t(m_SelectedIndex)].node;
			if (node && !node->collapsed && !node->children.empty()
				&& node->kind != TreeNode::FILE)
			{
				node->collapsed = true;
				rebuild_visible();
			}
			// Else: best-effort, no-op (no parent tracking yet).
		}
	}
	else if (key == RIGHT_K.value())
	{
		if (m_SelectedIndex >= 0 && m_SelectedIndex < int(m_Visible.size()))
		{
			TreeNode* node = m_Visible[size_t(m_SelectedIndex)].node;
			if (node && node->collapsed && !node->children.empty())
			{
				node->collapsed = false;
				rebuild_visible();
			}
		}
	}
	else if (key == ENTER_LF || key == ENTER_CR || key == ' ')
	{
		clear_search();
		activate(m_SelectedIndex);
		return;
	}
	else
	{
		return;
	}
	scroll_to_selection();
}

bool ProjectPane::handle_mouse(const MouseEvent& e)
{
	if (e.type != MouseEvent::PRESS || e.button != 1) return false;
	if (!m_Window) return false;
	Rect area = m_Window->get_client_rect();
	if (e.y < area.y || e.y >= area.y + area.h) return false;
	int row = m_ScrollOffset + (e.y - area.y);
	if (row < 0 || row >= int(m_Visible.size())) return true;
	if (row == m_SelectedIndex)
	{
		activate(row);
	}
	else
	{
		m_SelectedIndex = row;
		scroll_to_selection();
	}
	return true;
}
