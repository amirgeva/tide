#include "doc.h"
#include <fstream>
#include <stdexcept>

Document::Document()
: m_Lines(1, "")
{
}

bool Document::load(const path& filepath)
{
	std::ifstream file(filepath);
	if (!file.is_open())
	{
		return false;
	}
	m_Path = filepath;
	m_Lines.clear();
	
	// Read the whole file, then split on '\n' ourselves. std::getline would
	// silently drop the final empty line that a trailing '\n' implies, so
	// every round-trip through the editor would strip the newline at EOF.
	std::string contents((std::istreambuf_iterator<char>(file)),
		std::istreambuf_iterator<char>());
	size_t pos = 0;
	std::string line;
	while (true)
	{
		size_t nl = contents.find('\n', pos);
		line = (nl == std::string::npos)
			? contents.substr(pos) : contents.substr(pos, nl - pos);
		if (!line.empty() && line.back() == '\r') line.pop_back(); // CRLF
		m_Lines.push_back(xstring(line));
		if (nl == std::string::npos) break;
		pos = nl + 1;
	}
	
	// Ensure there's at least one empty line if file is empty
	if (m_Lines.empty())
	{
		m_Lines.push_back(xstring());
	}
	
	m_Dirty = false;
	return true;
}

void Document::save_as(const path& filepath)
{
	path old_path = m_Path;
	m_Path = filepath;
	
	if (!save())
	{
		// Restore old path if save failed
		m_Path = old_path;
		throw std::runtime_error("Unable to create file: " + filepath.string());
	}
}

bool Document::save()
{
	if (m_Path.empty())
	{
		return false;
	}
	
	std::ofstream file(m_Path);
	if (!file.is_open())
	{
		return false;
	}
	
	for (size_t i = 0; i < m_Lines.size(); ++i)
	{
		file << m_Lines[i];
		if (i < m_Lines.size() - 1)
		{
			file << '\n';
		}
	}
	
	m_Dirty = false;
	return true;
}

const xstring& Document::get_line(size_t index) const
{
	if (index >= m_Lines.size())
	{
		throw std::out_of_range("Line index out of range");
	}
	return m_Lines[index];
}

size_t Document::get_line_count() const
{
	return m_Lines.size();
}

xstring Document::full_text() const
{
	xstring out;
	for (size_t i = 0; i < m_Lines.size(); ++i)
	{
		out += m_Lines[i];
		if (i + 1 < m_Lines.size()) out += '\n';
	}
	return out;
}

void Document::set_line(size_t index, const xstring& line)
{
	if (index >= m_Lines.size())
	{
		throw std::out_of_range("Line index out of range");
	}
	m_Lines[index] = line;
	m_Dirty = true;
}

void Document::join_lines(size_t index)
{
	if (index >= m_Lines.size())
	{
		throw std::out_of_range("Line index out of range");
	}
	
	if (index + 1 >= m_Lines.size())
	{
		// Nothing to join if this is the last line
		return;
	}
	
	// Append line index+1 to line index
	m_Lines[index] += m_Lines[index + 1];
	
	// Remove line index+1
	m_Lines.erase(m_Lines.begin() + index + 1);
	m_Dirty = true;
}

void Document::insert_line(size_t index, const xstring& line)
{
	if (index > m_Lines.size())
	{
		throw std::out_of_range("Line index out of range");
	}
	
	m_Lines.insert(m_Lines.begin() + index, line);
	m_Dirty = true;
}

void Document::delete_line(size_t index)
{
	if (index >= m_Lines.size())
	{
		throw std::out_of_range("Line index out of range");
	}

	m_Lines.erase(m_Lines.begin() + index);

	// Ensure there's always at least one line
	if (m_Lines.empty())
	{
		m_Lines.push_back(xstring());
	}
	m_Dirty = true;
}

void Document::replace_lines(size_t start, size_t count,
	const std::vector<xstring>& new_lines)
{
	if (start > m_Lines.size())
		throw std::out_of_range("replace_lines start out of range");
	size_t end = std::min(start + count, m_Lines.size());
	m_Lines.erase(m_Lines.begin() + start, m_Lines.begin() + end);
	m_Lines.insert(m_Lines.begin() + start, new_lines.begin(), new_lines.end());
	if (m_Lines.empty())
		m_Lines.push_back(xstring());
	m_Dirty = true;
}
