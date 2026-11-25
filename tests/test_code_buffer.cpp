// The in-game code editor's text buffer (kke/CodeBuffer.h): typing, deleting, indent, movement, undo.
#include "kke/CodeBuffer.h"

#include <gtest/gtest.h>

using kke::CodeBuffer;

TEST(CodeBuffer, TypeAndNewlineKeepIndent) {
    CodeBuffer b;
    b.insert("if x then");
    b.newline();
    EXPECT_EQ(b.cursorLine(), 1u);
    EXPECT_EQ(b.cursorCol(), 4u); // one level deeper after "then"
    b.insert("y = 1");
    b.newline();
    EXPECT_EQ(b.cursorCol(), 4u); // same indent as the line above
    EXPECT_EQ(b.text(), "if x then\n    y = 1\n    ");
    EXPECT_TRUE(b.dirty());
}

TEST(CodeBuffer, BackspaceTakesAnIndentAndJoinsLines) {
    CodeBuffer b;
    b.setText("a\n        b");
    b.moveTo(1, 8);
    b.backspace(); // 8 spaces: one level of 4 goes
    EXPECT_EQ(b.line(1), "    b");
    b.moveTo(1, 0);
    b.backspace(); // joins with the line above
    EXPECT_EQ(b.lineCount(), 1u);
    EXPECT_EQ(b.line(0), "a    b");
    EXPECT_EQ(b.cursorCol(), 1u);
}

TEST(CodeBuffer, MovementKeepsColumnAndStopsBetweenCharacters) {
    CodeBuffer b;
    b.setText("hello world\nhi\nthird line");
    b.moveTo(0, 8);
    b.down(); // short line: clamps
    EXPECT_EQ(b.cursorCol(), 2u);
    b.down(); // the wanted column comes back
    EXPECT_EQ(b.cursorCol(), 8u);
    b.setText("a\xC3\xA9" "b"); // a, e-acute (2 bytes), b
    b.moveTo(0, 2);              // inside the e-acute: moves back to its start
    EXPECT_EQ(b.cursorCol(), 1u);
    b.right();
    EXPECT_EQ(b.cursorCol(), 3u);
    b.left();
    EXPECT_EQ(b.cursorCol(), 1u);
    b.end();
    EXPECT_EQ(b.cursorCol(), 4u);
}

TEST(CodeBuffer, HomeGoesToTheFirstNonBlankThenTheStart) {
    CodeBuffer b;
    b.setText("    x = 1");
    b.end();
    b.home();
    EXPECT_EQ(b.cursorCol(), 4u);
    b.home();
    EXPECT_EQ(b.cursorCol(), 0u);
}

TEST(CodeBuffer, UndoAndRedoWholeInserts) {
    CodeBuffer b;
    b.setText("one");
    b.end();
    b.insert(" two\nthree"); // one undo step
    EXPECT_EQ(b.text(), "one two\nthree");
    b.undo();
    EXPECT_EQ(b.text(), "one");
    EXPECT_FALSE(b.dirty());
    b.redo();
    EXPECT_EQ(b.text(), "one two\nthree");
    EXPECT_TRUE(b.dirty());
    b.markSaved();
    EXPECT_FALSE(b.dirty());
    b.backspace();
    EXPECT_TRUE(b.dirty());
}

TEST(CodeBuffer, TabsBecomeSpacesAndDeleteLine) {
    CodeBuffer b;
    b.insert("ab");
    b.tab();
    EXPECT_EQ(b.line(0), "ab  "); // up to the next multiple of 4
    b.setText("x\ny\nz");
    b.moveTo(1, 0);
    b.deleteLine();
    EXPECT_EQ(b.text(), "x\nz");
    b.setText("only");
    b.deleteLine();
    EXPECT_EQ(b.text(), "");
}

TEST(CodeBuffer, DelJoinsAndCrLfIsRead) {
    CodeBuffer b;
    b.setText("a\r\nb\r\n");
    EXPECT_EQ(b.lineCount(), 3u);
    EXPECT_EQ(b.line(0), "a");
    b.end();
    b.del();
    EXPECT_EQ(b.line(0), "ab");
    b.pageDown(10);
    EXPECT_EQ(b.cursorLine(), b.lineCount() - 1);
    b.pageUp(10);
    EXPECT_EQ(b.cursorLine(), 0u);
}
