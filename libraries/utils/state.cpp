#include "state.h"

#include <fstream>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "config.h"

namespace pt = boost::property_tree;
namespace fs = std::filesystem;

namespace
{
	fs::path state_file()
	{
		return get_config_directory() / "state.json";
	}

	pt::ptree& cached_root()
	{
		static pt::ptree root;
		static bool loaded = false;
		if (!loaded)
		{
			loaded = true;
			std::error_code ec;
			if (fs::exists(state_file(), ec))
			{
				try { pt::read_json(state_file().string(), root); }
				catch (...) { root.clear(); }
			}
		}
		return root;
	}

	void save_now()
	{
		try { pt::write_json(state_file().string(), cached_root()); }
		catch (...) { /* best effort */ }
	}
}

namespace ui_state
{
	fs::path get_last_dialog_dir()
	{
		auto& r = cached_root();
		auto v = r.get_optional<std::string>("last_dialog_dir");
		return v ? fs::path(*v) : fs::path();
	}

	void set_last_dialog_dir(const fs::path& p)
	{
		cached_root().put("last_dialog_dir", p.string());
		save_now();
	}

	Session get_session()
	{
		Session s;
		auto& r = cached_root();
		auto sub = r.get_child_optional("open_files");
		if (!sub) return s;
		for (const auto& kv : *sub)
		{
			OpenFile f;
			if (kv.second.empty())
			{
				// Legacy entry: a bare path string.
				f.path = fs::path(kv.second.get_value<std::string>());
			}
			else
			{
				f.path     = fs::path(kv.second.get<std::string>("path", ""));
				f.cursor_x = kv.second.get<int>("cursor_x", 0);
				f.cursor_y = kv.second.get<int>("cursor_y", 0);
				f.scroll_x = kv.second.get<int>("scroll_x", 0);
				f.scroll_y = kv.second.get<int>("scroll_y", 0);
			}
			if (!f.path.empty()) s.files.push_back(f);
		}
		s.active = r.get<int>("active_file", -1);
		if (s.active >= int(s.files.size())) s.active = -1;
		return s;
	}

	void set_session(const Session& s)
	{
		auto& r = cached_root();
		r.erase("open_files");
		pt::ptree arr;
		for (const auto& f : s.files)
		{
			pt::ptree elem;
			elem.put("path", f.path.string());
			elem.put("cursor_x", f.cursor_x);
			elem.put("cursor_y", f.cursor_y);
			elem.put("scroll_x", f.scroll_x);
			elem.put("scroll_y", f.scroll_y);
			arr.push_back(std::make_pair("", elem));
		}
		r.add_child("open_files", arr);
		r.put("active_file", s.active);
		save_now();
	}

	std::vector<fs::path> get_open_files()
	{
		std::vector<fs::path> out;
		for (const auto& f : get_session().files)
			out.push_back(f.path);
		return out;
	}

	void set_open_files(const std::vector<fs::path>& files)
	{
		Session s;
		for (const auto& p : files)
			s.files.push_back(OpenFile{p});
		set_session(s);
	}
}
