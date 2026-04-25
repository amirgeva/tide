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

	std::vector<fs::path> get_open_files()
	{
		std::vector<fs::path> out;
		auto& r = cached_root();
		auto sub = r.get_child_optional("open_files");
		if (!sub) return out;
		for (const auto& kv : *sub)
			out.push_back(fs::path(kv.second.get_value<std::string>()));
		return out;
	}

	void set_open_files(const std::vector<fs::path>& files)
	{
		auto& r = cached_root();
		r.erase("open_files");
		pt::ptree arr;
		for (const auto& p : files)
		{
			pt::ptree elem;
			elem.put("", p.string());
			arr.push_back(std::make_pair("", elem));
		}
		r.add_child("open_files", arr);
		save_now();
	}
}
