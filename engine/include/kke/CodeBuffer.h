#pragma once
// A small text editor's buffer (task 230): lines, a cursor, typing, deleting, auto-indent, undo. No drawing and no input
// devices: the in-game code editor (kke/modules/InGameCodeModule.h) feeds it keys, typed text and controller buttons.
// Columns count bytes but the cursor only stops between UTF-8 characters. Tested in tests/test_code_buffer.cpp.
#include <cstddef>
#include <string>
#include <vector>

namespace kke {

// A text buffer with a cursor (see the top of this file).
class CodeBuffer {
public:
    // Replaces everything (the cursor goes to the start, undo history is cleared, not dirty).
    void setText(const std::string& text);
    // The whole text, lines joined with \n (a final newline is kept).
    std::string text() const;
    // How many lines there are (at least one).
    size_t lineCount() const { return m_lines.size(); }
    // One line's text, without its newline; `index` must be below lineCount().
    const std::string& line(size_t index) const { return m_lines[index]; }

    // The cursor: 0-based line and byte column.
    size_t cursorLine() const { return m_line; }
    // The cursor's byte column in its line.
    size_t cursorCol() const { return m_col; }
    // Puts it there (clamped to the text).
    void moveTo(size_t line, size_t col);

    // Types text at the cursor; "\n" starts a new line like newline() does, "\t" becomes spaces.
    void insert(const std::string& text);
    // Enter: a new line indented like this one, and one level deeper after then, do, else, repeat, { or function(...).
    void newline();
    // Backspace: deletes the character before the cursor (a whole indent level inside leading blanks), or joins the line to the one above.
    void backspace();
    // Delete: deletes the character after the cursor, or joins the next line to this one.
    void del();
    // Deletes the cursor's line (the last one left is emptied instead).
    void deleteLine();
    // Tab: spaces up to the next multiple of `indentWidth`.
    void tab();

    // Moves the cursor one character, one line, to the line's ends or a page; the column up and down keep is remembered.
    void left();
    // One character right, or to the start of the next line.
    void right();
    // One line up (on the first line: to its start).
    void up();
    // One line down (on the last line: to its end).
    void down();
    void home(); // first non-blank, then the line start
    // To the end of the line.
    void end();
    // Up `lines` lines, stopping at the first.
    void pageUp(size_t lines);
    // Down `lines` lines, stopping at the last.
    void pageDown(size_t lines);

    // One step back or forward through the edits (a whole insert is one step).
    void undo();
    // Redoes the last undone step.
    void redo();
    // Whether there is a step to undo or redo.
    bool canUndo() const { return !m_undo.empty(); }
    // Whether there is a step to redo.
    bool canRedo() const { return !m_redo.empty(); }
    // Changed since setText or markSaved.
    bool dirty() const { return m_dirty; }
    // The text now counts as saved: not dirty until it differs again.
    void markSaved();
    // Changes at every edit or move that matters to a view.
    unsigned serial() const { return m_serial; }

    static constexpr size_t indentWidth = 4;

private:
    // The lines and the cursor before an edit (one undo step).
    struct Snapshot {
        std::vector<std::string> lines;
        size_t line = 0, col = 0;
    };
    // Saves the state for undo (up to 200 steps) and clears redo.
    void remember();
    // After a change: updates dirty (for an edit) and bumps serial().
    void touched(bool edit);
    // Keeps the cursor inside the text and off the middle of a UTF-8 character.
    void clampCol();
    // The column of the UTF-8 character before `col` in `s`.
    size_t prevChar(const std::string& s, size_t col) const;
    // The column after the UTF-8 character at `col` in `s`.
    size_t nextChar(const std::string& s, size_t col) const;

    std::vector<std::string> m_lines{ std::string() };
    size_t m_line = 0, m_col = 0;
    size_t m_wantCol = 0; // the column up and down try to keep
    std::vector<Snapshot> m_undo, m_redo;
    bool m_dirty = false;
    unsigned m_serial = 1;
    std::string m_savedText;
};

} // namespace kke
