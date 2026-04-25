#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct ProjectTarget
{
	std::string                        name;
	// Directory that defines this target, relative to the project root
	// (derived from the build subdir each compile command runs in).
	std::filesystem::path              source_dir;
	std::vector<std::filesystem::path> files;
	// Header files this target's TUs depend on, filtered to paths under
	// the project root. Populated from the dep files cmake/ninja emit
	// next to each .o; falls back to running the compiler with -MM for
	// TUs that haven't been built yet.
	std::vector<std::filesystem::path> headers;
};

class CMakeProject
{
public:
	// True if `root/CMakeLists.txt` exists and contains a `project(...)` call.
	static bool is_cmake_project(const std::filesystem::path& root);

	// Recursively scan `root` (skipping hidden dirs) for directories
	// containing `compile_commands.json`. Depth-limited to keep startup
	// cheap on large trees.
	static std::vector<std::filesystem::path> find_build_dirs(
		const std::filesystem::path& root, int max_depth = 4);

	// Persisted last-used build dir (relative to root if it was inside it),
	// stored at `<root>/.tide-project.json`. Returns empty path if none.
	static std::filesystem::path load_saved_build_dir(
		const std::filesystem::path& root);
	static void save_build_dir(const std::filesystem::path& root,
		const std::filesystem::path& build_dir);

	// Persisted active build target name (same JSON file as the build dir).
	static std::string load_saved_active_target(const std::filesystem::path& root);
	static void save_active_target(const std::filesystem::path& root,
		const std::string& target_name);

	// Patch `root/CMakeLists.txt` to enable compile_commands.json by inserting
	// `set(CMAKE_EXPORT_COMPILE_COMMANDS ON)` after the first `project(...)`
	// line. No-op (returns true) if the line is already present.
	static bool patch_cmake_lists(const std::filesystem::path& root);

	// Build a project from `root` + `build_dir`. Parses
	// `<build_dir>/compile_commands.json` and groups files by target.
	bool load(const std::filesystem::path& root,
		const std::filesystem::path& build_dir);

	const std::filesystem::path&         root()      const { return m_Root; }
	const std::filesystem::path&         build_dir() const { return m_BuildDir; }
	const std::vector<ProjectTarget>&    targets()   const { return m_Targets; }

private:
	std::filesystem::path        m_Root;
	std::filesystem::path        m_BuildDir;
	std::vector<ProjectTarget>   m_Targets;

	// Bulk export of ninja's stored deps, keyed by .o path relative to
	// build_dir. Populated at the start of load() when the build is
	// Ninja-driven, then consulted instead of (or before) per-TU .d files.
	std::map<std::string, std::vector<std::filesystem::path>> m_NinjaDeps;
	void collect_ninja_deps();
};

using CMakeProjectPtr = std::shared_ptr<CMakeProject>;
