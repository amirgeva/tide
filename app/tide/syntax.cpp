#include "syntax.h"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace
{
	bool is_ident_start(char c)
	{
		return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
	}

	bool is_ident_char(char c)
	{
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
	}

	// Length of a numeric literal starting at i (assumes line[i] is a digit,
	// or '.' followed by a digit). Deliberately permissive: hex/binary/octal
	// prefixes, digit separators, exponents and suffixes are all swallowed.
	size_t number_length(const std::string& s, size_t i)
	{
		size_t j = i;
		const size_t n = s.size();
		if (s[j] == '0' && j + 1 < n && (s[j + 1] == 'x' || s[j + 1] == 'X' || s[j + 1] == 'b' || s[j + 1] == 'B'))
			j += 2;
		while (j < n)
		{
			const char c = s[j];
			if (std::isalnum(static_cast<unsigned char>(c)) || c == '\'' || c == '.')
				++j;
			else if ((c == '+' || c == '-') && j > i
				&& (s[j - 1] == 'e' || s[j - 1] == 'E' || s[j - 1] == 'p' || s[j - 1] == 'P'))
				++j;
			else
				break;
		}
		return j - i;
	}

	// Fill [from, to) with cls.
	void mark(std::vector<LexClass>& out, size_t from, size_t to, LexClass cls)
	{
		std::fill(out.begin() + long(from), out.begin() + long(std::min(to, out.size())), cls);
	}

	// Scan a quoted literal starting at the opening quote s[i]; returns the
	// index one past the closing quote (or s.size() if unterminated).
	size_t quoted_end(const std::string& s, size_t i, char quote)
	{
		size_t j = i + 1;
		while (j < s.size())
		{
			if (s[j] == '\\') { j += 2; continue; }
			if (s[j] == quote) return j + 1;
			++j;
		}
		return s.size();
	}
}

bool is_cpp_keyword(const std::string& word)
{
	static const std::unordered_set<std::string> keywords = {
		"alignas","alignof","and","and_eq","asm","auto","bitand","bitor","bool",
		"break","case","catch","char","char8_t","char16_t","char32_t","class",
		"compl","concept","const","consteval","constexpr","constinit","const_cast",
		"continue","co_await","co_return","co_yield","decltype","default","delete",
		"do","double","dynamic_cast","else","enum","explicit","export","extern",
		"false","float","for","friend","goto","if","inline","int","long","mutable",
		"namespace","new","noexcept","not","not_eq","nullptr","operator","or",
		"or_eq","private","protected","public","register","reinterpret_cast",
		"requires","return","short","signed","sizeof","static","static_assert",
		"static_cast","struct","switch","template","this","thread_local","throw",
		"true","try","typedef","typeid","typename","union","unsigned","using",
		"virtual","void","volatile","wchar_t","while","xor","xor_eq",
		// contextual / common C additions
		"override","final","import","module","restrict","_Bool","_Complex",
	};
	return keywords.count(word) > 0;
}

bool is_cpp_source(const std::filesystem::path& p)
{
	static const std::unordered_set<std::string> exts = {
		".c",".h",".cpp",".hpp",".cc",".hh",".cxx",".hxx",".c++",".h++",
		".inl",".ipp",".tpp",".ixx",".cu",".cuh",".mm",".m",
	};
	std::string ext = p.extension().string();
	for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
	return exts.count(ext) > 0;
}

std::vector<LexClass> lex_cpp_line(const std::string& s, LexState& st)
{
	const size_t n = s.size();
	std::vector<LexClass> out(n, LexClass::None);
	size_t i = 0;

	while (i < n)
	{
		// Continuations of multi-line constructs first.
		if (st.in_block_comment)
		{
			size_t end = s.find("*/", i);
			if (end == std::string::npos) { mark(out, i, n, LexClass::Comment); return out; }
			mark(out, i, end + 2, LexClass::Comment);
			st.in_block_comment = false;
			i = end + 2;
			continue;
		}
		if (!st.raw_terminator.empty())
		{
			size_t end = s.find(st.raw_terminator, i);
			if (end == std::string::npos) { mark(out, i, n, LexClass::String); return out; }
			mark(out, i, end + st.raw_terminator.size(), LexClass::String);
			i = end + st.raw_terminator.size();
			st.raw_terminator.clear();
			continue;
		}

		const char c = s[i];

		if (c == '/' && i + 1 < n && s[i + 1] == '/')
		{
			mark(out, i, n, LexClass::Comment);
			return out;
		}
		if (c == '/' && i + 1 < n && s[i + 1] == '*')
		{
			st.in_block_comment = true;
			mark(out, i, i + 2, LexClass::Comment);
			i += 2;
			continue;
		}

		// Raw string: optional encoding prefix, then R"delim( ... )delim".
		if (c == 'R' && i + 1 < n && s[i + 1] == '"'
			&& (i == 0 || !is_ident_char(s[i - 1]) || s[i - 1] == '8' || s[i - 1] == 'u' || s[i - 1] == 'U' || s[i - 1] == 'L'))
		{
			size_t paren = s.find('(', i + 2);
			if (paren != std::string::npos)
			{
				std::string delim = s.substr(i + 2, paren - (i + 2));
				st.raw_terminator = ")" + delim + "\"";
				size_t start = i;
				// Include any encoding prefix (u8, u, U, L) that precedes R.
				while (start > 0 && is_ident_char(s[start - 1])) --start;
				mark(out, start, paren + 1, LexClass::String);
				i = paren + 1;
				continue;
			}
		}

		if (c == '"' || c == '\'')
		{
			// Digit separators (1'000) are handled by number scanning; a quote
			// right after an identifier char that isn't a prefix is unusual,
			// but treat it as a literal anyway.
			size_t end = quoted_end(s, i, c);
			size_t start = i;
			while (start > 0 && is_ident_char(s[start - 1])
				&& (s[start - 1] == 'u' || s[start - 1] == 'U' || s[start - 1] == 'L' || s[start - 1] == '8'))
				--start;
			mark(out, start, end, LexClass::String);
			i = end;
			continue;
		}

		if (std::isdigit(static_cast<unsigned char>(c))
			|| (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(s[i + 1]))))
		{
			// Only if not glued to a preceding identifier (foo123 is one token).
			if (i == 0 || !is_ident_char(s[i - 1]))
			{
				size_t len = number_length(s, i);
				mark(out, i, i + len, LexClass::Number);
				i += len;
				continue;
			}
		}

		if (is_ident_start(c))
		{
			size_t j = i;
			while (j < n && is_ident_char(s[j])) ++j;
			if (is_cpp_keyword(s.substr(i, j - i)))
				mark(out, i, j, LexClass::Keyword);
			i = j;
			continue;
		}

		++i;
	}
	return out;
}
