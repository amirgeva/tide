#include "view.h"
#include "config.h"
#include "keys.h"
#include "clipboard.h"
#include "syntax.h"

#include <algorithm>
#include <cctype>
#include <regex>

///////////////////////////////////////////////////
// There are 2 coordinate systems:
// - Logical: Index of a character in a line string
// - Visual: Column on the screen where the character is drawn
// 
// When converting from logical to visual, we need to account for
// characters that can take more than one column (e.g., tabs).
// and also for scrolling offsets.
// When converting a tab character, it can be 1 to tab_size() columns wide
// depending on the current visual position.
//
///////////////////////////////////////////////////


View::View(const WindowPtr& window, const DocumentPtr& document, LspClient* lsp)
	: m_Window(window)
	, m_Document(document)
	, m_Lsp(lsp)
{
	lsp_open();
}

View::~View()
{
	if (m_Document) lsp_close(m_Document->get_path());
}

void View::lsp_open()
{
	if (!m_Lsp || !m_Document || m_Document->get_path().empty()) return;
	m_Lsp->did_open(m_Document->get_path(),
		std::string(m_Document->full_text()));
	m_Lsp->request_semantic_tokens(m_Document->get_path(),
		[this](std::vector<SemanticToken> toks) { m_Tokens = std::move(toks); });
}

void View::lsp_close(const path& p)
{
	if (!m_Lsp || p.empty()) return;
	m_Lsp->did_close(p);
}

void View::document_path_changed(const path& old_path)
{
	if (!m_Document) return;
	if (old_path == m_Document->get_path()) return;
	lsp_close(old_path);
	m_Tokens.clear();
	lsp_open();
}

void View::notify_lsp_changed()
{
	if (!m_Lsp || !m_Document || m_Document->get_path().empty()) return;
	m_Lsp->note_changed(m_Document->get_path(),
		std::string(m_Document->full_text()));
}

namespace
{
	Color color_for_token_kind(const std::string& kind)
	{
		if (kind == "type" || kind == "class" || kind == "struct"
			|| kind == "enum" || kind == "interface"
			|| kind == "typeParameter")
			return Color(PAIR_SYNTAX_TYPE);
		if (kind == "function" || kind == "method")
			return Color(PAIR_SYNTAX_FUNCTION);
		if (kind == "macro")     return Color(PAIR_SYNTAX_MACRO);
		if (kind == "keyword")   return Color(PAIR_SYNTAX_KEYWORD);
		if (kind == "namespace") return Color(PAIR_SYNTAX_NAMESPACE);
		if (kind == "property" || kind == "enumMember"
			|| kind == "event")
			return Color(PAIR_SYNTAX_MEMBER);
		if (kind == "comment")   return Color(PAIR_SYNTAX_COMMENT);
		if (kind == "string")    return Color(PAIR_SYNTAX_STRING);
		if (kind == "number")    return Color(PAIR_SYNTAX_NUMBER);
		return Color(PAIR_TEXT);
	}

	Color color_for_lex_class(LexClass cls)
	{
		switch (cls)
		{
			case LexClass::Keyword: return Color(PAIR_SYNTAX_KEYWORD);
			case LexClass::Comment: return Color(PAIR_SYNTAX_COMMENT);
			case LexClass::String:  return Color(PAIR_SYNTAX_STRING);
			case LexClass::Number:  return Color(PAIR_SYNTAX_NUMBER);
			case LexClass::None:    break;
		}
		return Color(PAIR_TEXT);
	}
}

// Pure: returns the absolute visual column where the character at logical
// index `x` would start. No scroll arithmetic — callers subtract m_ScrollOffset.x
// when they want a screen-relative column.
int View::logical_to_visual(int x, const xstring& line_text) const
{
	int visual_pos = 0;
	const int tab = tab_size();
	const int n = std::min(x, int(line_text.length()));
	for (int i = 0; i < n; ++i)
	{
		if (line_text[i] == '\t')
			visual_pos += tab - (visual_pos % tab);
		else
			++visual_pos;
	}
	if (x > int(line_text.length()))
		visual_pos += x - int(line_text.length());
	return visual_pos;
}

// Pure inverse: takes an absolute visual column and returns the logical index
// of the character covering that column. A click landing inside a tab's
// expansion returns the tab's own logical position. Past end-of-line returns
// the line length.
int View::visual_to_logical(int x_visual, const xstring& line_text) const
{
	if (x_visual <= 0) return 0;
	const int tab = tab_size();
	int visual_pos = 0;
	for (int i = 0; i < int(line_text.length()); ++i)
	{
		const int width = (line_text[i] == '\t')
			? (tab - (visual_pos % tab))
			: 1;
		if (x_visual < visual_pos + width)
			return i;
		visual_pos += width;
	}
	return int(line_text.length());
}

void View::ensure_cursor_visible()
{
	if (!m_Document) return;
	Rect area = m_Window->get_client_rect();
	if (area.h <= 0 || area.w <= 0) return;

	// Vertical: bring m_Cursor.y into [scroll_y, scroll_y + area.h).
	if (m_Cursor.y < m_ScrollOffset.y)
		m_ScrollOffset.y = m_Cursor.y;
	else if (m_Cursor.y >= m_ScrollOffset.y + area.h)
		m_ScrollOffset.y = m_Cursor.y - area.h + 1;
	if (m_ScrollOffset.y < 0) m_ScrollOffset.y = 0;

	// Horizontal: visual column of the logical cursor position, then nudge
	// the scroll offset just enough to keep it on-screen.
	xstring line = m_Document->get_line(m_Cursor.y);
	const int visual_x = logical_to_visual(m_Cursor.x, line);
	if (visual_x < m_ScrollOffset.x)
		m_ScrollOffset.x = visual_x;
	else if (visual_x >= m_ScrollOffset.x + area.w)
		m_ScrollOffset.x = visual_x - area.w + 1;
	if (m_ScrollOffset.x < 0) m_ScrollOffset.x = 0;
}

namespace
{
	bool is_word_boundary_char(char c)
	{
		return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			|| (c >= '0' && c <= '9') || c == '_');
	}

	// Returns (pos, length) of the first match in `text` at/after `from`, or
	// std::string::npos for pos if not found.
	struct MatchResult { size_t pos; size_t length; };
	bool find_in_line(const std::string& text, size_t from,
		const std::string& needle, const FindOptions& opts, MatchResult& out)
	{
		if (opts.regex)
		{
			std::regex::flag_type flags = std::regex::ECMAScript;
			if (!opts.case_sensitive) flags |= std::regex::icase;
			std::regex re;
			try { re.assign(needle, flags); }
			catch (const std::regex_error&) { return false; }
			std::smatch m;
			std::string sub = text.substr(std::min(from, text.size()));
			if (!std::regex_search(sub, m, re)) return false;
			size_t local_pos = size_t(m.position(0));
			size_t len       = size_t(m.length(0));
			size_t pos = std::min(from, text.size()) + local_pos;
			if (opts.whole_word)
			{
				bool left_ok  = (pos == 0)
					|| is_word_boundary_char(text[pos - 1]);
				bool right_ok = (pos + len >= text.size())
					|| is_word_boundary_char(text[pos + len]);
				if (!left_ok || !right_ok) return false;
			}
			out = { pos, len };
			return true;
		}

		if (needle.empty() || from > text.size()) return false;

		auto eq = [&](char a, char b) {
			if (opts.case_sensitive) return a == b;
			return std::tolower(static_cast<unsigned char>(a))
				== std::tolower(static_cast<unsigned char>(b));
		};

		for (size_t i = from; i + needle.size() <= text.size(); ++i)
		{
			bool ok = true;
			for (size_t j = 0; j < needle.size(); ++j)
			{
				if (!eq(text[i + j], needle[j])) { ok = false; break; }
			}
			if (!ok) continue;
			if (opts.whole_word)
			{
				bool left_ok  = (i == 0) || is_word_boundary_char(text[i - 1]);
				bool right_ok = (i + needle.size() >= text.size())
					|| is_word_boundary_char(text[i + needle.size()]);
				if (!left_ok || !right_ok) continue;
			}
			out = { i, needle.size() };
			return true;
		}
		return false;
	}
}

bool View::find_next(const xstring& needle, const FindOptions& opts)
{
	if (!m_Document || needle.empty()) return false;
	m_LastSearchTerm    = needle;
	m_LastSearchOptions = opts;

	const int line_count = int(m_Document->get_line_count());
	if (line_count <= 0) return false;

	auto search_in = [&](int from_line, int from_col, int to_line) -> bool {
		for (int line = from_line; line <= to_line && line < line_count; ++line)
		{
			const std::string& text = m_Document->get_line(line);
			size_t col_start = (line == from_line) ? size_t(from_col) : 0;
			MatchResult m{};
			if (find_in_line(text, col_start, std::string(needle), opts, m))
			{
				m_StartSelection = Point{int(m.pos), line};
				m_EndSelection   = Point{int(m.pos + m.length), line};
				m_Cursor         = m_EndSelection;
				ensure_cursor_visible();
				return true;
			}
		}
		return false;
	};

	if (search_in(m_Cursor.y, m_Cursor.x, line_count - 1))
		return true;
	return search_in(0, 0, m_Cursor.y);
}

xstring View::get_name() const
{
	xstring name = "Unnamed";
	if (m_Document)
	{
		auto filepath = m_Document->get_path();
		if (!filepath.empty())
			name = filepath.filename().string();
		if (m_Document->is_dirty())
			name += "*";
	}
	return name;
}

static bool printable(char c)
{
	return c >= 32 && c <= 126;
}

void View::draw(ScreenBuffer& buf) const
{
	constexpr Point zero(0,0);
	Point selection_start = m_StartSelection;
	Point selection_end = m_EndSelection;
	if (selection_start > selection_end)
		std::swap(selection_start, selection_end);
	const bool has_selection = (selection_start >= zero && selection_end >= zero);

	Rect area = m_Window->get_client_rect();
	if (area.w <= 0 || area.h <= 0) return;

	const std::string empty_line(size_t(area.w), ' ');
	const int tab = tab_size();

	// Lexical highlighting (keywords, comments, literals) complements the
	// LSP's semantic tokens, which never cover those classes. The lexer is
	// line-oriented but block comments / raw strings can start above the
	// viewport, so replay the lines scrolled off the top to seed its state.
	const bool lex = m_Document && is_cpp_source(m_Document->get_path());
	LexState lex_state;
	if (lex)
		for (int l = 0; l < m_ScrollOffset.y && l < int(m_Document->get_line_count()); ++l)
			lex_cpp_line(std::string(m_Document->get_line(l)), lex_state);

	for (int i = 0; i < area.h; ++i)
	{
		if (area.y + i < 0) continue;
		const int line_index = i + m_ScrollOffset.y;
		if (!m_Document || line_index >= int(m_Document->get_line_count()))
		{
			buf.set_text(size_t(area.y + i), size_t(area.x), empty_line, 1);
			continue;
		}

		const xstring line_text = m_Document->get_line(line_index);
		std::string visible(size_t(area.w), ' ');
		std::vector<Color> cell_color(size_t(area.w), 1);
		const std::vector<LexClass> lex_classes = lex
			? lex_cpp_line(std::string(line_text), lex_state)
			: std::vector<LexClass>();

		// Pull the slice of semantic tokens that live on this line. They
		// arrive sorted (deltaLine ≥ 0) so a couple of bounds calls suffice.
		auto tok_first = std::lower_bound(
			m_Tokens.begin(), m_Tokens.end(), line_index,
			[](const SemanticToken& t, int line) { return t.line < line; });
		auto tok_last = tok_first;
		while (tok_last != m_Tokens.end() && tok_last->line == line_index)
			++tok_last;

		// Forward-iterate logical characters and place each into the
		// visible buffer at its absolute visual position, mapped through
		// the horizontal scroll. Tabs occupy 1..tab columns; semantic-
		// token colour applies to the whole logical char (whatever its
		// width); selection wins over both.
		int visual_pos = 0;
		for (int logical = 0; logical < int(line_text.length()); ++logical)
		{
			const char c = line_text[size_t(logical)];
			const int width = (c == '\t')
				? (tab - (visual_pos % tab))
				: 1;
			const int screen_col = visual_pos - m_ScrollOffset.x;

			if (printable(c) && screen_col >= 0 && screen_col < area.w)
				visible[size_t(screen_col)] = c;

			// Semantic token wins; otherwise fall back to the lexical class.
			Color base = Color(PAIR_TEXT);
			bool from_lsp = false;
			for (auto it = tok_first; it != tok_last; ++it)
			{
				if (logical >= it->col
					&& logical < it->col + it->length)
				{
					base = color_for_token_kind(it->kind);
					from_lsp = true;
					break;
				}
			}
			if (!from_lsp && size_t(logical) < lex_classes.size())
				base = color_for_lex_class(lex_classes[size_t(logical)]);

			bool selected = false;
			if (has_selection)
			{
				Point pos{logical, line_index};
				selected = (pos >= selection_start && pos < selection_end);
			}

			for (int k = 0; k < width; ++k)
			{
				int col = screen_col + k;
				if (col < 0 || col >= area.w) continue;
				cell_color[size_t(col)] = selected
					? Color(PAIR_SELECTION) : base;
			}

			visual_pos += width;
			if (screen_col + width >= area.w) break;
		}

		// Run-length encode and emit.
		int run_start = 0;
		while (run_start < area.w)
		{
			Color c = cell_color[size_t(run_start)];
			int run_end = run_start + 1;
			while (run_end < area.w && cell_color[size_t(run_end)] == c)
				++run_end;
			buf.set_text(size_t(area.y + i), size_t(area.x + run_start),
				visible.substr(size_t(run_start), size_t(run_end - run_start)), c);
			run_start = run_end;
		}
	}
}

void View::set_view_position(Point cursor, Point scroll)
{
	if (!m_Document) return;
	const int lines = std::max(1, int(m_Document->get_line_count()));
	cursor.y = std::clamp(cursor.y, 0, lines - 1);
	cursor.x = std::clamp(cursor.x, 0, int(m_Document->get_line(cursor.y).length()));
	m_Cursor = cursor;
	// The scroll may be anywhere within the document; ensure_cursor_visible
	// then pulls it in only as far as needed to show the cursor, so the
	// remembered viewport is kept whenever it still contains the cursor.
	m_ScrollOffset.y = std::clamp(scroll.y, 0, lines - 1);
	m_ScrollOffset.x = std::max(0, scroll.x);
	ensure_cursor_visible();
}

void View::place_cursor() const
{
	const Rect area = m_Window->get_client_rect();
	if (!m_Document) return;
	if (m_Cursor.y < 0 || m_Cursor.y >= int(m_Document->get_line_count()))
		return;
	const int screen_y = m_Cursor.y - m_ScrollOffset.y;
	if (screen_y < 0 || screen_y >= area.h) return;

	const xstring line_text = m_Document->get_line(m_Cursor.y);
	const int screen_x = logical_to_visual(m_Cursor.x, line_text)
		- m_ScrollOffset.x;
	if (screen_x < 0 || screen_x >= area.w) return;

	Screen::goto_xy(area.x + screen_x, area.y + screen_y);
}

void View::move_cursor(int dx, int dy)
{
	if (!m_Document)
		return;
	Point new_cursor = m_Cursor + Point{dx, dy};
	if (new_cursor.y < 0)
		new_cursor.y = 0;
	if (new_cursor.y >= int(m_Document->get_line_count()))
		new_cursor.y = int(m_Document->get_line_count()) - 1;
	xstring line_text = m_Document->get_line(new_cursor.y);
	if (new_cursor.x < 0)
		new_cursor.x = 0;
	if (new_cursor.x > int(line_text.length()))
		new_cursor.x = int(line_text.length());

	if (m_Shifted)
	{
		if (m_StartSelection.x < 0 && m_StartSelection.y < 0)
		{
			m_StartSelection = m_Cursor;
		}
		m_EndSelection = new_cursor;
	}
	else
	{
		m_StartSelection = Point{-1,-1};
		m_EndSelection = Point{-1,-1};
	}
	m_Cursor = new_cursor;
	ensure_cursor_visible();
}

void View::on_move_left()
{
	move_cursor(-1, 0);
}

void View::on_move_right()
{
	move_cursor(1, 0);
}

void View::on_move_up()
{
	move_cursor(0, -1);
}
void View::on_move_down()
{
	move_cursor(0, 1);
}

void View::on_page_up()
{
	int page_size = m_Window->get_client_rect().h;
	move_cursor(0, -page_size);
}

void View::on_page_down()
{
	int page_size = m_Window->get_client_rect().h;
	move_cursor(0, page_size);
}

void View::on_move_home()
{
	move_cursor(-m_Cursor.x, 0);
}

void View::on_move_end()
{
	move_cursor(int(current_line_length()) - m_Cursor.x, 0);
}

void View::on_move_begin_of_document()
{
	move_cursor(-m_Cursor.x, -m_Cursor.y);
}

void View::on_move_end_of_document()
{
	int last_line_index = int(m_Document->get_line_count()) - 1;
	xstring last_line = m_Document->get_line(last_line_index);
	move_cursor(int(last_line.length()) - m_Cursor.x, last_line_index - m_Cursor.y);
}

static inline bool is_word_char(char c)
{
	return (c >= 'a' && c <= 'z') ||
	       (c >= 'A' && c <= 'Z') ||
	       (c >= '0' && c <= '9') ||
	       (c == '_');
}

void View::on_move_word_right()
{
	if (!m_Document)
		return;
	xstring line_text = m_Document->get_line(m_Cursor.y);
	if (m_Cursor.x >= int(line_text.length()))
	{
		// At end of line: continue on the next line, if there is one.
		if (m_Cursor.y + 1 >= int(m_Document->get_line_count()))
			return;
		move_cursor(-m_Cursor.x, 1);
		line_text = m_Document->get_line(m_Cursor.y);
	}
	int logical_index = m_Cursor.x;
	// Skip current word
	while (logical_index < int(line_text.length()) && is_word_char(line_text[logical_index]))
		logical_index++;
	// Skip spaces
	while (logical_index < int(line_text.length()) && !is_word_char(line_text[logical_index]))
		logical_index++;
	move_cursor(logical_index - m_Cursor.x, 0);
}

void View::on_move_word_left()
{
	if (!m_Document)
		return;
	xstring line_text = m_Document->get_line(m_Cursor.y);
	if (m_Cursor.x <= 0)
	{
		// Move to end of previous line
		if (m_Cursor.y > 0)
		{
			int prev_line_index = m_Cursor.y - 1;
			xstring prev_line_text = m_Document->get_line(prev_line_index);
			move_cursor(int(prev_line_text.length()) - m_Cursor.x, -1);
		}
		return;
	}
	int logical_index = m_Cursor.x - 1;
	// Skip spaces
	while (logical_index >= 0 && !is_word_char(line_text[logical_index]))
		logical_index--;
	// Skip current word
	while (logical_index >= 0 && is_word_char(line_text[logical_index]))
		logical_index--;
	logical_index++; // Move to the start of the word
	move_cursor(logical_index - m_Cursor.x, 0);
}

template<typename F>
void View::edit(int first_line, int last_line, F mutator)
{
	if (!m_Document) return;
	const int line_count_before = int(m_Document->get_line_count());
	if (first_line < 0) first_line = 0;
	if (last_line >= line_count_before) last_line = line_count_before - 1;
	if (last_line < first_line) return;

	EditCommand cmd;
	cmd.first_line = first_line;
	for (int i = first_line; i <= last_line; ++i)
		cmd.old_lines.push_back(m_Document->get_line(i));
	cmd.cursor_before    = m_Cursor;
	cmd.sel_start_before = m_StartSelection;
	cmd.sel_end_before   = m_EndSelection;

	mutator();

	const int line_count_after = int(m_Document->get_line_count());
	const int delta            = line_count_after - line_count_before;
	const int new_last         = last_line + delta;
	for (int i = first_line; i <= new_last && i < line_count_after; ++i)
		cmd.new_lines.push_back(m_Document->get_line(i));
	cmd.cursor_after    = m_Cursor;
	cmd.sel_start_after = m_StartSelection;
	cmd.sel_end_after   = m_EndSelection;

	// Skip no-op edits.
	if (cmd.old_lines == cmd.new_lines
		&& cmd.cursor_before == cmd.cursor_after
		&& cmd.sel_start_before == cmd.sel_start_after
		&& cmd.sel_end_before == cmd.sel_end_after)
		return;

	m_UndoStack.push_back(std::move(cmd));
	if (m_UndoStack.size() > MAX_UNDO_DEPTH)
		m_UndoStack.erase(m_UndoStack.begin());
	m_RedoStack.clear();
	notify_lsp_changed();
}

void View::apply_command(const EditCommand& cmd, bool forward)
{
	if (!m_Document) return;
	if (forward)
	{
		m_Document->replace_lines(size_t(cmd.first_line),
			cmd.old_lines.size(), cmd.new_lines);
		m_Cursor         = cmd.cursor_after;
		m_StartSelection = cmd.sel_start_after;
		m_EndSelection   = cmd.sel_end_after;
	}
	else
	{
		m_Document->replace_lines(size_t(cmd.first_line),
			cmd.new_lines.size(), cmd.old_lines);
		m_Cursor         = cmd.cursor_before;
		m_StartSelection = cmd.sel_start_before;
		m_EndSelection   = cmd.sel_end_before;
	}
	ensure_cursor_visible();
}

void View::undo()
{
	if (m_UndoStack.empty()) return;
	EditCommand cmd = std::move(m_UndoStack.back());
	m_UndoStack.pop_back();
	apply_command(cmd, /*forward=*/false);
	m_RedoStack.push_back(std::move(cmd));
	notify_lsp_changed();
}

void View::redo()
{
	if (m_RedoStack.empty()) return;
	EditCommand cmd = std::move(m_RedoStack.back());
	m_RedoStack.pop_back();
	apply_command(cmd, /*forward=*/true);
	m_UndoStack.push_back(std::move(cmd));
	notify_lsp_changed();
}

bool View::selection_bounds(Point& lo, Point& hi) const
{
	if (m_StartSelection.x < 0 || m_StartSelection.y < 0
		|| m_EndSelection.x < 0 || m_EndSelection.y < 0)
		return false;
	if (m_StartSelection == m_EndSelection) return false;
	lo = std::min(m_StartSelection, m_EndSelection);
	hi = std::max(m_StartSelection, m_EndSelection);
	return true;
}

xstring View::get_selected_text() const
{
	Point lo, hi;
	if (!m_Document || !selection_bounds(lo, hi))
		return xstring();
	
	// For single-line selection
	if (lo.y == hi.y)
	{
		xstring line_text = m_Document->get_line(lo.y);
		return line_text.substr(size_t(lo.x), size_t(hi.x - lo.x));
	}
	else
	{
		// Multi-line selection
		xstring result;
		
		// Get the first line (from start position to end of line)
		xstring start_line = m_Document->get_line(lo.y);
		result += start_line.substr(size_t(lo.x));
		result += "\n";
		
		// Get all complete lines in between
		for(int line = lo.y + 1; line < hi.y; ++line)
		{
			result += m_Document->get_line(line);
			result += "\n";
		}
		
		// Get the last line (from beginning to end position)
		xstring end_line = m_Document->get_line(hi.y);
		result += end_line.substr(0, size_t(hi.x));
		
		return result;
	}
}

void View::delete_selection_internal()
{
	Point lo, hi;
	if (!m_Document || !selection_bounds(lo, hi)) return;

	if (lo.y == hi.y)
	{
		xstring line_text = m_Document->get_line(lo.y);
		line_text.erase(size_t(lo.x), size_t(hi.x - lo.x));
		m_Document->set_line(size_t(lo.y), line_text);
	}
	else
	{
		xstring start_line = m_Document->get_line(lo.y);
		start_line = start_line.substr(0, size_t(lo.x));
		m_Document->set_line(size_t(lo.y), start_line);

		xstring end_line = m_Document->get_line(hi.y);
		end_line = end_line.substr(size_t(hi.x));
		m_Document->set_line(size_t(hi.y), end_line);

		// Drop every full line strictly between start and end. Each erase
		// shifts the rest up, so keep deleting at the same index.
		const int middle = hi.y - lo.y - 1;
		for (int i = 0; i < middle; ++i)
			m_Document->delete_line(size_t(lo.y + 1));
		m_Document->join_lines(size_t(lo.y));
	}

	m_Cursor         = lo;
	m_StartSelection = Point{-1,-1};
	m_EndSelection   = Point{-1,-1};
}

void View::on_delete_selection()
{
	Point lo, hi;
	if (!m_Document || !selection_bounds(lo, hi)) return;
	edit(lo.y, hi.y, [&]() { delete_selection_internal(); });
}

void View::on_backspace()
{
	if (!m_Document) return;
	Point lo, hi;
	if (selection_bounds(lo, hi))
	{
		on_delete_selection();
		return;
	}
	int first, last;
	if (m_Cursor.x > 0)
	{
		first = m_Cursor.y; last = m_Cursor.y;
	}
	else if (m_Cursor.y > 0)
	{
		first = m_Cursor.y - 1; last = m_Cursor.y;
	}
	else
	{
		return; // at the start of the document
	}
	edit(first, last, [&]() {
		if (m_Cursor.x > 0)
		{
			xstring line_text = m_Document->get_line(m_Cursor.y);
			line_text.erase(size_t(m_Cursor.x - 1), 1);
			m_Document->set_line(size_t(m_Cursor.y), line_text);
			move_cursor(-1, 0);
		}
		else
		{
			size_t prev_line_length =
				m_Document->get_line(size_t(m_Cursor.y - 1)).length();
			m_Document->join_lines(size_t(m_Cursor.y - 1));
			m_Cursor.y -= 1;
			m_Cursor.x = int(prev_line_length);
			ensure_cursor_visible();
		}
	});
}

void View::on_delete()
{
	if (!m_Document) return;
	Point lo, hi;
	if (selection_bounds(lo, hi))
	{
		on_delete_selection();
		return;
	}
	xstring line_text = m_Document->get_line(m_Cursor.y);
	int first, last;
	if (m_Cursor.x < int(line_text.length()))
	{
		first = m_Cursor.y; last = m_Cursor.y;
	}
	else if (m_Cursor.y + 1 < int(m_Document->get_line_count()))
	{
		first = m_Cursor.y; last = m_Cursor.y + 1;
	}
	else
	{
		return; // at end of document
	}
	edit(first, last, [&]() {
		xstring lt = m_Document->get_line(m_Cursor.y);
		if (m_Cursor.x < int(lt.length()))
		{
			lt.erase(size_t(m_Cursor.x), 1);
			m_Document->set_line(size_t(m_Cursor.y), lt);
		}
		else
		{
			m_Document->join_lines(size_t(m_Cursor.y));
		}
	});
}

void View::on_enter()
{
	if (!m_Document) return;
	Point lo, hi;
	const bool has_sel = selection_bounds(lo, hi);
	const int first = has_sel ? lo.y : m_Cursor.y;
	const int last  = has_sel ? hi.y : m_Cursor.y;
	edit(first, last, [&]() {
		if (has_sel)
			delete_selection_internal();
		xstring line_text = m_Document->get_line(m_Cursor.y);
		xstring new_line  = line_text.substr(size_t(m_Cursor.x));
		line_text         = line_text.substr(0, size_t(m_Cursor.x));
		m_Document->set_line(size_t(m_Cursor.y), line_text);
		m_Document->insert_line(size_t(m_Cursor.y + 1), new_line);
		m_Cursor.y += 1;
		m_Cursor.x = 0;
		ensure_cursor_visible();
	});
}

void View::on_tab()
{
	// Insert tab character at cursor position
	on_insert_text(xstring(1, '\t'));
}

size_t View::current_line_length() const
{
	if (!m_Document)
		return 0;
	if (m_Cursor.y < 0 || m_Cursor.y >= int(m_Document->get_line_count()))
		return 0;
	xstring line_text = m_Document->get_line(m_Cursor.y);
	return line_text.length();
}

void View::on_insert_text(const xstring& text)
{
	if (!m_Document) return;
	Point lo, hi;
	const bool has_sel = selection_bounds(lo, hi);
	const int first = has_sel ? lo.y : m_Cursor.y;
	const int last  = has_sel ? hi.y : m_Cursor.y;
	edit(first, last, [&]() {
		if (has_sel)
			delete_selection_internal();
		xstring line_text = m_Document->get_line(m_Cursor.y);
		const xstring head = line_text.substr(0, size_t(m_Cursor.x));
		const xstring tail = line_text.substr(size_t(m_Cursor.x));

		// Split incoming text on '\n' (tolerating CRLF) so a multi-line
		// paste becomes real document lines rather than embedded newlines.
		std::vector<xstring> pieces;
		size_t pos = 0;
		while (true)
		{
			size_t nl = text.find('\n', pos);
			xstring piece = (nl == std::string::npos)
				? text.substr(pos) : text.substr(pos, nl - pos);
			if (!piece.empty() && piece.back() == '\r') piece.pop_back();
			pieces.push_back(piece);
			if (nl == std::string::npos) break;
			pos = nl + 1;
		}

		if (pieces.size() == 1)
		{
			m_Document->set_line(size_t(m_Cursor.y), head + pieces[0] + tail);
			move_cursor(int(pieces[0].length()), 0);
			return;
		}

		m_Document->set_line(size_t(m_Cursor.y), head + pieces.front());
		for (size_t i = 1; i + 1 < pieces.size(); ++i)
			m_Document->insert_line(size_t(m_Cursor.y) + i, pieces[i]);
		const int last_y = m_Cursor.y + int(pieces.size()) - 1;
		m_Document->insert_line(size_t(last_y), pieces.back() + tail);
		m_Cursor         = Point{int(pieces.back().length()), last_y};
		m_StartSelection = Point{-1,-1};
		m_EndSelection   = Point{-1,-1};
		ensure_cursor_visible();
	});
}

void View::on_copy()
{
	Point lo, hi;
	if (!selection_bounds(lo, hi)) return;
	xstring text = get_selected_text();
	copy_to_clipboard(text);
}

void View::on_cut()
{
	on_copy();
	on_delete_selection();
}

void View::on_paste()
{
	// on_insert_text replaces any active selection itself, inside a single
	// undo entry — deleting it here first would cost a second undo step.
	xstring text = paste_from_clipboard();
	on_insert_text(text);
}


bool View::handle_mouse(const MouseEvent& e)
{
	if (!m_Document) return false;
	if (e.type != MouseEvent::PRESS && e.type != MouseEvent::DRAG)
		return false;
	if (e.button != 1 && e.type == MouseEvent::PRESS) return false;

	const Rect area = m_Window->get_client_rect();
	int rel_x = e.x - area.x;
	int rel_y = e.y - area.y;
	if (rel_y < 0) rel_y = 0;
	int line_index = rel_y + m_ScrollOffset.y;
	if (line_index < 0) line_index = 0;
	int last_line = std::max(0, int(m_Document->get_line_count()) - 1);
	if (line_index > last_line) line_index = last_line;

	xstring line_text = m_Document->get_line(line_index);
	const int target_visual = std::max(0, rel_x) + m_ScrollOffset.x;
	int logical_x = visual_to_logical(target_visual, line_text);
	if (logical_x < 0) logical_x = 0;
	if (logical_x > int(line_text.length())) logical_x = int(line_text.length());

	Point pos{logical_x, line_index};

	if (e.type == MouseEvent::PRESS)
	{
		m_Cursor = pos;
		m_StartSelection = pos;
		m_EndSelection   = pos; // empty selection until the user drags
	}
	else // DRAG
	{
		// If we somehow got a drag without a prior press (e.g., focus stolen),
		// treat the drag start as the current cursor.
		if (m_StartSelection.x < 0 || m_StartSelection.y < 0)
			m_StartSelection = m_Cursor;
		m_EndSelection = pos;
		m_Cursor = pos;
	}
	return true;
}

void View::handle_key(int key)
{
	if (!m_Document)
		return;
	
	if (key>=32 && key<=126) // Printable characters and tab
	{
		// Insert printable character at cursor position
		on_insert_text(xstring(1, char(key)));
		return;
	}

	#pragma region Static Locals
	static Key UP = get_key("KEY_UP");
	static Key DOWN = get_key("KEY_DOWN");
	static Key LEFT = get_key("KEY_LEFT");
	static Key RIGHT = get_key("KEY_RIGHT");
	static Key PAGEUP = get_key("KEY_PPAGE");
	static Key PAGEDOWN = get_key("KEY_NPAGE");
	static Key HOME = get_key("KEY_HOME");
	static Key END = get_key("KEY_END");
	static Key INSERT = get_key("KEY_IC");
	static Key DELETE = get_key("KEY_DC");
	static Key ENTER(10,"^J");
	static Key TAB(9,"^I");
	static Key CTRL_C(3,"^C");
	static Key CTRL_X(24,"^X");
	static Key CTRL_V(22,"^V");
	static Key BACKSPACE = get_key("KEY_BACKSPACE");
	static Key F1 = get_key("KEY_F(1)");
	static Key F2 = get_key("KEY_F(2)");
	static Key F3 = get_key("KEY_F(3)");
	static Key F4 = get_key("KEY_F(4)");
	static Key F5 = get_key("KEY_F(5)");
	static Key F6 = get_key("KEY_F(6)");
	static Key F7 = get_key("KEY_F(7)");
	static Key F8 = get_key("KEY_F(8)");
	static Key F9 = get_key("KEY_F(9)");
	static Key F10 = get_key("KEY_F(10)");
	static Key F11 = get_key("KEY_F(11)");
	static Key F12 = get_key("KEY_F(12)");
	static Key SHIFT_UP = get_key("KEY_SR");
	static Key SHIFT_DOWN = get_key("KEY_SF");
	static Key SHIFT_LEFT = get_key("KEY_SLEFT");
	static Key SHIFT_RIGHT = get_key("KEY_SRIGHT");
	static Key SHIFT_HOME = get_key("KEY_SHOME");
	static Key SHIFT_END = get_key("KEY_SEND");
	static Key SHIFT_DELETE = get_key("KEY_SDC");
	static Key SHIFT_F1 = get_key("KEY_F(13)");
	static Key SHIFT_F2 = get_key("KEY_F(14)");
	static Key SHIFT_F3 = get_key("KEY_F(15)");
	static Key SHIFT_F4 = get_key("KEY_F(16)");
	static Key SHIFT_F5 = get_key("KEY_F(17)");
	static Key SHIFT_F6 = get_key("KEY_F(18)");
	static Key SHIFT_F7 = get_key("KEY_F(19)");
	static Key SHIFT_F8 = get_key("KEY_F(20)");
	static Key SHIFT_F9 = get_key("KEY_F(21)");
	static Key SHIFT_F10 = get_key("KEY_F(22)");
	static Key SHIFT_F11 = get_key("KEY_F(23)");
	static Key SHIFT_F12 = get_key("KEY_F(24)");
	static Key CTRL_UP = get_key("kUP5");
	static Key CTRL_DOWN = get_key("kDN5");
	static Key CTRL_LEFT = get_key("kLFT5");
	static Key CTRL_RIGHT = get_key("kRIT5");
	static Key CTRL_PAGEUP = get_key("kPRV5");
	static Key CTRL_PAGEDOWN = get_key("kNXT5");
	static Key CTRL_HOME = get_key("kHOM5");
	static Key CTRL_END = get_key("kEND5");
	static Key CTRL_INSERT = get_key("kIC5");
	static Key CTRL_DELETE = get_key("kDC5");
	static Key CTRL_F1 = get_key("KEY_F(25)");
	static Key CTRL_F2 = get_key("KEY_F(26)");
	static Key CTRL_F3 = get_key("KEY_F(27)");
	static Key CTRL_F4 = get_key("KEY_F(28)");
	static Key CTRL_F5 = get_key("KEY_F(29)");
	static Key CTRL_F6 = get_key("KEY_F(30)");
	static Key CTRL_F7 = get_key("KEY_F(31)");
	static Key CTRL_F8 = get_key("KEY_F(32)");
	static Key CTRL_F9 = get_key("KEY_F(33)");
	static Key CTRL_F10 = get_key("KEY_F(34)");
	static Key CTRL_F11 = get_key("KEY_F(35)");
	static Key CTRL_F12 = get_key("KEY_F(36)");
	static Key ALT_UP = get_key("kUP3");
	static Key ALT_DOWN = get_key("kDN3");
	static Key ALT_LEFT = get_key("kLFT3");
	static Key ALT_RIGHT = get_key("kRIT3");
	static Key ALT_PAGEUP = get_key("kPRV3");
	static Key ALT_PAGEDOWN = get_key("kNXT3");
	static Key ALT_HOME = get_key("kHOM3");
	static Key ALT_END = get_key("kEND3");
	static Key ALT_INSERT = get_key("kIC3");
	static Key ALT_DELETE = get_key("kDC3");
	static Key ALT_F1 = get_key("KEY_F(49)");
	static Key ALT_F2 = get_key("KEY_F(50)");
	static Key ALT_F3 = get_key("KEY_F(51)");
	static Key ALT_F4 = get_key("KEY_F(52)");
	static Key ALT_F5 = get_key("KEY_F(53)");
	static Key ALT_F6 = get_key("KEY_F(54)");
	static Key ALT_F7 = get_key("KEY_F(55)");
	static Key ALT_F8 = get_key("KEY_F(56)");
	static Key ALT_F9 = get_key("KEY_F(57)");
	static Key ALT_F10 = get_key("KEY_F(58)");
	static Key ALT_F11 = get_key("KEY_F(59)");
	static Key ALT_F12 = get_key("KEY_F(60)");
	#pragma endregion Static Locals

	static const std::unordered_map<int,int> shift_key_map = {
		{SHIFT_UP.value(), UP.value()},
		{SHIFT_DOWN.value(), DOWN.value()},
		{SHIFT_LEFT.value(), LEFT.value()},
		{SHIFT_RIGHT.value(), RIGHT.value()},
		{SHIFT_HOME.value(), HOME.value()},
		{SHIFT_END.value(), END.value()},
		{SHIFT_DELETE.value(), DELETE.value()},
		{SHIFT_F1.value(), F1.value()},
		{SHIFT_F2.value(), F2.value()},
		{SHIFT_F3.value(), F3.value()},
		{SHIFT_F4.value(), F4.value()},
		{SHIFT_F5.value(), F5.value()},
		{SHIFT_F6.value(), F6.value()},
		{SHIFT_F7.value(), F7.value()},
		{SHIFT_F8.value(), F8.value()},
		{SHIFT_F9.value(), F9.value()},
		{SHIFT_F10.value(), F10.value()},
		{SHIFT_F11.value(), F11.value()},
		{SHIFT_F12.value(), F12.value()}
	};

	#define CHECK(K) if (key==K)
	
	{
		auto it=shift_key_map.find(key);
		if (it!=shift_key_map.end())
		{
			m_Shifted=true;
			key=it->second;
		}
	}

	//CHECK(SHIFT_DELETE)

	CHECK(UP) on_move_up();
	else CHECK(DOWN) on_move_down();
	else CHECK(LEFT) on_move_left();
	else CHECK(RIGHT) on_move_right();
	else CHECK(HOME) on_move_home();
	else CHECK(END) on_move_end();
	else CHECK(PAGEUP) on_page_up();
	else CHECK(PAGEDOWN) on_page_down();
	// Some terminals deliver raw DEL (127) or BS (8) instead of KEY_BACKSPACE.
	else if (key == BACKSPACE || key == 127 || key == 8) on_backspace();
	else CHECK(DELETE) on_delete();
	else CHECK(ENTER) on_enter();
	else CHECK(TAB) on_tab();
	else CHECK(CTRL_LEFT) on_move_word_left();
	else CHECK(CTRL_RIGHT) on_move_word_right();
	else CHECK(CTRL_HOME) on_move_begin_of_document();
	else CHECK(CTRL_END) on_move_end_of_document();
	else CHECK(CTRL_C) on_copy();
	else CHECK(CTRL_X) on_cut();
	else CHECK(CTRL_V) on_paste();
	else CHECK(F3)
	{
		if (!m_LastSearchTerm.empty())
			find_next(m_LastSearchTerm, m_LastSearchOptions);
	}

	#undef CHECK
	m_Shifted=false;
}
