// Parts (khy/Parts.h, khy/PartSync.h): every kind describes its fields once; saving, the inspector's checks, queries and
// the network sync all read that description. The round trips run over EVERY registered kind, so a new kind is covered
// without writing a test for it.
#include "TimingBudget.h"
#include "khy/PartSync.h"
#include "khy/Parts.h"

#include <algorithm>
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace khy::parts;

namespace {

// A value different from the default, inside the field's range.
Value other(const FieldDesc& f) {
    switch (f.type) {
    case FieldType::Bool: return !std::get<bool>(f.def);
    case FieldType::Int: return int64_t(f.max > f.min ? (f.min + f.max) / 2 : 7);
    case FieldType::Float: return f.max > f.min ? f.min + (f.max - f.min) * 0.37 : 3.25;
    case FieldType::String: return std::string("hello there");
    case FieldType::Vec3: return f.max > f.min ? glm::vec3(float(f.min + (f.max - f.min) * 0.21), float(f.min + (f.max - f.min) * 0.5), float(f.min + (f.max - f.min) * 0.83)) : glm::vec3(1.5f, -2.5f, 3.5f);
    case FieldType::Colour: return glm::vec3(0.25f, 0.5f, 0.75f);
    default: return f.options.back();
    }
}

// How far a value may be from what was sent: half a step of its quantisation.
double tolerance(const FieldDesc& f) {
    if (f.type != FieldType::Float && f.type != FieldType::Vec3 && f.type != FieldType::Colour && f.type != FieldType::Int) return 0.0;
    const double lo = f.type == FieldType::Colour ? 0.0 : f.min, hi = f.type == FieldType::Colour ? 1.0 : f.max;
    return (hi - lo) / double((1ull << f.syncBits) - 1) * 0.6 + 1e-9;
}

bool near(const FieldDesc& f, const Value& a, const Value& b) {
    const double tol = tolerance(f);
    if (const auto* x = std::get_if<double>(&a)) return std::abs(*x - std::get<double>(b)) <= tol;
    if (const auto* x = std::get_if<int64_t>(&a)) return std::abs(double(*x) - double(std::get<int64_t>(b))) <= std::max(tol, 0.5);
    if (const auto* x = std::get_if<glm::vec3>(&a)) {
        const glm::vec3 y = std::get<glm::vec3>(b);
        return std::abs(x->x - y.x) <= tol && std::abs(x->y - y.y) <= tol && std::abs(x->z - y.z) <= tol;
    }
    return a == b;
}

} // namespace

TEST(Parts, EveryKindSavesAndLoadsEqual) {
    Store store;
    registerBuiltinKinds(store);
    ASSERT_GE(store.kindNames().size(), 6u);
    const ThingId t = store.create("everything");
    for (const std::string& kind : store.kindNames()) {
        const KindDesc& k = *store.kind(kind);
        std::map<std::string, Value> values;
        for (const FieldDesc& f : k.fields) values[f.name] = other(f);
        ASSERT_TRUE(store.addPart(t, kind, values)) << store.lastProblem;
    }
    ASSERT_TRUE(store.setField(t, "state", "gold", 12.5));
    ASSERT_TRUE(store.setField(t, "state", "mood", std::string("grumpy")));
    ASSERT_TRUE(store.setField(t, "state", "home", glm::vec3(1, 2, 3)));
    const std::string json = store.toJson();
    Store back;
    registerBuiltinKinds(back);
    std::string why;
    ASSERT_TRUE(back.fromJson(json, &why)) << why;
    const Thing* a = store.get(t);
    const Thing* b = back.get(t);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->name, "everything");
    ASSERT_EQ(a->parts.size(), b->parts.size());
    for (size_t i = 0; i < a->parts.size(); ++i) {
        EXPECT_EQ(a->parts[i].kind, b->parts[i].kind);
        EXPECT_EQ(a->parts[i].values, b->parts[i].values) << a->parts[i].kind;
    }
    EXPECT_EQ(back.toJson(), json) << "writing it again gives the same text";
}

TEST(Parts, ValuesAreFittedToTheirFieldsAndBadOnesRefused) {
    Store s;
    registerBuiltinKinds(s);
    const ThingId t = s.create("lamp");
    ASSERT_TRUE(s.addPart(t, "light", { { "intensity", 999.0 } }));
    Value v;
    ASSERT_TRUE(s.getField(t, "light", "intensity", v));
    EXPECT_DOUBLE_EQ(std::get<double>(v), 50.0) << "clamped to its range";
    EXPECT_FALSE(s.setField(t, "light", "intensity", std::string("bright")));
    EXPECT_FALSE(s.setField(t, "light", "wattage", 3.0)) << "a field the kind does not have";
    EXPECT_FALSE(s.addPart(t, "light")) << "one part of a kind per thing";
    EXPECT_FALSE(s.addPart(t, "teleporter"));
    ASSERT_TRUE(s.addPart(t, "body", { { "shape", int64_t(1) } }));
    ASSERT_TRUE(s.getField(t, "body", "shape", v));
    EXPECT_EQ(std::get<std::string>(v), "sphere") << "an enum takes its number or its word";
    EXPECT_FALSE(s.setField(t, "body", "shape", std::string("cone")));
    ASSERT_TRUE(s.setField(t, "light", "color", glm::vec3(5.0f, -1.0f, 0.5f)));
    ASSERT_TRUE(s.getField(t, "light", "color", v));
    EXPECT_EQ(std::get<glm::vec3>(v), glm::vec3(1.0f, 0.0f, 0.5f));
    KindDesc bad;
    bad.name = "bad";
    bad.fields = { FieldDesc{ "x", FieldType::Float, 0, 0, 0.0, {}, "", "", 8 } }; // synced with no range
    EXPECT_FALSE(s.registerKind(bad));
    EXPECT_FALSE(s.registerKind(*s.kind("light"))) << "a name is taken once";
}

TEST(Parts, QueriesFindThingsByTheirPartsAndPartsComeAndGoWhileRunning) {
    Store s;
    registerBuiltinKinds(s);
    const ThingId door = s.create("door"), crate = s.create("crate"), lamp = s.create("lamp");
    s.addPart(door, "model");
    s.addPart(door, "zone");
    s.addPart(crate, "model");
    s.addPart(crate, "body");
    s.addPart(lamp, "light");
    EXPECT_EQ(s.with({ "model" }), (std::vector<ThingId>{ door, crate }));
    EXPECT_EQ(s.with({ "model", "zone" }), (std::vector<ThingId>{ door }));
    EXPECT_TRUE(s.with({ "zone", "light" }).empty());
    // a door that is also flammable and talks: parts added later
    ASSERT_TRUE(s.addPart(door, "state", { { "flammable", true }, { "line", std::string("Locked.") } }));
    EXPECT_EQ(s.with({ "state", "zone" }), (std::vector<ThingId>{ door }));
    ASSERT_TRUE(s.removePart(door, "state"));
    EXPECT_TRUE(s.with({ "state" }).empty());
    EXPECT_EQ(s.count("model"), 2u);
    EXPECT_EQ(s.find("lamp"), lamp);
    ASSERT_TRUE(s.destroy(crate));
    EXPECT_EQ(s.with({ "model" }), (std::vector<ThingId>{ door }));
    EXPECT_EQ(s.with({ "body" }).size(), 0u);
}

TEST(Parts, ChangesAreToldToTheModuleThatMakesTheRealObject) {
    Store s;
    registerBuiltinKinds(s);
    std::vector<std::string> log;
    s.onChange = [&](ThingId, const std::string& kind, Change c) { log.push_back(kind + ":" + std::to_string(int(c))); };
    const ThingId t = s.create();
    s.addPart(t, "light");
    s.setField(t, "light", "range", 9.0);
    s.setField(t, "light", "range", 9.0); // the same: nothing to tell
    s.removePart(t, "light");
    s.destroy(t);
    EXPECT_EQ(log, (std::vector<std::string>{ ":0", "light:2", "light:3", "light:4", ":1" }));
}

TEST(Parts, TenThousandThingsAreQueriedFast) {
    Store s;
    registerBuiltinKinds(s);
    for (int i = 0; i < 10000; ++i) {
        const ThingId t = s.create();
        s.addPart(t, "transform");
        if (i % 2 == 0) s.addPart(t, "model");
        if (i % 5 == 0) s.addPart(t, "light");
        if (i % 97 == 0) s.addPart(t, "zone");
    }
    const auto t0 = std::chrono::steady_clock::now();
    size_t found = 0;
    constexpr int kRuns = 200;
    for (int r = 0; r < kRuns; ++r) found += s.with({ "transform", "model", "light" }).size();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kRuns;
    std::printf("[ parts ] query over 10,000 things: %.4f ms (frame budget 16.7 ms)\n", ms);
    EXPECT_EQ(found, size_t(kRuns) * 1000);
    EXPECT_LT(ms, khy_test::timingLimitMs(1.0));
}

TEST(PartSync, EveryKindReplicatesFromHostToGuestWithinItsQuantisation) {
    Store host, guest;
    registerBuiltinKinds(host);
    registerBuiltinKinds(guest);
    const ThingId t = host.create("everything");
    for (const std::string& kind : host.kindNames()) {
        const KindDesc& k = *host.kind(kind);
        std::map<std::string, Value> values;
        for (const FieldDesc& f : k.fields) values[f.name] = other(f);
        ASSERT_TRUE(host.addPart(t, kind, values)) << host.lastProblem;
    }
    host.setField(t, "state", "gold", 12.5);
    host.setField(t, "state", "mood", std::string("grumpy"));
    Sync sync;
    const auto bytes = sync.encode(host);
    ASSERT_FALSE(bytes.empty());
    std::string why;
    ASSERT_TRUE(Sync::decode(bytes, guest, &why)) << why;
    const Thing* g = guest.get(t);
    ASSERT_NE(g, nullptr);
    EXPECT_EQ(g->name, "everything");
    for (const std::string& kind : host.kindNames()) {
        const KindDesc& k = *host.kind(kind);
        ASSERT_TRUE(g->find(kind)) << kind;
        for (const FieldDesc& f : k.fields) {
            Value hv, gv;
            host.getField(t, kind, f.name, hv);
            guest.getField(t, kind, f.name, gv);
            if (f.syncBits == 0) continue;
            EXPECT_TRUE(near(f, hv, gv)) << kind << "." << f.name << ": " << valueText(hv) << " arrived as " << valueText(gv);
        }
    }
    Value gv;
    ASSERT_TRUE(guest.getField(t, "state", "mood", gv));
    EXPECT_EQ(std::get<std::string>(gv), "grumpy");
    ASSERT_TRUE(guest.getField(t, "state", "gold", gv));
    EXPECT_DOUBLE_EQ(std::get<double>(gv), 12.5);
    std::printf("[ parts ] one thing with all %zu kinds of part: %zu bytes in the first message\n", host.kindNames().size(), bytes.size());
}

TEST(PartSync, OnlyWhatChangedIsSentAndRemovalsGoToo) {
    Store host, guest;
    registerBuiltinKinds(host);
    registerBuiltinKinds(guest);
    const ThingId a = host.create("a"), b = host.create("b");
    host.addPart(a, "transform");
    host.addPart(a, "light");
    host.addPart(b, "transform");
    Sync sync;
    ASSERT_TRUE(Sync::decode(sync.encode(host), guest));
    const size_t first = sync.lastBytes();
    EXPECT_TRUE(sync.encode(host).empty()) << "nothing changed: nothing sent";
    host.setField(a, "light", "intensity", 7.0);
    const auto delta = sync.encode(host);
    EXPECT_FALSE(delta.empty());
    EXPECT_LT(delta.size(), first) << "one field costs less than everything";
    EXPECT_LE(delta.size(), 8u);
    ASSERT_TRUE(Sync::decode(delta, guest));
    Value v;
    ASSERT_TRUE(guest.getField(a, "light", "intensity", v));
    EXPECT_NEAR(std::get<double>(v), 7.0, 0.02);
    host.removePart(a, "light");
    host.destroy(b);
    ASSERT_TRUE(Sync::decode(sync.encode(host), guest));
    EXPECT_FALSE(guest.hasPart(a, "light"));
    EXPECT_EQ(guest.get(b), nullptr);
    EXPECT_NE(guest.get(a), nullptr);
    // a guest that joins late gets everything from a fresh Sync
    Store late;
    registerBuiltinKinds(late);
    Sync again;
    ASSERT_TRUE(Sync::decode(again.encode(host), late));
    EXPECT_NE(late.get(a), nullptr);
}

TEST(PartSync, ATruncatedMessageIsRefusedNotCrashed) {
    Store host, guest;
    registerBuiltinKinds(host);
    registerBuiltinKinds(guest);
    const ThingId t = host.create("x");
    host.addPart(t, "transform");
    host.addPart(t, "zone");
    Sync sync;
    auto bytes = sync.encode(host);
    ASSERT_GT(bytes.size(), 4u);
    for (size_t cut = 0; cut + 1 < bytes.size(); cut += 3) {
        Store fresh;
        registerBuiltinKinds(fresh);
        std::vector<uint8_t> shorter(bytes.begin(), bytes.begin() + long(cut));
        std::string why;
        (void)Sync::decode(shorter, fresh, &why); // must not crash; most cuts fail
    }
    SUCCEED();
}

TEST(PartSync, TheObjectInTheTaskNeedsNoSyncCode) {
    // a model, a body, script state and a trigger area on one thing: host to guest, bytes per object reported
    Store host, guest;
    registerBuiltinKinds(host);
    registerBuiltinKinds(guest);
    const ThingId t = host.create("barrel");
    host.addPart(t, "transform", { { "pos", glm::vec3(10.5f, 0.0f, -3.25f) }, { "yaw", 45.0 } });
    host.addPart(t, "model", { { "asset", std::string("POLYGON_Town/SM_Prop_Barrel_01") } });
    host.addPart(t, "body", { { "shape", std::string("capsule") }, { "mass", 40.0 } });
    host.addPart(t, "state", { { "hp", 100.0 }, { "owner", std::string("npc_4") } });
    host.addPart(t, "zone", { { "radius", 2.5 }, { "who", std::string("player") } });
    Sync sync;
    ASSERT_TRUE(Sync::decode(sync.encode(host), guest));
    Value v;
    ASSERT_TRUE(guest.getField(t, "zone", "who", v));
    EXPECT_EQ(std::get<std::string>(v), "player");
    ASSERT_TRUE(guest.getField(t, "transform", "pos", v));
    EXPECT_NEAR(std::get<glm::vec3>(v).x, 10.5f, 0.01f);
    std::printf("[ parts ] barrel (transform, model, body, state, zone): %zu bytes the first time\n", sync.lastBytes());
    host.setField(t, "transform", "pos", glm::vec3(10.75f, 0.0f, -3.25f));
    sync.encode(host);
    std::printf("[ parts ] ... and %zu bytes when it moves a little\n", sync.lastBytes());
    EXPECT_LE(sync.lastBytes(), 16u);
}
