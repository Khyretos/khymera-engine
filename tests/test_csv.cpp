#include "khy/Csv.h"

#include <gtest/gtest.h>

using namespace khy::csv;

TEST(Csv, ReadsQuotesSeparatorsAndLineBreaks) {
    const Table t = parse("name,note\n\"Smith, J\",\"say \"\"hi\"\"\"\nplain,\"two\nlines\"\n", ',');
    ASSERT_EQ(t.size(), 3u);
    EXPECT_EQ(t[1][0], "Smith, J");
    EXPECT_EQ(t[1][1], "say \"hi\"");
    EXPECT_EQ(t[2][1], "two\nlines");
}

TEST(Csv, WritingGivesBackTheSameCells) {
    const Table t = parse("a;b;c\n1;\"x;y\";\n", ';');
    ASSERT_EQ(t.size(), 2u);
    EXPECT_EQ(t[1].size(), 3u);
    EXPECT_EQ(t[1][2], "");
    EXPECT_EQ(parse(write(t, ';'), ';'), t);
    EXPECT_EQ(detectSeparator("a;b;c\n1,2"), ';');
    EXPECT_EQ(detectSeparator("a,b\n"), ',');
    EXPECT_EQ(columns(parse("a,b,c\n1\n", ',')), 3u);
}

TEST(Csv, ACarriageReturnLineEndingAndNoFinalNewlineBothWork) {
    const Table t = parse("a,b\r\n1,2", ',');
    ASSERT_EQ(t.size(), 2u);
    EXPECT_EQ(t[1][1], "2");
    EXPECT_TRUE(parse("", ',').empty());
}

// R52: the table window showed a short row by adding empty cells to it, so a Save changed rows nobody touched.
TEST(Csv, LookingAtAShortRowDoesNotMakeItLonger) {
    Table t = parse("a,b,c\n1\n", ',');
    EXPECT_EQ(cell(t, 1, 2), "");
    EXPECT_EQ(cell(t, 9, 9), "");
    EXPECT_EQ(write(t, ','), "a,b,c\n1\n");
    const std::string line(2000, 'x'); // a dialogue line: longer than the 512 bytes a cell was cut off at
    setCell(t, 1, 1, line);
    EXPECT_EQ(t[1].size(), 2u);
    EXPECT_EQ(cell(parse(write(t, ','), ','), 1, 1), line);
}
