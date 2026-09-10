#pragma once

#include <cctype>
#include <string>
#include <vector>

// Incremental "type to find" over a list of names, as used by the project
// pane. Matching is case-insensitive. Items whose name *starts with* the text
// are preferred; only if no item does is a name that merely *contains* the
// text accepted. The search runs forward from `start` and wraps around.
struct TypeAheadMatch
{
	int    index{-1};    // matched item, -1 if none
	size_t offset{0};    // where the text occurs inside the name
	bool   prefix{false}; // true if the match is at offset 0

	bool found() const { return index >= 0; }
};

namespace type_ahead
{
	inline std::string lower(const std::string& s)
	{
		std::string r = s;
		for (auto& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
		return r;
	}

	// Search `names` for `text`, starting at index `start` (inclusive) and
	// wrapping. Pass start = selected + 1 for "find next", or the current
	// selection for an incremental search that should stay put while the
	// selected item still matches.
	inline TypeAheadMatch find(const std::vector<std::string>& names,
		const std::string& text, int start)
	{
		TypeAheadMatch none;
		const int n = int(names.size());
		if (n == 0 || text.empty()) return none;
		const std::string needle = lower(text);
		start = ((start % n) + n) % n;

		TypeAheadMatch contains = none;
		for (int step = 0; step < n; ++step)
		{
			const int i = (start + step) % n;
			const size_t pos = lower(names[size_t(i)]).find(needle);
			if (pos == std::string::npos) continue;
			if (pos == 0) return TypeAheadMatch{i, 0, true};
			if (!contains.found()) contains = TypeAheadMatch{i, pos, false};
		}
		return contains;
	}
}
