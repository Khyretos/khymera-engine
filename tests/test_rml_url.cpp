// RmlUi read the "C" of a Windows path as a URL protocol and logged "Malformed protocol identifier" for
// every document, style sheet and image (build-setup/cmake/patch_rmlui.cmake). A drive letter is a path.
#include <RmlUi/Core/URL.h>
#include <gtest/gtest.h>

#include <string>

TEST(RmlUrl, AWindowsDriveLetterIsAPathNotAProtocol) {
    Rml::URL url;
    ASSERT_TRUE(url.SetURL("C:/game/ui/menu.rml"));
    EXPECT_EQ(url.GetPathedFileName(), "C:/game/ui/menu.rml");
    Rml::URL back;
    ASSERT_TRUE(back.SetURL("d:\\game\\ui\\menu.rml"));
    EXPECT_NE(back.GetPathedFileName().find("menu.rml"), std::string::npos);
}

TEST(RmlUrl, RealProtocolsAndPlainPathsStillParse) {
    Rml::URL web;
    ASSERT_TRUE(web.SetURL("http://example.com/a/b.rml"));
    EXPECT_EQ(web.GetProtocol(), "http");
    Rml::URL plain;
    ASSERT_TRUE(plain.SetURL("games/x/menu.rml"));
    EXPECT_EQ(plain.GetPathedFileName(), "games/x/menu.rml");
    Rml::URL bad;
    EXPECT_FALSE(bad.SetURL("ab:/x")) << "two letters before the colon is still a malformed protocol";
}
