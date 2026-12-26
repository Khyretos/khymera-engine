# khy/CodeBuffer.h

A small text editor's buffer (task 230): lines, a cursor, typing, deleting, auto-indent, undo. No drawing and no input devices: the in-game code editor (khy/modules/InGameCodeModule.h) feeds it keys, typed text and controller buttons. Columns count bytes but the cursor only stops between UTF-8 characters. Tested in tests/test_code_buffer.cpp.

- `class CodeBuffer`: A text buffer with a cursor (see the top of this file).
- `void setText(const std::string& text)`: Replaces everything (the cursor goes to the start, undo history is cleared, not dirty).
- `std::string text() const`: The whole text, lines joined with \n (a final newline is kept).
- `size_t lineCount() const`: How many lines there are (at least one).
- `const std::string& line(size_t index) const`: One line's text, without its newline; `index` must be below lineCount().
- `size_t cursorLine() const`: The cursor: 0-based line and byte column.
- `size_t cursorCol() const`: The cursor's byte column in its line.
- `void moveTo(size_t line, size_t col)`: Puts it there (clamped to the text).
- `void insert(const std::string& text)`: Types text at the cursor; "\n" starts a new line like newline() does, "\t" becomes spaces.
- `void newline()`: Enter: a new line indented like this one, and one level deeper after then, do, else, repeat, { or function(...).
- `void backspace()`: Backspace: deletes the character before the cursor (a whole indent level inside leading blanks), or joins the line to the one above.
- `void del()`: Delete: deletes the character after the cursor, or joins the next line to this one.
- `void deleteLine()`: Deletes the cursor's line (the last one left is emptied instead).
- `void tab()`: Tab: spaces up to the next multiple of `indentWidth`.
- `void left()`: Moves the cursor one character, one line, to the line's ends or a page; the column up and down keep is remembered.
- `void right()`: One character right, or to the start of the next line.
- `void up()`: One line up (on the first line: to its start).
- `void down()`: One line down (on the last line: to its end).
- `void home()`: first non-blank, then the line start
- `void end()`: To the end of the line.
- `void pageUp(size_t lines)`: Up `lines` lines, stopping at the first.
- `void pageDown(size_t lines)`: Down `lines` lines, stopping at the last.
- `void undo()`: One step back or forward through the edits (a whole insert is one step).
- `void redo()`: Redoes the last undone step.
- `bool canUndo() const`: Whether there is a step to undo or redo.
- `bool canRedo() const`: Whether there is a step to redo.
- `bool dirty() const`: Changed since setText or markSaved.
- `void markSaved()`: The text now counts as saved: not dirty until it differs again.
- `unsigned serial() const`: Changes at every edit or move that matters to a view.
