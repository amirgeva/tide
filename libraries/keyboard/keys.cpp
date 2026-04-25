#include <unordered_map>
#include "keys.h"
#include <ncurses.h>

static std::vector<Key> keys;
static std::unordered_map<std::string, size_t> key_name_indices;
static std::unordered_map<int, size_t> key_value_indices;

static void fill_keys()
{
	if (!keys.empty())
		return; // Already filled
	int max_value = 2*KEY_MAX;
	for(int key = 1;key < max_value;++key)
	{
		const char* name = keyname(key);
		if (name)
		{
			keys.emplace_back(key, std::string(name));
			key_name_indices[std::string(name)] = keys.size() - 1;
			key_value_indices[key] = keys.size() - 1;
		}
	}
}


Key get_key(const std::string& name)
{
	fill_keys();
	Key result{KEY_UNKNOWN, "Unknown"};
	auto it=key_name_indices.find(name);
	if (it!=key_name_indices.end())
	{
		return keys[it->second];
	}
	return result;
}

std::string get_key_name(int key_value)
{
	fill_keys();
	auto it=key_value_indices.find(key_value);
	if (it!=key_value_indices.end())
	{
		return keys[it->second].name();
	}
	return "Unknown";
}
