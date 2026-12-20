// G876: tunables by name (khy/SettingRefs.h), so a game sets its player's walk and eyes from a data file or Lua instead of
// its own C++.

#include "khy/FirstPersonBody.h"
#include "khy/SettingRefs.h"

#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

namespace {

struct Thing {
    float speed = 3.0f;
    bool on = true;
    int count = 2;
};

std::vector<khy::SettingRef> refsOf(Thing& t) {
    std::vector<khy::SettingRef> r(3);
    r[0].key = "speed";
    r[0].number = &t.speed;
    r[1].key = "on";
    r[1].flag = &t.on;
    r[2].key = "group.count";
    r[2].whole = &t.count;
    return r;
}

} // namespace

TEST(SettingRefs, AFileSetsWhatItNamesAndSaysWhatItSkipped) {
    Thing t;
    std::string skipped = "unset";
    ASSERT_TRUE(khy::settingRefsFromJson(R"({ "speed": 5.5, "group.count": 4, "on": 1, "nope": true })", refsOf(t), &skipped));
    EXPECT_FLOAT_EQ(t.speed, 5.5f);
    EXPECT_EQ(t.count, 4);
    EXPECT_TRUE(t.on) << "a number where an on/off goes is skipped";
    EXPECT_NE(skipped.find("on"), std::string::npos);
    EXPECT_NE(skipped.find("nope"), std::string::npos);
    EXPECT_EQ(skipped.find("speed"), std::string::npos);
    EXPECT_FALSE(khy::settingRefsFromJson("[1, 2]", refsOf(t)));
    EXPECT_FALSE(khy::settingRefsFromJson("{ broken", refsOf(t)));
}

TEST(SettingRefs, ValuesGoThroughTheFileUnchanged) {
    Thing a;
    a.speed = 7.25f;
    a.on = false;
    a.count = 9;
    const std::string file = khy::settingRefsToJson(refsOf(a));
    Thing b;
    std::string skipped = "unset";
    ASSERT_TRUE(khy::settingRefsFromJson(file, refsOf(b), &skipped));
    EXPECT_EQ(skipped, "");
    EXPECT_FLOAT_EQ(b.speed, 7.25f);
    EXPECT_FALSE(b.on);
    EXPECT_EQ(b.count, 9);
}

TEST(SettingRefs, LaterKeysGoOverEarlierOnes) {
    const std::string merged = khy::mergeJsonObjects(R"({ "speed": 1, "on": true })", R"({ "speed": 2 })");
    Thing t;
    ASSERT_TRUE(khy::settingRefsFromJson(merged, refsOf(t)));
    EXPECT_FLOAT_EQ(t.speed, 2.0f);
    EXPECT_TRUE(t.on);
    EXPECT_NE(khy::mergeJsonObjects("", R"({ "speed": 2 })").find("\"speed\""), std::string::npos) << "into nothing";
    EXPECT_EQ(khy::mergeJsonObjects(R"({ "on": true })", "not json"), R"({ "on": true })") << "not an object: unchanged";
}

TEST(SettingRefs, TheFirstPersonEyesHaveEveryFieldOnceWithThePrefix) {
    khy::FirstPersonBody::Settings s;
    const std::vector<khy::SettingRef> refs = khy::FirstPersonBody::settingRefs(s, "firstPerson.");
    std::set<std::string> keys;
    for (const khy::SettingRef& r : refs) {
        EXPECT_EQ(r.key.rfind("firstPerson.", 0), 0u) << r.key;
        EXPECT_EQ(int(r.number != nullptr) + int(r.flag != nullptr) + int(r.whole != nullptr), 1) << r.key;
        EXPECT_TRUE(keys.insert(r.key).second) << "twice: " << r.key;
    }
    EXPECT_EQ(refs.size(), 8u);
    ASSERT_TRUE(khy::settingRefsFromJson(R"({ "firstPerson.forward": 0.1, "firstPerson.foldNeck": false })", refs));
    EXPECT_FLOAT_EQ(s.forward, 0.1f);
    EXPECT_FALSE(s.foldNeck);
}

// The kinds are strict both ways: a whole number takes no fraction, an on/off no number, a number takes a whole one; a ref that
// points at nothing is never written and never set; an unknown name finds nothing.
TEST(SettingRefs, EachKindTakesOnlyItsOwnValuesAndAnEmptyRefIsLeftOut) {
    Thing t;
    std::vector<khy::SettingRef> refs = refsOf(t);
    EXPECT_EQ(khy::findSettingRef(refs, "group.count"), &refs[2]);
    EXPECT_EQ(khy::findSettingRef(refs, "count"), nullptr) << "the prefix is part of the name";
    khy::SettingRef empty;
    empty.key = "nothing";
    refs.push_back(empty);
    std::string skipped;
    ASSERT_TRUE(khy::settingRefsFromJson(R"({ "group.count": 2.5, "speed": 6, "nothing": 1 })", refs, &skipped));
    EXPECT_EQ(t.count, 2) << "2.5 is no whole number";
    EXPECT_FLOAT_EQ(t.speed, 6.0f) << "a whole number is a number";
    EXPECT_EQ(skipped, "group.count, nothing");
    const std::string file = khy::settingRefsToJson(refs);
    EXPECT_EQ(file.find("nothing"), std::string::npos) << "a ref with no value is left out of the file";
    EXPECT_EQ(khy::settingRefsToJson({}), "{}\n");
    EXPECT_TRUE(khy::settingRefsFromJson("{}", refs)) << "an empty object sets nothing and is fine";
    EXPECT_EQ(khy::mergeJsonObjects("[1]", R"({ "speed": 2 })"), "[1]") << "into is not an object: unchanged";
}
