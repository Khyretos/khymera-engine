# khy/Csv.h

CSV tables (the editor's table view of a .csv, docs/EDITOR.md "Tables"): rows of text cells, comma or semicolon separated, "quoted, with a comma" and "" for a quote inside. Reading then writing a table gives back the same cells.

- `char detectSeparator(const std::string& text)`: The separator a file uses: ';' when its first line has more of them than commas, else ','.
- `Table parse(const std::string& text, char separator)`: Reads text into rows. A blank last line is not a row. Quoted cells may hold the separator and line breaks.
- `std::string write(const Table& table, char separator)`: Rows as text, each ending in a newline; a cell is quoted only when it needs to be.
- `size_t columns(const Table& table)`: Every row padded with empty cells to the longest one's length.
- `const std::string& cell(const Table& table, size_t row, size_t column)`: The cell's text, "" where a row is shorter than that (R52: looking at a table must not change it).
- `void setCell(Table& table, size_t row, size_t column, std::string text)`: Writes a cell, the row made longer only as far as it needs.
