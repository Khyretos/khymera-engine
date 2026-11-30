#include "khy/VulkanLibrary.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <SDL3/SDL.h>

// P3: where a game takes Vulkan from on a Mac or an iPhone (MoltenVK in its
// own bundle), and that elsewhere nothing changes.

using namespace khy;

TEST(VulkanLibrary, MacBundleLooksInFrameworksFirst) {
    // SDL_GetBasePath() in a bundle: Contents/Resources/.
    const auto c = vulkanLibraryCandidates("/Applications/KK Demo.app/Contents/Resources/", "", VulkanLibraryPlatform::MacOS);
    ASSERT_GE(c.size(), 3u);
    EXPECT_EQ(c[0], "/Applications/KK Demo.app/Contents/Frameworks/libvulkan.1.dylib");
    EXPECT_EQ(c[1], "/Applications/KK Demo.app/Contents/Frameworks/libMoltenVK.dylib");
    EXPECT_EQ(c[2], "/Applications/KK Demo.app/Contents/Frameworks/MoltenVK.framework/MoltenVK");
}

TEST(VulkanLibrary, MacFolderLooksNextToTheGame) {
    // package.sh's folder: libMoltenVK.dylib beside the demos.
    const auto c = vulkanLibraryCandidates("/Users/kees/khymera-engine/", "", VulkanLibraryPlatform::MacOS);
    EXPECT_NE(std::find(c.begin(), c.end(), "/Users/kees/khymera-engine/libMoltenVK.dylib"), c.end());
}

TEST(VulkanLibrary, MacFolderByKindLooksInLib) {
    // A build tree or download sorted by kind: the game in games/, the libraries in lib/.
    const auto c = vulkanLibraryCandidates("/Users/kees/khymera-engine/games/", "", VulkanLibraryPlatform::MacOS);
    EXPECT_NE(std::find(c.begin(), c.end(), "/Users/kees/khymera-engine/lib/libMoltenVK.dylib"), c.end());
}

TEST(VulkanLibrary, IphoneLooksInTheBundlesFrameworks) {
    const auto c = vulkanLibraryCandidates("/var/containers/Bundle/Application/X/khy_demo.app/", "", VulkanLibraryPlatform::IOS);
    ASSERT_FALSE(c.empty());
    EXPECT_EQ(c[0], "/var/containers/Bundle/Application/X/khy_demo.app/Frameworks/MoltenVK.framework/MoltenVK");
}

TEST(VulkanLibrary, OtherPlatformsKeepTheSystemsLoader) {
    EXPECT_TRUE(vulkanLibraryCandidates("/opt/khy/", "", VulkanLibraryPlatform::Other).empty());
    EXPECT_TRUE(vulkanLibraryCandidates("", "", VulkanLibraryPlatform::MacOS).empty()); // no base path: nothing to look beside
}

TEST(VulkanLibrary, OverrideIsTheOnlyCandidate) {
    const auto c = vulkanLibraryCandidates("/x/", "/usr/lib/libvulkan.so.1", VulkanLibraryPlatform::MacOS);
    ASSERT_EQ(c.size(), 1u);
    EXPECT_EQ(c[0], "/usr/lib/libvulkan.so.1");
}

TEST(VulkanLibrary, ThisBuildKnowsItsPlatform) {
#if defined(__APPLE__)
    EXPECT_NE(vulkanLibraryPlatform(), VulkanLibraryPlatform::Other);
#else
    EXPECT_EQ(vulkanLibraryPlatform(), VulkanLibraryPlatform::Other);
#endif
}
