#include "kke/Csv.h"

#include <gtest/gtest.h>

using namespace kke::csv;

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
