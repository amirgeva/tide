#pragma once

#include "types.h"
#include "window.h"
#include "doc.h"
#include "screen_buffer.h"
#include "find_dialog.h"
#include "lsp_client.h"

class View : public Drawable, public NamedObject
{
public:
	struct EditCommand
	{
		int                  first_line{0};
		std::vector<xstring> old_lines;
		std::vector<xstring> new_lines;
		Point                cursor_before;
		Point                cursor_after;
		Point                sel_start_before{-1,-1};
		Point                sel_end_before{-1,-1};
		Point                sel_start_after{-1,-1};
		Point                sel_end_after{-1,-1};
	};

private:
	WindowPtr			m_Window;
	DocumentPtr			m_Document;
	Point				m_ScrollOffset{0,0};
	Point				m_Cursor{0,0};
	mutable bool		m_Shifted{false};
	Point				m_StartSelection{-1,-1};
	Point				m_EndSelection{-1,-1};
	xstring				m_LastSearchTerm;
	FindOptions			m_LastSearchOptions;
	std::vector<EditCommand> m_UndoStack;
	std::vector<EditCommand> m_RedoStack;
	static constexpr size_t MAX_UNDO_DEPTH = 256;
	LspClient*           m_Lsp{nullptr};
	std::vector<SemanticToken> m_Tokens;

	int logical_to_visual(int x, const xstring& line_text) const;
	int visual_to_logical(int x, const xstring& line_text) const;
	void ensure_cursor_visible();

	size_t current_line_length() const;
	void move_cursor(int dx, int dy);
	void on_insert_text(const xstring& text);
	void on_move_left();
	void on_move_right();
	void on_move_up();
	void on_move_down();
	void on_page_up();
	void on_page_down();
	void on_move_home();
	void on_move_end();
	void on_move_word_right();
	void on_move_word_left();
	void on_move_begin_of_document();
	void on_move_end_of_document();


	void on_backspace();
	void on_delete();
	void on_enter();
	void on_tab();

	void on_copy();
	void on_cut();
	void on_paste();

	void on_delete_selection();
	xstring get_selected_text() const;
	// Ordered, non-empty selection bounds. Returns false when nothing is
	// selected. m_StartSelection is the anchor and m_EndSelection follows
	// the cursor, so they may be reversed for a leftward/upward selection;
	// this normalises without touching them (Shift+arrow must keep the anchor).
	bool selection_bounds(Point& lo, Point& hi) const;

	// Internal selection deletion that does NOT push an undo command. Callers
	// must already be inside an edit() scope so the surrounding command
	// captures the change.
	void delete_selection_internal();

	// Run `mutator` while recording an undo entry covering the line range
	// [first_line, last_line] (inclusive). Captures cursor/selection before
	// and after, then pushes the command to the undo stack.
	template<typename F>
	void edit(int first_line, int last_line, F mutator);

	void apply_command(const EditCommand& cmd, bool forward);
	void notify_lsp_changed();
	// didOpen + initial semantic-tokens request for the current document path.
	void lsp_open();
	void lsp_close(const path& p);
public:
	View(const WindowPtr& window, const DocumentPtr& document,
		LspClient* lsp = nullptr);
	~View() override;

	DocumentPtr get_document() const { return m_Document; }

	// Must be called after the document's path changes (Save As) so the LSP
	// session follows: closes `old_path` if it was open, opens the new one.
	// Stale tokens from the old path are dropped.
	void document_path_changed(const path& old_path);

	// Search forward from the current cursor for `needle`. On a hit, moves
	// the cursor to the end of the match, sets the selection over the match,
	// and scrolls into view. Returns true if a match was found (with wrap).
	bool find_next(const xstring& needle, const FindOptions& opts = FindOptions{});
	const xstring&    last_search_term()    const { return m_LastSearchTerm; }
	const FindOptions& last_search_options() const { return m_LastSearchOptions; }

	// Session persistence: where the user is in the file. set_view_position
	// clamps both points to the document (and the scroll to the cursor) so a
	// stale position from a file changed outside tide is still safe.
	Point cursor() const { return m_Cursor; }
	Point scroll_offset() const { return m_ScrollOffset; }
	void  set_view_position(Point cursor, Point scroll);

	bool can_undo() const { return !m_UndoStack.empty(); }
	bool can_redo() const { return !m_RedoStack.empty(); }
	void undo();
	void redo();

	virtual xstring get_name() const override;
	virtual void draw(ScreenBuffer& buf) const override;
	virtual void place_cursor() const override;
	virtual void handle_key(int key) override;
	virtual bool handle_mouse(const MouseEvent& e) override;
};

