// khy/RmlPatch.h: the editor's UI tab saves its changes into .rml files by
// small edits, leaving the rest of the file as the person wrote it (158-12).
#include "khy/RmlPatch.h"

#include <gtest/gtest.h>

#include <string>

namespace {

const char* kPage = R"(<rml>
<head>
    <style> body { width: 100%; } </style>
</head>
<body>
    <!-- <div id="hud">a comment, not the element</div> -->
    <div id="hud" class="panel">
        <p id="score" style="color: #fff;">Score 0</p>
        <img id="icon" src="a.png"/>
        <div><div>nested</div></div>
    </div>
</body>
</rml>
)";

} // namespace

TEST(RmlPatch, FindsTheElementByIdPastCommentsAndNestedTags) {
    const std::string t = kPage;
    khy::rmlpatch::Found f;
    ASSERT_TRUE(khy::rmlpatch::find(t, "hud", f));
    EXPECT_EQ(f.line, 7);
    EXPECT_FALSE(f.selfClosing);
    EXPECT_EQ(t.substr(f.closeStart, f.closeEnd - f.closeStart), "</div>");
    EXPECT_NE(t.substr(f.openEnd, f.closeStart - f.openEnd).find("nested"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::find(t, "icon", f));
    EXPECT_TRUE(f.selfClosing);
    ASSERT_TRUE(khy::rmlpatch::find(t, "", f)); // <body>
    EXPECT_EQ(f.line, 5);
    EXPECT_FALSE(khy::rmlpatch::find(t, "missing", f));
    EXPECT_FALSE(khy::rmlpatch::find(t, "hu", f)); // whole ids only
}

TEST(RmlPatch, StyleIsReplacedAddedOrTakenOutAndTheRestStays) {
    std::string t = kPage;
    ASSERT_TRUE(khy::rmlpatch::setStyle(t, "score", "color", "#f00"));
    EXPECT_NE(t.find(R"(<p id="score" style="color: #f00;">Score 0</p>)"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::setStyle(t, "score", "left", "12dp"));
    EXPECT_NE(t.find(R"(style="color: #f00; left: 12dp;")"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::setStyle(t, "score", "color", ""));
    EXPECT_NE(t.find(R"(style="left: 12dp;")"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::setStyle(t, "hud", "top", "4dp")); // no style attribute yet
    EXPECT_NE(t.find(R"(<div id="hud" class="panel" style="top: 4dp;">)"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::setStyle(t, "icon", "width", "32dp")); // self-closing
    EXPECT_NE(t.find(R"(<img id="icon" src="a.png" style="width: 32dp;" />)"), std::string::npos);
    EXPECT_NE(t.find("<!-- <div id=\"hud\">a comment, not the element</div> -->"), std::string::npos);
    EXPECT_EQ(khy::rmlpatch::styleValue("color: #fff; left : 3dp", "left"), "3dp");
    EXPECT_EQ(khy::rmlpatch::styleValue("color: #fff;", "top"), "");
}

TEST(RmlPatch, TextAndNewChildrenGoInsideTheRightElement) {
    std::string t = kPage;
    ASSERT_TRUE(khy::rmlpatch::setInner(t, "score", khy::rmlpatch::escapeText("Score <10> & up")));
    EXPECT_NE(t.find(R"(<p id="score" style="color: #fff;">Score &lt;10&gt; &amp; up</p>)"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::appendChild(t, "hud", R"(<button id="go">Go</button>)"));
    const size_t go = t.find(R"(        <button id="go">Go</button>)");
    ASSERT_NE(go, std::string::npos);
    khy::rmlpatch::Found f;
    ASSERT_TRUE(khy::rmlpatch::find(t, "hud", f));
    EXPECT_GT(go, f.openEnd);
    EXPECT_LT(go, f.closeStart);
    ASSERT_TRUE(khy::rmlpatch::appendChild(t, "", R"(<div id="new"/>)"));
    EXPECT_NE(t.find("    <div id=\"new\"/>\n</body>"), std::string::npos);
    ASSERT_TRUE(khy::rmlpatch::appendChild(t, "icon", "<span>x</span>")); // opens a self-closing parent
    EXPECT_NE(t.find(R"(<img id="icon" src="a.png">)"), std::string::npos);
    EXPECT_NE(t.find("</img>"), std::string::npos);
}

// G545: the UI view drags a style number and keeps its unit; a word stays a text field.
TEST(RmlPatch, AStyleNumberKeepsItsUnit) {
    float v = 0.0f;
    std::string unit;
    ASSERT_TRUE(khy::rmlpatch::styleNumber("24dp", &v, &unit));
    EXPECT_FLOAT_EQ(v, 24.0f);
    EXPECT_EQ(unit, "dp");
    ASSERT_TRUE(khy::rmlpatch::styleNumber(" -3.5px ", &v, &unit));
    EXPECT_FLOAT_EQ(v, -3.5f);
    EXPECT_EQ(unit, "px");
    ASSERT_TRUE(khy::rmlpatch::styleNumber("50%", &v, &unit));
    EXPECT_EQ(unit, "%");
    ASSERT_TRUE(khy::rmlpatch::styleNumber("0.8", &v, &unit));
    EXPECT_FLOAT_EQ(v, 0.8f);
    EXPECT_EQ(unit, "");
    EXPECT_FALSE(khy::rmlpatch::styleNumber("auto", &v, &unit));
    EXPECT_FALSE(khy::rmlpatch::styleNumber("10px 4px", &v, &unit));
    EXPECT_FALSE(khy::rmlpatch::styleNumber("", &v, &unit));
}
