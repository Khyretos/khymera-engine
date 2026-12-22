#include "khy/Csv.h"

#include <algorithm>
#include <utility>

namespace khy::csv {

char detectSeparator(const std::string& text) {
    const size_t eol = text.find('\n');
    const std::string first = text.substr(0, eol);
    return std::count(first.begin(), first.end(), ';') > std::count(first.begin(), first.end(), ',') ? ';' : ',';
}

Table parse(const std::string& text, char sep) {
    Table rows;
    std::vector<std::string> row;
    std::string cell;
    bool quoted = false, any = false;
    auto endCell = [&] {
        row.push_back(std::move(cell));
        cell.clear();
    };
    auto endRow = [&] {
        endCell();
        rows.push_back(std::move(row));
        row.clear();
        any = false;
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    cell += '"';
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                cell += c;
            }
            continue;
        }
        if (c == '"' && cell.empty()) {
            quoted = true;
            any = true;
        } else if (c == sep) {
            endCell();
            any = true;
        } else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            endRow();
        } else {
            cell += c;
            any = true;
        }
    }
    if (any || !cell.empty() || !row.empty()) endRow(); // the last line had no newline
    return rows;
}

std::string write(const Table& table, char sep) {
    std::string out;
    for (const auto& row : table) {
        for (size_t i = 0; i < row.size(); ++i) {
            if (i) out += sep;
            const std::string& c = row[i];
            if (c.find_first_of(std::string("\"\r\n") + sep) == std::string::npos) {
                out += c;
                continue;
            }
            out += '"';
            for (char ch : c) {
                if (ch == '"') out += '"';
                out += ch;
            }
            out += '"';
        }
        out += '\n';
    }
    return out;
}

size_t columns(const Table& table) {
    size_t n = 0;
    for (const auto& r : table) n = std::max(n, r.size());
    return n;
}

const std::string& cell(const Table& table, size_t row, size_t column) {
    static const std::string none;
    return row < table.size() && column < table[row].size() ? table[row][column] : none;
}

void setCell(Table& table, size_t row, size_t column, std::string text) {
    if (row >= table.size()) return;
    if (column >= table[row].size()) table[row].resize(column + 1);
    table[row][column] = std::move(text);
}

} // namespace khy::csv
