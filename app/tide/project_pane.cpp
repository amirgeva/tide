#include "project_pane.h"

#include <algorithm>
#include <system_error>

#include "config.h"
#include "keys.h"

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

	std::wstring widen(const std::string& s)
	{
		std::wstring w;
		w.reserve(s.size());
		for (unsigned char c : s) w.push_back(wchar_t(c));
		return w;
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
	if (area.h <= 0) return;
	if (m_SelectedIndex < m_ScrollOffset)
		m_ScrollOffset = m_SelectedIndex;
	if (m_SelectedIndex >= m_ScrollOffset + area.h)
		m_ScrollOffset = m_SelectedIndex - area.h + 1;
	if (m_ScrollOffset < 0) m_ScrollOffset = 0;
}

void ProjectPane::draw(ScreenBuffer& buf) const
{
	if (!m_Window) return;
	Rect area = m_Window->get_client_rect();
	if (area.w <= 0 || area.h <= 0) return;

	const std::wstring blank(size_t(area.w), L' ');
	for (int row = 0; row < area.h; ++row)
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
		line += widen(name);
		if (int(line.size()) > area.w) line.resize(size_t(area.w));
		buf.set_text(size_t(area.y + row), size_t(area.x), line, row_color);
	}
}

std::string ProjectPane::selected_target_name() const
{
	if (m_SelectedIndex < 0 || m_SelectedIndex >= int(m_Visible.size())) return {};
	const TreeNode* n = m_Visible[size_t(m_SelectedIndex)].node;
	if (!n || n->kind != TreeNode::TARGET) return {};
	return n->name;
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
	constexpr int ENTER_LF = 10;
	constexpr int ENTER_CR = 13;

	if (m_Visible.empty()) return;
	const int last = int(m_Visible.size()) - 1;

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
