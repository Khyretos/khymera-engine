#pragma once
// CSV tables (the editor's table view of a .csv, docs/EDITOR.md "Tables"): rows of text cells, comma or semicolon separated,
// "quoted, with a comma" and "" for a quote inside. Reading then writing a table gives back the same cells.
#include <string>
#include <vector>

namespace kke::csv {

using Table = std::vector<std::vector<std::string>>;

// The separator a file uses: ';' when its first line has more of them than commas, else ','.
char detectSeparator(const std::string& text);
// Reads text into rows. A blank last line is not a row. Quoted cells may hold the separator and line breaks.
Table parse(const std::string& text, char separator);
// Rows as text, each ending in a newline; a cell is quoted only when it needs to be.
std::string write(const Table& table, char separator);
// Every row padded with empty cells to the longest one's length.
size_t columns(const Table& table);

} // namespace kke::csv
