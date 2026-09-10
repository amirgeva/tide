#pragma once

#include <filesystem>
#include <string>
#include <vector>

// Lexical (non-semantic) highlighting for C/C++. clangd's semantic tokens
// cover identifiers (types, functions, macros, ...) but deliberately leave
// keywords, comments, string and number literals to the editor, so this
// small scanner fills those in. It is line-oriented; the only state carried
// between lines is whether a /* block comment */ is open.
enum class LexClass : unsigned char
{
	None,
	Keyword,
	Comment,
	String,   // "..." and '...' (escapes honoured) and R"delim(...)delim"
	Number,
};

struct LexState
{
	bool in_block_comment{false};
	// Non-empty while inside a raw string literal that spans lines: the
	// closing sequence to look for, e.g. ")delim\"".
	std::string raw_terminator;
};

// True for file extensions the lexer understands (.c .h .cpp .hpp .cc .cxx ...).
bool is_cpp_source(const std::filesystem::path& p);

// Classify every character of `line`. `state` is updated in place so the
// caller can feed consecutive lines. The returned vector has line.size()
// entries.
std::vector<LexClass> lex_cpp_line(const std::string& line, LexState& state);

// True if `word` is a C++ keyword (including alternative tokens like `and`).
bool is_cpp_keyword(const std::string& word);
