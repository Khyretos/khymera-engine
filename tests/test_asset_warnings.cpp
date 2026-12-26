// Task 46c: a missing asset is reported once, kept for the on-screen banner, and written to the log in the words the capture check reads.
#include "khy/AssetWarnings.h"
#include "khy/modules/AssetWarningModule.h"

#include <gtest/gtest.h>

#include <string>

using namespace khy;

TEST(AssetWarnings, ReportedOnceKeptInOrderAndClearable) {
    // Run inside a download (Windows), LEFT_OUT.txt names ual2 and it would show no banner: not what is asked here.
    const std::vector<std::string> before = assetwarn::leftOut();
    assetwarn::setLeftOut({});
    assetwarn::clear();
    EXPECT_TRUE(assetwarn::messages().empty());
    EXPECT_EQ(assetwarn::bannerText(), "");
    assetwarn::report("ual2", "UAL2.fbx not found: climbs and vaults use stand-in poses");
    assetwarn::report("ual2", "the same id again, ignored");
    assetwarn::report("model", "SM_Prop_Crate_01 not found");
    const auto list = assetwarn::messages();
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0], "UAL2.fbx not found: climbs and vaults use stand-in poses");
    const std::string banner = assetwarn::bannerText();
    EXPECT_EQ(banner.find("MISSING ASSETS"), 0u);
    EXPECT_NE(banner.find("stand-in poses"), std::string::npos);
    EXPECT_NE(banner.find("SM_Prop_Crate_01"), std::string::npos);
    assetwarn::clear();
    EXPECT_EQ(assetwarn::bannerText(), "");
    assetwarn::setLeftOut(before);
}

TEST(AssetWarnings, APackTheDownloadLeavesOutOnPurposeShowsNoBanner) {
    const std::vector<std::string> before = assetwarn::leftOut();
    assetwarn::clear();
    assetwarn::setLeftOut({ "ual1", "ual2" });
    assetwarn::report("ual2", "UAL2.fbx not found: climbs and vaults use stand-in poses");
    EXPECT_EQ(assetwarn::bannerText(), "") << "left out on purpose: a log line only";
    assetwarn::report("model", "SM_Prop_Crate_01 not found");
    EXPECT_NE(assetwarn::bannerText().find("SM_Prop_Crate_01"), std::string::npos) << "a file that should be there still shows";
    assetwarn::setLeftOut(before);
    assetwarn::clear();
}

TEST(AssetWarnings, TheBannerPageShowsEveryLineAndEscapesMarkup) {
    EXPECT_EQ(AssetWarningModule::markupFor(""), "") << "nothing missing: no page";
    const std::string page = AssetWarningModule::markupFor("MISSING ASSETS: x\nA <b> & B");
    EXPECT_NE(page.find("MISSING ASSETS: x"), std::string::npos);
    EXPECT_NE(page.find("A &lt;b&gt; &amp; B"), std::string::npos) << page;
    EXPECT_EQ(page.find("<b>"), std::string::npos);
}
