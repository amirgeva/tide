// Minimal entry point so the project builds
#include "screen.h"
#include "winmgr.h"
#include "view.h"
#include "menu.h"
#include "keys.h"
#include "message_box.h"
#include "input_dialog.h"
#include "file_dialog.h"
#include "find_dialog.h"
#include "select_dialog.h"
#include "keyboard_dialog.h"
#include "colors_dialog.h"
#include "palette_dialog.h"
#include "config.h"
#include "state.h"
#include "cmake_project.h"
#include "project_pane.h"
#include "output_view.h"
#include "build_job.h"
#include "lsp_client.h"
#include <array>
#include <cstdio>
#include <filesystem>

const char* key_names[] = {
	"UP", "DOWN", "LEFT", "RIGHT", "PAGEUP", "PAGEDOWN", 
	"HOME", "END", "INSERT", "DELETE",
	"ENTER", "BACKSPACE", 
	"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"
};

const char* modifiers[] = {
	"", "SHIFT", "CTRL", "ALT"
};

int combinations()
{
	std::ofstream f("/tmp/combinations.txt");
	int mod_count = sizeof(modifiers)/sizeof(const char*);
	int key_count = sizeof(key_names)/sizeof(const char*);
	for(int mi=0;mi<mod_count;++mi)
	{
		for(int ki=0;ki<key_count;++ki)
		{
			Screen::goto_xy(0, 0);
			std::ostringstream os;
			if (mi>0) os << modifiers[mi] << "_";
			os << key_names[ki];
			xstring name = os.str();
			Screen::print(name.c_str());
			int key = Screen::get_key();
			xstring received_name = get_key_name(key);
			f << "Key " << name << " = get_key(\"" << received_name << "\"\n";
		}
	}
	return 0;
}

int print_keys()
{
	Screen::goto_xy(0, 0);
	Screen::print("Press keys (ESC to quit):\n");
	while (true)
	{
		int key = Screen::get_key();
		if (key == 27) // ESC key
			break;

		Screen::goto_xy(0, 2);
		std::ostringstream os;
		os << "Key code: " << key << "    0x" << std::hex << key << std::dec << " " << Screen::get_key_name(key) << "              ";
		Screen::print(os.str().c_str());
	}
	return 0;
}

using AddTabFor  = std::function<void(const std::filesystem::path&)>;
using SaveTabsFn = std::function<void()>;

// True if the given View is a fresh scratch buffer: no associated path and
// no content. Used to drop the implicit empty tab when the user opens a real
// file as their first action.
static bool is_blank_unnamed(const std::shared_ptr<View>& view)
{
	if (!view) return false;
	auto doc = view->get_document();
	if (!doc) return false;
	if (!doc->get_path().empty()) return false;
	if (doc->get_line_count() == 0) return true;
	if (doc->get_line_count() == 1 && doc->get_line(0).empty()) return true;
	return false;
}

// Names of every editor tab whose document has unsaved edits.
static std::vector<xstring> unsaved_tab_names(WindowManager& winmgr)
{
	std::vector<xstring> out;
	auto editor = winmgr.find_window("Editor");
	if (!editor) return out;
	for (size_t i = 0; i < editor->tab_count(); ++i)
	{
		auto v = std::dynamic_pointer_cast<View>(editor->tab_at(i));
		if (v && v->get_document() && v->get_document()->is_dirty())
			out.push_back(v->get_name());
	}
	return out;
}

// Save every dirty document that has a path (unnamed scratch buffers are
// skipped: they cannot be saved without a Save As and don't take part in a
// build). Returns the names of the tabs whose save failed.
static std::vector<xstring> save_all_documents(WindowManager& winmgr)
{
	std::vector<xstring> failed;
	auto editor = winmgr.find_window("Editor");
	if (!editor) return failed;
	for (size_t i = 0; i < editor->tab_count(); ++i)
	{
		auto v = std::dynamic_pointer_cast<View>(editor->tab_at(i));
		if (!v) continue;
		auto doc = v->get_document();
		if (!doc || !doc->is_dirty() || doc->get_path().empty()) continue;
		if (!doc->save())
			failed.push_back(v->get_name());
	}
	return failed;
}

MenuPtr create_sample_menubar(WindowManager& winmgr, bool& quit_flag,
	std::shared_ptr<OutputView> output_view,
	std::shared_ptr<BuildJob>& current_build,
	AddTabFor add_tab_for, SaveTabsFn save_open_tabs)
{
	auto menubar = std::make_shared<Menu>(false);

	auto show_msg = [&winmgr](const xstring& title, const xstring& body,
		MessageBox::Type type, std::function<void(int)> on_done = {})
	{
		auto box = std::make_shared<MessageBox>(title, body, type);
		if (on_done) box->set_on_done(std::move(on_done));
		winmgr.set_modal_drawable(box);
	};

	// Every rebindable command is recorded here so Settings > Keyboard can
	// list them. Shared with the Keyboard callback, which runs after this
	// function has returned.
	auto commands = std::make_shared<std::vector<ShortcutCommand>>();

	auto add_item = [commands](MenuPtr menu, const xstring& text,
		const std::string& id, const xstring& default_shortcut,
		const CallbackFunction& cb)
	{
		MenuItem mi(text, cb);
		mi.set_action_id(id);
		mi.set_shortcut(config_shortcut(id, default_shortcut));
		menu->add_item(mi);
		commands->push_back({id, menu->get_title() + " > " + mi.get_text(),
			xstring(), default_shortcut});
	};

	auto file_menu = std::make_shared<Menu>();
	file_menu->set_title("File");
	add_item(file_menu, "&New", "file.new", "Ctrl+N", [add_tab_for]() {
		add_tab_for(std::filesystem::path());
	});
	add_item(file_menu, "&Open", "file.open", "Ctrl+O",
		[&winmgr, add_tab_for, show_msg]() {
		auto dlg = std::make_shared<FileDialog>("Open a File",
			FileDialog::OPEN, std::filesystem::path(), "*");
		dlg->set_on_done([dlg, add_tab_for, show_msg](int r) {
			if (r == FileDialog::RESULT_OK)
			{
				auto sel = dlg->selected_path();
				if (std::filesystem::is_regular_file(sel))
					add_tab_for(sel);
				else
					show_msg("Error", "Not a regular file: " + sel.string(),
						MessageBox::OK);
			}
		});
		winmgr.set_modal_drawable(dlg);
	});

	auto active_view = [&winmgr]() -> std::shared_ptr<View> {
		auto editor_window = winmgr.find_window("Editor");
		if (!editor_window) return nullptr;
		return std::dynamic_pointer_cast<View>(editor_window->active_tab());
	};

	// Save As goes through the View (not just the Document) so the LSP
	// session can be re-pointed at the new path afterwards.
	auto save_as_dialog = [&winmgr, show_msg](std::shared_ptr<View> view) {
		auto doc = view ? view->get_document() : nullptr;
		auto start_dir = doc && !doc->get_path().empty()
			? doc->get_path().parent_path() : std::filesystem::path();
		auto dlg = std::make_shared<FileDialog>("Save As",
			FileDialog::SAVE, start_dir, "*");
		dlg->set_request_modal([&winmgr](DrawablePtr d) { winmgr.push_modal(d); });
		dlg->set_on_done([dlg, view, doc, show_msg](int r) {
			if (r != FileDialog::RESULT_OK || !doc) return;
			try
			{
				const auto old_path = doc->get_path();
				doc->save_as(dlg->selected_path());
				view->document_path_changed(old_path);
				show_msg("Saved", "Saved to: " + dlg->selected_path().string(),
					MessageBox::OK);
			}
			catch (const std::exception& e)
			{
				show_msg("Error", e.what(), MessageBox::OK);
			}
		});
		winmgr.set_modal_drawable(dlg);
	};

	add_item(file_menu, "&Save", "file.save", "Ctrl+S",
		[active_view, save_as_dialog, show_msg]() {
		auto view = active_view();
		auto doc = view ? view->get_document() : nullptr;
		if (!doc)
		{
			show_msg("Error", "No active document.", MessageBox::OK);
			return;
		}
		if (doc->get_path().empty())
		{
			save_as_dialog(view);
			return;
		}
		if (doc->save())
			show_msg("Saved", "Saved to: " + doc->get_path().string(),
				MessageBox::OK);
		else
			show_msg("Error", "Failed to save.", MessageBox::OK);
	});
	add_item(file_menu, "Save &as...", "file.save_as", xstring(),
		[active_view, save_as_dialog, show_msg]() {
		auto view = active_view();
		if (!view || !view->get_document())
		{
			show_msg("Error", "No active document.", MessageBox::OK);
			return;
		}
		save_as_dialog(view);
	});
	add_item(file_menu, "E&xit", "file.exit", "Ctrl+Q",
		[&winmgr, show_msg, &quit_flag]() {
		xstring body = "Quit the application?";
		auto dirty = unsaved_tab_names(winmgr);
		if (!dirty.empty())
		{
			body = "Unsaved changes in: ";
			for (size_t i = 0; i < dirty.size(); ++i)
				body += (i ? ", " : "") + dirty[i];
			body += "\nQuit anyway?";
		}
		show_msg("Confirm", body, MessageBox::YES_NO, [&quit_flag](int r) {
			if (r == MessageBox::RESULT_YES) quit_flag = true;
		});
	});
	menubar->add_item(MenuItem{"&File", file_menu});

	auto edit_menu = std::make_shared<Menu>();
	edit_menu->set_title("Edit");
	add_item(edit_menu, "&Undo", "edit.undo", "Ctrl+Z", [active_view]() {
		if (auto v = active_view()) v->undo();
	});
	add_item(edit_menu, "&Redo", "edit.redo", "Ctrl+Y", [active_view]() {
		if (auto v = active_view()) v->redo();
	});
	add_item(edit_menu, "&Find...", "edit.find", "Ctrl+F",
		[&winmgr, active_view, show_msg]() {
		auto view = active_view();
		if (!view)
		{
			show_msg("Error", "No active document.", MessageBox::OK);
			return;
		}
		auto dlg = std::make_shared<FindDialog>(
			view->last_search_term(), view->last_search_options());
		dlg->set_on_done([dlg, view, show_msg](int r) {
			if (r != FindDialog::RESULT_OK) return;
			xstring term = dlg->term();
			if (term.empty()) return;
			if (!view->find_next(term, dlg->options()))
				show_msg("Find", "Not found: " + term, MessageBox::OK);
		});
		winmgr.set_modal_drawable(dlg);
	});
	auto active_pane = [&winmgr]() -> std::shared_ptr<ProjectPane> {
		auto win = winmgr.find_window("Project");
		if (!win) return nullptr;
		return std::dynamic_pointer_cast<ProjectPane>(win->active_tab());
	};

	add_item(edit_menu, "Find &Next", "edit.find_next", "F3",
		[&winmgr, active_view, active_pane, show_msg]() {
		// With the project pane focused, F3 continues its type-to-find
		// instead of the editor's text search.
		auto project_win = winmgr.find_window("Project");
		if (project_win && winmgr.get_active_window() == project_win)
		{
			if (auto pane = active_pane(); pane && pane->searching())
				pane->find_next();
			return;
		}
		auto view = active_view();
		if (!view) return;
		const xstring& term = view->last_search_term();
		if (term.empty()) return;
		if (!view->find_next(term, view->last_search_options()))
			show_msg("Find", "Not found: " + term, MessageBox::OK);
	});
	menubar->add_item(MenuItem{"&Edit",edit_menu});

	auto build_menu = std::make_shared<Menu>();
	build_menu->set_title("Build");
	add_item(build_menu, "Set &Active Target", "build.set_active", "F4",
		[active_pane, show_msg]() {
			auto pane = active_pane();
			if (!pane) { show_msg("Build", "No project pane.", MessageBox::OK); return; }
			std::string name = pane->selected_target_name();
			if (name.empty())
			{
				show_msg("Build", "Select a target row in the project pane first.",
					MessageBox::OK);
				return;
			}
			pane->set_active_target(name);
		});
	auto launch_build = [&winmgr, active_pane, output_view, &current_build, show_msg]
		(const std::string& target_name)
	{
		if (current_build && !current_build->is_done())
		{
			show_msg("Build", "A build is already in progress.", MessageBox::OK);
			return;
		}
		auto pane = active_pane();
		if (!pane || !pane->project())
		{
			show_msg("Build", "No project loaded.", MessageBox::OK);
			return;
		}
		// The build compiles what is on disk, so flush every edited file
		// first; a file that cannot be written would silently build stale
		// code, so refuse to start in that case.
		auto failed = save_all_documents(winmgr);
		if (!failed.empty())
		{
			xstring body = "Could not save: ";
			for (size_t i = 0; i < failed.size(); ++i)
				body += (i ? ", " : "") + failed[i];
			body += "\nBuild not started.";
			show_msg("Build", body, MessageBox::OK);
			return;
		}
		std::string build_dir = pane->project()->build_dir().string();
		std::string cmd = "cmake --build \"" + build_dir
			+ "\" --target \"" + target_name + "\"";
		if (output_view)
			output_view->set_lines({xstring("$ " + cmd), xstring()});
		// Wake the main loop periodically while the build runs so we can
		// drain the pipe and stream output without blocking the UI.
		Screen::set_input_timeout(50);
		current_build = std::make_shared<BuildJob>(cmd, output_view);
	};

	add_item(build_menu, "&Build", "build.build", "Ctrl+B",
		[active_pane, launch_build, show_msg]() {
			auto pane = active_pane();
			if (!pane)
			{
				show_msg("Build", "No project loaded.", MessageBox::OK);
				return;
			}
			const std::string& target = pane->active_target();
			if (target.empty())
			{
				show_msg("Build", "No active target. Pick one with Set Active Target.",
					MessageBox::OK);
				return;
			}
			launch_build(target);
		});
	add_item(build_menu, "&Clean", "build.clean", "F8",
		[launch_build]() { launch_build("clean"); });
	menubar->add_item(MenuItem{"&Build", build_menu});

	auto window_menu = std::make_shared<Menu>();
	window_menu->set_title("Window");
	add_item(window_menu, "&Next Pane", "window.next_pane", "F6",
		[&winmgr]() { winmgr.activate_next_window(); });
	add_item(window_menu, "&Close", "window.close", "Ctrl+W",
		[&winmgr, save_open_tabs, show_msg, add_tab_for]() {
			auto editor = winmgr.find_window("Editor");
			if (!editor) return;
			auto do_close = [editor, save_open_tabs, add_tab_for]() {
				editor->close_active_tab();
				// Leaving the editor tab-less is awkward; replace with a fresh
				// scratch buffer so the user has something to type into.
				if (editor->tab_count() == 0)
					add_tab_for(std::filesystem::path()); // wires up LSP too
				save_open_tabs();
			};
			auto view = std::dynamic_pointer_cast<View>(editor->active_tab());
			if (view && view->get_document() && view->get_document()->is_dirty())
			{
				show_msg("Confirm",
					"Discard unsaved changes to " + view->get_name() + "?",
					MessageBox::YES_NO,
					[do_close](int r) { if (r == MessageBox::RESULT_YES) do_close(); });
				return;
			}
			do_close();
		});
	menubar->add_item(MenuItem{"&Window", window_menu});

	auto settings_menu = std::make_shared<Menu>();
	settings_menu->set_title("Settings");
	// The menubar owns this item, so hold it weakly to avoid a reference cycle.
	std::weak_ptr<Menu> weak_menubar = menubar;
	add_item(settings_menu, "&Keyboard...", "settings.keyboard", xstring(),
		[&winmgr, show_msg, commands, weak_menubar]() {
		auto menubar = weak_menubar.lock();
		if (!menubar) return;
		// Snapshot the live bindings so the dialog reflects any earlier edits.
		std::vector<ShortcutCommand> current = *commands;
		for (auto& c : current)
			if (const MenuItem* item = menubar->find_action(c.id))
				c.shortcut = item->shortcut_name();
		auto dlg = std::make_shared<KeyboardDialog>(std::move(current));
		dlg->set_on_done([dlg, show_msg, weak_menubar](int r) {
			if (r != KeyboardDialog::RESULT_OK) return;
			auto menubar = weak_menubar.lock();
			if (!menubar) return;
			// Apply live, then persist only the bindings that differ from the
			// built-in defaults so config.json stays minimal.
			std::map<std::string, xstring> overrides;
			for (const auto& c : dlg->commands())
			{
				menubar->set_shortcut(c.id, c.shortcut);
				if (c.shortcut != c.default_shortcut)
					overrides[std::string(c.id)] = c.shortcut;
			}
			menubar->calculate_rect(Point{0,0});
			if (!save_shortcuts(overrides))
				show_msg("Error", "Shortcuts applied but could not be saved to "
					+ get_config_file().string(), MessageBox::OK);
		});
		winmgr.set_modal_drawable(dlg);
	});
	add_item(settings_menu, "&Colors...", "settings.colors", xstring(),
		[&winmgr, show_msg]() {
		// The dialog previews edits live; keep the current palette so Cancel
		// can put the terminal back exactly as it was.
		const Config before = get_config();
		auto dlg = std::make_shared<ColorsDialog>(before);
		dlg->set_on_done([dlg, before, show_msg](int r) {
			if (r != ColorsDialog::RESULT_OK)
			{
				Screen::apply_colors(before);
				return;
			}
			if (!save_colors(dlg->config()))
				show_msg("Error", "Colors applied but could not be saved to "
					+ get_config_file().string(), MessageBox::OK);
		});
		winmgr.set_modal_drawable(dlg);
	});
	add_item(settings_menu, "&Palette...", "settings.palette", xstring(),
		[&winmgr, show_msg]() {
		const Config before = get_config();
		auto dlg = std::make_shared<PaletteDialog>(before);
		dlg->set_request_modal([&winmgr](DrawablePtr d) { winmgr.push_modal(d); });
		dlg->set_on_done([dlg, before, show_msg](int r) {
			if (r != PaletteDialog::RESULT_OK)
			{
				Screen::apply_colors(before);
				return;
			}
			if (!save_colors(dlg->config()))
				show_msg("Error", "Palette applied but could not be saved to "
					+ get_config_file().string(), MessageBox::OK);
		});
		winmgr.set_modal_drawable(dlg);
	});
	menubar->add_item(MenuItem{"&Settings", settings_menu});

	menubar->calculate_rect(Point{0,0});
	return menubar;
}

// Sets up a "Project" pane on the left if a CMake project is detected in CWD.
// May push interactive dialogs (build-folder picker, patch-prompt) onto the
// modal stack — the actual pane installation is finished inside callbacks
// when user choices are required.
static void setup_project_pane(WindowManager& winmgr, AddTabFor add_tab_for)
{
	namespace fs = std::filesystem;
	const fs::path cwd = fs::current_path();
	if (!CMakeProject::is_cmake_project(cwd)) return;

	auto install_pane = [&winmgr, cwd, add_tab_for]
		(const fs::path& build_dir)
	{
		auto proj = std::make_shared<CMakeProject>();
		if (!proj->load(cwd, build_dir)) return;
		CMakeProject::save_build_dir(cwd, build_dir);
		auto win = std::make_shared<Window>("Project", Rect{0,0,0,0});
		winmgr.add_left_pane(win, 25);
		winmgr.screen_size_changed(Screen::get_size());
		auto pane = std::make_shared<ProjectPane>(win, proj);
		// Opening a file from the tree hands focus to the editor so the user
		// can start typing without switching panes manually.
		pane->set_on_open_file([&winmgr, add_tab_for](const fs::path& p) {
			add_tab_for(p);
			winmgr.set_active_window("Editor");
		});
		win->add_tab(pane);
	};

	std::error_code ec;
	auto saved = CMakeProject::load_saved_build_dir(cwd);
	if (!saved.empty()
		&& fs::is_regular_file(saved / "compile_commands.json", ec))
	{
		install_pane(saved);
		return;
	}

	auto candidates = CMakeProject::find_build_dirs(cwd);
	if (candidates.size() == 1)
	{
		install_pane(candidates.front());
		return;
	}
	if (candidates.size() > 1)
	{
		std::vector<xstring> items;
		items.reserve(candidates.size());
		for (const auto& p : candidates)
		{
			auto rel = fs::relative(p, cwd, ec);
			items.push_back(ec ? p.string() : rel.string());
		}
		auto cands_copy = candidates;
		auto dlg = std::make_shared<SelectDialog>(
			"Multiple build folders",
			"Choose a build folder:",
			std::move(items));
		dlg->set_on_done([dlg, cands_copy, install_pane](int r) {
			if (r != SelectDialog::RESULT_OK) return;
			int idx = dlg->selected_index();
			if (idx < 0 || idx >= int(cands_copy.size())) return;
			install_pane(cands_copy[size_t(idx)]);
		});
		winmgr.set_modal_drawable(dlg);
		return;
	}

	// Zero candidates — offer to patch CMakeLists.txt.
	auto box = std::make_shared<MessageBox>(
		"CMake project",
		"No compile_commands.json found.\n"
		"Add set(CMAKE_EXPORT_COMPILE_COMMANDS ON) to CMakeLists.txt?",
		MessageBox::YES_NO);
	box->set_on_done([cwd, &winmgr](int r) {
		if (r != MessageBox::RESULT_YES) return;
		bool ok = CMakeProject::patch_cmake_lists(cwd);
		auto note = std::make_shared<MessageBox>(
			ok ? "Done" : "Error",
			ok ? "CMakeLists.txt updated. Re-run cmake to generate "
				 "compile_commands.json, then restart tide."
			   : "Failed to update CMakeLists.txt.",
			MessageBox::OK);
		winmgr.set_modal_drawable(note);
	});
	winmgr.set_modal_drawable(box);
}

int main() //int argc, char* argv[])
{
	Screen::initialize();
	Screen::enable_mouse(true);
	//return print_keys();
	//return combinations();
	WindowManager winmgr;
	bool quit = false;
	std::shared_ptr<BuildJob> current_build;

	// LSP client. Best-effort start; if clangd isn't available the editor
	// stays fully functional, just without semantic highlighting.
	LspClient lsp;
	lsp.set_change_debounce_ms(get_config().change_debounce_ms);
	lsp.start(std::filesystem::current_path());

	// Wire the Output window to a read-only OutputView so the Build menu has
	// somewhere to dump cmake's output.
	std::shared_ptr<OutputView> output_view;
	winmgr.screen_size_changed(Screen::get_size());
	if (auto output_window = winmgr.find_window("Output"))
	{
		output_view = std::make_shared<OutputView>(output_window, "Build Output");
		output_window->add_tab(output_view);
	}

	// Snapshot the editor's currently-open files (those that have a path),
	// where the user is in each, and which tab is active, so the next launch
	// restores the same view. Called when tabs change and once at quit.
	auto save_open_tabs = [&winmgr]() {
		auto editor = winmgr.find_window("Editor");
		if (!editor) return;
		ui_state::Session s;
		for (size_t i = 0; i < editor->tab_count(); ++i)
		{
			auto v = std::dynamic_pointer_cast<View>(editor->tab_at(i));
			if (!v) continue;
			auto doc = v->get_document();
			if (!doc || doc->get_path().empty()) continue;
			if (i == editor->active_tab_index())
				s.active = int(s.files.size());
			const Point c = v->cursor(), sc = v->scroll_offset();
			s.files.push_back({doc->get_path(), c.x, c.y, sc.x, sc.y});
		}
		ui_state::set_session(s);
	};

	// add_tab_for(p) opens `p` (or a fresh scratch when empty) as a new tab.
	// First, if the editor is showing only an untouched scratch buffer, drop
	// it so the user-requested file replaces it instead of stacking on top.
	// If the file is already open in some tab, just switch to that tab —
	// two Views on one file would confuse the LSP (double didOpen, one
	// didClose) and let the user edit two diverging copies.
	auto add_tab_for = [&winmgr, &lsp, save_open_tabs](const std::filesystem::path& p) {
		auto editor_window = winmgr.find_window("Editor");
		if (!editor_window) return;
		if (!p.empty())
		{
			std::error_code ec;
			auto want = std::filesystem::weakly_canonical(p, ec);
			if (ec) want = p;
			for (size_t i = 0; i < editor_window->tab_count(); ++i)
			{
				auto tab = editor_window->tab_at(i);
				auto v = std::dynamic_pointer_cast<View>(tab);
				if (!v || !v->get_document() || v->get_document()->get_path().empty())
					continue;
				auto have = std::filesystem::weakly_canonical(v->get_document()->get_path(), ec);
				if (ec) have = v->get_document()->get_path();
				if (have == want) { editor_window->add_tab(tab); return; }
			}
		}
		if (editor_window->tab_count() == 1)
		{
			auto v = std::dynamic_pointer_cast<View>(editor_window->active_tab());
			if (v && is_blank_unnamed(v))
				editor_window->close_active_tab();
		}
		auto doc = std::make_shared<Document>();
		if (!p.empty()) doc->load(p.string());
		editor_window->add_tab(
			std::make_shared<View>(editor_window, doc, &lsp));
		save_open_tabs();
	};

	auto menu = create_sample_menubar(winmgr, quit, output_view, current_build,
		add_tab_for, save_open_tabs);
	winmgr.set_menubar(menu);

	// Try to attach a project pane; sync paths reconfigure layout immediately,
	// async paths (build-folder pick / patch prompt) finish in their callbacks.
	setup_project_pane(winmgr, add_tab_for);

	// Re-open any files that were open the last time we ran, put each view
	// back where it was, and re-activate the tab that had focus. Then ensure
	// there's at least an empty scratch tab if nothing was restored.
	{
		const ui_state::Session session = ui_state::get_session();
		auto editor_window = winmgr.find_window("Editor");
		auto view_for = [&](const std::filesystem::path& p) -> std::shared_ptr<View> {
			if (!editor_window) return nullptr;
			for (size_t i = 0; i < editor_window->tab_count(); ++i)
			{
				auto v = std::dynamic_pointer_cast<View>(editor_window->tab_at(i));
				if (v && v->get_document() && v->get_document()->get_path() == p)
					return v;
			}
			return nullptr;
		};
		for (const auto& f : session.files)
		{
			if (!std::filesystem::is_regular_file(f.path)) continue;
			add_tab_for(f.path);
			if (auto v = view_for(f.path))
				v->set_view_position(Point{f.cursor_x, f.cursor_y},
					Point{f.scroll_x, f.scroll_y});
		}
		if (editor_window && session.active >= 0
			&& session.active < int(session.files.size()))
		{
			// add_tab() on an already-present tab just makes it the active one.
			if (auto v = view_for(session.files[size_t(session.active)].path))
				editor_window->add_tab(v);
		}
		if (editor_window && editor_window->tab_count() == 0)
		{
			auto doc = std::make_shared<Document>();
			editor_window->add_tab(
				std::make_shared<View>(editor_window, doc, &lsp));
		}
	}

	// Whenever there's any background work — a build or a live LSP session —
	// keep getch's timeout short so we tick frequently and stay responsive.
	auto refresh_input_timeout = [&]() {
		const bool need_ticks = (current_build && !current_build->is_done())
			|| lsp.is_alive();
		Screen::set_input_timeout(need_ticks ? 50 : -1);
	};
	refresh_input_timeout();

	do
	{
		winmgr.draw();
		lsp.poll();
		if (current_build)
		{
			current_build->poll();
			if (current_build->is_done())
				current_build.reset();
		}
		refresh_input_timeout();
		if (!winmgr.handle_keyboard()) break;
	} while (!quit);

	// Cursor and scroll positions only change through editing/navigation,
	// which doesn't re-snapshot; capture the final state now.
	save_open_tabs();
	lsp.shutdown();
	Screen::cleanup();
	return 0;
}

