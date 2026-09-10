#include "cmake_project.h"

#include <algorithm>
#include <fstream>
#include <regex>
#include <sstream>
#include <system_error>
#include <unordered_map>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

namespace fs = std::filesystem;
namespace pt = boost::property_tree;

namespace
{
	// Tokenize a command-line string by whitespace. Good enough for the
	// commands cmake emits (no embedded quoting beyond what we already
	// flattened from the "arguments" array form).
	std::vector<std::string> tokenize_command(const std::string& cmd)
	{
		std::istringstream is(cmd);
		std::vector<std::string> out;
		std::string tok;
		while (is >> tok) out.push_back(tok);
		return out;
	}

	// Return the value of the -o argument, or empty if not present.
	std::string extract_o_arg(const std::string& cmd)
	{
		auto toks = tokenize_command(cmd);
		for (size_t i = 0; i < toks.size(); ++i)
		{
			if (toks[i] == "-o" && i + 1 < toks.size()) return toks[i + 1];
			if (toks[i].size() > 2 && toks[i].rfind("-o", 0) == 0)
				return toks[i].substr(2);
		}
		return {};
	}

	// Parse a Make-style dep file. Each rule looks roughly like
	// `target.o: dep1 dep2 dep3` (continued onto further lines with a
	// trailing backslash). We collapse continuations, then collect every
	// token after each rule's colon. Backslash-escaped spaces in paths
	// aren't handled — cmake quotes them via forward-slash so we don't
	// see them in practice.
	std::vector<fs::path> parse_dep_file(const fs::path& d_path)
	{
		std::vector<fs::path> out;
		std::ifstream f(d_path);
		if (!f) return out;
		std::ostringstream os; os << f.rdbuf();
		const std::string text = os.str();

		std::string acc;
		std::istringstream is(text);
		std::string line;
		auto flush = [&]() {
			if (acc.empty()) return;
			auto colon = acc.find(':');
			if (colon != std::string::npos)
			{
				std::string deps_part = acc.substr(colon + 1);
				std::istringstream ts(deps_part);
				std::string tok;
				while (ts >> tok)
				{
					if (tok == "\\") continue;
					out.push_back(fs::path(tok));
				}
			}
			acc.clear();
		};
		while (std::getline(is, line))
		{
			if (!line.empty() && line.back() == '\\')
			{
				acc.append(line.data(), line.size() - 1);
				acc.push_back(' ');
			}
			else
			{
				acc += line;
				flush();
			}
		}
		flush();
		return out;
	}

	bool path_under_root(const fs::path& p, const fs::path& root)
	{
		std::error_code ec;
		fs::path canon_p    = fs::weakly_canonical(p, ec);
		if (ec) canon_p = p;
		fs::path canon_root = fs::weakly_canonical(root, ec);
		if (ec) canon_root = root;
		auto rel = fs::relative(canon_p, canon_root, ec);
		if (ec || rel.empty()) return false;
		const std::string s = rel.string();
		return s.rfind("..", 0) != 0;
	}

	bool is_header_extension(const fs::path& p)
	{
		std::string ext = p.extension().string();
		for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
		return ext == ".h" || ext == ".hpp" || ext == ".hxx" || ext == ".hh"
			|| ext == ".inc" || ext == ".inl" || ext == ".ipp";
	}

	bool find_project_call(const std::string& contents)
	{
		// Strip line comments first (CMake uses '#' to EOL).
		std::istringstream is(contents);
		std::string line;
		while (std::getline(is, line))
		{
			auto hash = line.find('#');
			if (hash != std::string::npos) line.erase(hash);
			std::string lower;
			lower.reserve(line.size());
			for (char c : line) lower.push_back(char(std::tolower(static_cast<unsigned char>(c))));
			auto p = lower.find("project");
			if (p == std::string::npos) continue;
			// Must be followed (perhaps after spaces) by '('.
			size_t k = p + 7;
			while (k < lower.size() && std::isspace(static_cast<unsigned char>(lower[k]))) ++k;
			if (k < lower.size() && lower[k] == '(') return true;
		}
		return false;
	}

	bool path_is_hidden(const fs::path& p)
	{
		auto fn = p.filename().string();
		return !fn.empty() && fn[0] == '.';
	}

	void scan_for_build_dirs(const fs::path& dir, int depth_left,
		std::vector<fs::path>& out)
	{
		if (depth_left < 0) return;
		std::error_code ec;
		if (!fs::is_directory(dir, ec)) return;
		fs::path cc = dir / "compile_commands.json";
		if (fs::is_regular_file(cc, ec))
			out.push_back(dir);
		for (auto& entry : fs::directory_iterator(dir, ec))
		{
			if (!entry.is_directory(ec)) continue;
			if (path_is_hidden(entry.path())) continue;
			scan_for_build_dirs(entry.path(), depth_left - 1, out);
		}
	}
}

bool CMakeProject::is_cmake_project(const fs::path& root)
{
	std::error_code ec;
	fs::path cml = root / "CMakeLists.txt";
	if (!fs::is_regular_file(cml, ec)) return false;
	std::ifstream f(cml);
	if (!f) return false;
	std::ostringstream os;
	os << f.rdbuf();
	return find_project_call(os.str());
}

std::vector<fs::path> CMakeProject::find_build_dirs(const fs::path& root, int max_depth)
{
	std::vector<fs::path> out;
	scan_for_build_dirs(root, max_depth, out);
	std::sort(out.begin(), out.end());
	return out;
}

namespace
{
	fs::path project_state_path(const fs::path& root)
	{
		return root / ".tide-project.json";
	}

	pt::ptree read_state(const fs::path& root)
	{
		pt::ptree p;
		std::error_code ec;
		fs::path file = project_state_path(root);
		if (!fs::is_regular_file(file, ec)) return p;
		try { pt::read_json(file.string(), p); }
		catch (...) { p.clear(); }
		return p;
	}

	void write_state(const fs::path& root, const pt::ptree& p)
	{
		try { pt::write_json(project_state_path(root).string(), p); }
		catch (...) { /* best effort */ }
	}
}

fs::path CMakeProject::load_saved_build_dir(const fs::path& root)
{
	pt::ptree p = read_state(root);
	auto v = p.get_optional<std::string>("build_dir");
	if (!v) return {};
	fs::path bd(*v);
	if (bd.is_absolute()) return bd;
	return root / bd;
}

void CMakeProject::save_build_dir(const fs::path& root, const fs::path& build_dir)
{
	pt::ptree p = read_state(root);
	std::error_code ec;
	fs::path stored = build_dir;
	// Prefer storing relative to root for portability.
	auto rel = fs::relative(build_dir, root, ec);
	if (!ec && !rel.empty() && rel.string().find("..") == std::string::npos)
		stored = rel;
	p.put("build_dir", stored.string());
	write_state(root, p);
}

std::string CMakeProject::load_saved_active_target(const fs::path& root)
{
	pt::ptree p = read_state(root);
	auto v = p.get_optional<std::string>("active_target");
	return v ? *v : std::string();
}

void CMakeProject::save_active_target(const fs::path& root,
	const std::string& target_name)
{
	pt::ptree p = read_state(root);
	if (target_name.empty())
		p.erase("active_target");
	else
		p.put("active_target", target_name);
	write_state(root, p);
}

bool CMakeProject::patch_cmake_lists(const fs::path& root)
{
	fs::path cml = root / "CMakeLists.txt";
	std::ifstream in(cml);
	if (!in) return false;
	std::ostringstream os;
	os << in.rdbuf();
	in.close();
	std::string contents = os.str();

	if (contents.find("CMAKE_EXPORT_COMPILE_COMMANDS") != std::string::npos)
		return true; // already patched

	// Find the `project(...)` call (ignoring comments) and insert after the
	// line on which its closing parenthesis lands — the call may span
	// several lines (VERSION, LANGUAGES, ...).
	std::istringstream is(contents);
	std::string out_text;
	std::string line;
	bool inserted = false;
	bool in_project = false;
	int  depth = 0;
	while (std::getline(is, line))
	{
		out_text += line;
		out_text += "\n";
		if (inserted) continue;
		std::string stripped;
		for (char c : line)
		{
			if (c == '#') break;
			stripped.push_back(c);
		}
		std::string lower;
		for (char c : stripped) lower.push_back(char(std::tolower(static_cast<unsigned char>(c))));

		size_t scan_from = 0;
		if (!in_project)
		{
			auto p = lower.find("project");
			if (p == std::string::npos) continue;
			size_t k = p + 7;
			while (k < lower.size() && std::isspace(static_cast<unsigned char>(lower[k]))) ++k;
			if (k >= lower.size() || lower[k] != '(') continue;
			in_project = true;
			scan_from = k;
		}
		for (size_t i = scan_from; i < stripped.size(); ++i)
		{
			if (stripped[i] == '(') ++depth;
			else if (stripped[i] == ')') --depth;
		}
		if (depth <= 0)
		{
			out_text += "set(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n";
			inserted = true;
		}
	}
	if (!inserted) return false;
	std::ofstream out(cml);
	if (!out) return false;
	out << out_text;
	return true;
}

void CMakeProject::collect_ninja_deps()
{
	m_NinjaDeps.clear();
	std::error_code ec;
	if (!fs::is_regular_file(m_BuildDir / "build.ninja", ec)) return;

	std::string cmd = "ninja -C \"" + m_BuildDir.string() + "\" -t deps 2>/dev/null";
	FILE* fp = ::popen(cmd.c_str(), "r");
	if (!fp) return;

	std::string out_text;
	char buf[8192];
	while (std::fgets(buf, int(sizeof(buf)), fp))
		out_text.append(buf);
	if (::pclose(fp) != 0)
	{
		// Bad exit (no deps yet, or different ninja version) — silently
		// degrade to per-TU dep-file parsing.
		m_NinjaDeps.clear();
		return;
	}

	std::string current_o;
	std::vector<fs::path> current_deps;
	auto flush = [&]() {
		if (!current_o.empty())
			m_NinjaDeps.emplace(std::move(current_o), std::move(current_deps));
		current_o.clear();
		current_deps.clear();
	};
	std::istringstream is(out_text);
	std::string line;
	while (std::getline(is, line))
	{
		if (line.empty()) { flush(); continue; }
		if (line.front() != ' ' && line.front() != '\t')
		{
			// Header line: "<o_path>: #deps N, ..."
			flush();
			auto colon = line.find(':');
			if (colon != std::string::npos)
				current_o = line.substr(0, colon);
		}
		else
		{
			size_t i = 0;
			while (i < line.size()
				&& (line[i] == ' ' || line[i] == '\t')) ++i;
			if (i < line.size())
				current_deps.push_back(fs::path(line.substr(i)));
		}
	}
	flush();
}

bool CMakeProject::load(const fs::path& root, const fs::path& build_dir)
{
	m_Root = root;
	m_BuildDir = build_dir;
	m_Targets.clear();
	collect_ninja_deps();

	fs::path cc_path = build_dir / "compile_commands.json";
	std::error_code ec;
	if (!fs::is_regular_file(cc_path, ec)) return false;

	pt::ptree root_p;
	try { pt::read_json(cc_path.string(), root_p); }
	catch (...) { return false; }

	// compile_commands.json is a JSON array; property_tree exposes array
	// elements as anonymous (empty-key) child nodes.
	std::map<std::string, ProjectTarget> by_target;
	std::regex tgt_re(R"(CMakeFiles/([A-Za-z0-9_\-\.]+)\.dir/)");

	for (const auto& kv : root_p)
	{
		const pt::ptree& entry = kv.second;
		std::string command = entry.get<std::string>("command", "");
		if (command.empty())
		{
			// Newer cmake uses "arguments" instead of "command".
			auto args = entry.get_child_optional("arguments");
			if (args)
			{
				std::ostringstream cmd;
				for (const auto& av : *args) cmd << av.second.get_value<std::string>() << ' ';
				command = cmd.str();
			}
		}
		std::string file = entry.get<std::string>("file", "");
		if (file.empty()) continue;
		std::string entry_dir = entry.get<std::string>("directory", "");

		std::string target_name;
		std::smatch m;
		if (std::regex_search(command, m, tgt_re))
			target_name = m[1].str();
		else
			target_name = "(other)";

		fs::path file_path(file);
		auto& t = by_target[target_name];
		t.name = target_name;
		t.files.push_back(file_path);
		// Pin source_dir to the first entry's directory (relative to build_dir
		// it's the source-tree subdir that owns this target's CMakeLists).
		if (t.source_dir.empty() && !entry_dir.empty())
		{
			std::error_code rec;
			fs::path rel = fs::relative(fs::path(entry_dir), build_dir, rec);
			if (!rec) t.source_dir = rel;
		}

		// Try to enrich with header dependencies. Order:
		//   1. Bulk ninja-emitted deps already harvested into m_NinjaDeps.
		//   2. A per-TU .d file next to the .o (Ninja with retained .d, or
		//      Makefile generator's per-source dep files).
		//   3. The per-target compiler_depend.make (modern Makefile generator).
		std::string o_arg = extract_o_arg(command);
		std::vector<fs::path> deps;

		if (!m_NinjaDeps.empty() && !entry_dir.empty() && !o_arg.empty())
		{
			std::error_code rec;
			fs::path o_abs = fs::path(entry_dir) / o_arg;
			fs::path o_rel = fs::relative(o_abs, m_BuildDir, rec);
			if (!rec)
			{
				auto it = m_NinjaDeps.find(o_rel.string());
				if (it != m_NinjaDeps.end()) deps = it->second;
			}
		}
		if (deps.empty() && !entry_dir.empty() && !o_arg.empty())
		{
			fs::path o_path = fs::path(entry_dir) / o_arg;
			std::error_code dec;
			fs::path d_path = o_path; d_path += ".d";
			if (fs::is_regular_file(d_path, dec))
				deps = parse_dep_file(d_path);
			if (deps.empty())
			{
				fs::path cdm = o_path.parent_path() / "compiler_depend.make";
				if (fs::is_regular_file(cdm, dec))
					deps = parse_dep_file(cdm);
			}
		}

		for (const auto& dep : deps)
		{
			if (!is_header_extension(dep)) continue;
			fs::path abs = dep.is_absolute()
				? dep : fs::path(entry_dir) / dep;
			if (!path_under_root(abs, m_Root)) continue;
			std::error_code wec;
			fs::path canon = fs::weakly_canonical(abs, wec);
			if (wec) canon = abs;
			t.headers.push_back(canon);
		}
	}

	for (auto& kv : by_target)
	{
		std::sort(kv.second.files.begin(), kv.second.files.end());
		kv.second.files.erase(
			std::unique(kv.second.files.begin(), kv.second.files.end()),
			kv.second.files.end());
		std::sort(kv.second.headers.begin(), kv.second.headers.end());
		kv.second.headers.erase(
			std::unique(kv.second.headers.begin(), kv.second.headers.end()),
			kv.second.headers.end());
		m_Targets.push_back(std::move(kv.second));
	}
	std::sort(m_Targets.begin(), m_Targets.end(),
		[](const ProjectTarget& a, const ProjectTarget& b) {
			return a.name < b.name;
		});
	return true;
}
