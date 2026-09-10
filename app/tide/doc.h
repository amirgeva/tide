#pragma once

#include "types.h"

class Document
{
	path					m_Path;
	std::vector<xstring>	m_Lines;
	bool					m_Dirty{false};
public:
	Document();

	path get_path() const { return m_Path; }
	// True once any mutator has run since the last load()/successful save().
	bool is_dirty() const { return m_Dirty; }
	void set_dirty(bool v) { m_Dirty = v; }

	bool load(const path& filepath);
	void save_as(const path& filepath);
	bool save();

	const xstring& get_line(size_t index) const;
	size_t get_line_count() const;
	// Concatenates all lines with `\n` separators (no trailing newline).
	// Used to feed the full document body to the LSP.
	xstring full_text() const;
	void set_line(size_t index, const xstring& line);
	
	// Appends line index+1 to line index, and removes line index+1
	void join_lines(size_t index);
	void insert_line(size_t index, const xstring& line);
	void delete_line(size_t index);

	// Replace `count` consecutive lines starting at `start` with the contents
	// of `new_lines`. The result is atomically equivalent to deleting the
	// range and inserting the new lines in its place. Used by the undo/redo
	// engine.
	void replace_lines(size_t start, size_t count, const std::vector<xstring>& new_lines);
};


typedef std::shared_ptr<Document> DocumentPtr;
