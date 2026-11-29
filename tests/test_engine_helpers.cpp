#include "khy/Text.h"
#include "khy/UserData.h"
#include "khy/ui/Page.h"

#include <gtest/gtest.h>

#include <filesystem>

TEST(Text, EqualsNoCaseIgnoresAsciiCaseAndNothingElse) {
    EXPECT_TRUE(khy::equalsNoCase("Vulkan", "vULKAN"));
    EXPECT_TRUE(khy::equalsNoCase("", ""));
    EXPECT_FALSE(khy::equalsNoCase("gl", "gles"));
    EXPECT_FALSE(khy::equalsNoCase("a-b", "a_b"));
}

TEST(UserData, TheFolderIsMadeAndEndsInASlash) {
    const std::string dir = khy::userDataFolder("khy_test_helpers");
    ASSERT_FALSE(dir.empty());
    EXPECT_EQ(dir.back(), '/');
    EXPECT_TRUE(std::filesystem::is_directory(dir));
}

TEST(UiValue, AValueKeepsItsKindAndComparesByContent) {
    khy::ui::Value a(std::string("x")), b("x"), c(1.0);
    EXPECT_EQ(a, b);
    EXPECT_NE(a, c);
}
