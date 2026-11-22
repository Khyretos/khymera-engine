#include "kke/Text.h"
#include "kke/UserData.h"
#include "kke/ui/Page.h"

#include <gtest/gtest.h>

#include <filesystem>

TEST(Text, EqualsNoCaseIgnoresAsciiCaseAndNothingElse) {
    EXPECT_TRUE(kke::equalsNoCase("Vulkan", "vULKAN"));
    EXPECT_TRUE(kke::equalsNoCase("", ""));
    EXPECT_FALSE(kke::equalsNoCase("gl", "gles"));
    EXPECT_FALSE(kke::equalsNoCase("a-b", "a_b"));
}

TEST(UserData, TheFolderIsMadeAndEndsInASlash) {
    const std::string dir = kke::userDataFolder("kke_test_helpers");
    ASSERT_FALSE(dir.empty());
    EXPECT_EQ(dir.back(), '/');
    EXPECT_TRUE(std::filesystem::is_directory(dir));
}

TEST(UiValue, AValueKeepsItsKindAndComparesByContent) {
    kke::ui::Value a(std::string("x")), b("x"), c(1.0);
    EXPECT_EQ(a, b);
    EXPECT_NE(a, c);
}
