// Parts (khy/Parts.h, khy/PartSync.h): every kind describes its fields once; saving, the inspector's checks, queries and
// the network sync all read that description. The round trips run over EVERY registered kind, so a new kind is covered
// without writing a test for it.
#include "TimingBudget.h"
#include "khy/Application.h"
#include "khy/EditorProps.h"
#include "khy/EngineKinds.h"
#include "khy/LightPortals.h"
#include "khy/LightProbes.h"
#include "khy/MaterialLibrary.h"
#include "khy/ModelAsset.h"
#include "khy/Mood.h"
#include "khy/PartSync.h"
#include "khy/Parts.h"
#include "khy/Prefab.h"
#include "khy/ToneMap.h"
#include "khy/Wires.h"
#include "khy/Zones.h"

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
        return double(std::abs(x->x - y.x)) <= tol && double(std::abs(x->y - y.y)) <= tol && double(std::abs(x->z - y.z)) <= tol;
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
    bad.fields = { FieldDesc{ "x", FieldType::Float, 0, 0, 0.0, {}, "", "", 8, "", "", 0.0 } }; // synced with no range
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

// Task 99: the engine's own objects are described once and the inspector is made from the description.
TEST(EngineKinds, EveryLightFieldReadsAndWritesTheRealLight) {
    using namespace khy::parts;
    khy::Light light;
    light.isDirectional = false;
    const KindDesc& k = lightKind();
    ASSERT_GE(k.fields.size(), 8u);
    for (const FieldDesc& f : k.fields) {
        EXPECT_FALSE(f.label.empty()) << f.name;
        EXPECT_FALSE(f.tip.empty()) << f.name;
        ASSERT_TRUE(setLightValue(light, f.name, f.def)) << f.name; // every default fits its own field
        EXPECT_EQ(valueText(lightValue(light, f.name)), valueText(f.def)) << f.name;
    }
    EXPECT_TRUE(setLightValue(light, "intensity", 1000.0)); // kept to its range
    EXPECT_FLOAT_EQ(light.intensity, 100.0f);
    EXPECT_TRUE(setLightValue(light, "color", glm::vec3(4.0f, 2.0f, -1.0f))); // a light's colour may pass 1, never below 0
    EXPECT_EQ(light.color, glm::vec3(4.0f, 2.0f, 0.0f));
    EXPECT_FALSE(setLightValue(light, "nothing", 1.0));
    EXPECT_FALSE(setLightValue(light, "on", std::string("yes")));
    EXPECT_EQ(valueText(lightValue(light, "nothing")), "");
}

namespace {
// Equal, numbers to a float's precision (the engine keeps them as float).
bool closeTo(const khy::parts::Value& a, const khy::parts::Value& b) {
    auto close = [](double x, double y) { return std::abs(x - y) <= 1e-6 * std::max(1.0, std::abs(y)); };
    if (const auto* x = std::get_if<double>(&a)) return std::holds_alternative<double>(b) && close(*x, std::get<double>(b));
    if (const auto* x = std::get_if<glm::vec3>(&a)) {
        if (!std::holds_alternative<glm::vec3>(b)) return false;
        const glm::vec3 y = std::get<glm::vec3>(b);
        return close(double(x->x), double(y.x)) && close(double(x->y), double(y.y)) && close(double(x->z), double(y.z));
    }
    return a == b;
}

// Every field of a described engine object (G627) has a label and a tip, takes its own default and a value inside its
// range, and reads back what was written.
template <class T, class Get, class Set>
void everyFieldRoundTrips(const khy::parts::KindDesc& k, T& thing, Get get, Set set, const std::vector<std::string>& readOnly = {}) {
    using namespace khy::parts;
    for (const FieldDesc& f : k.fields) {
        EXPECT_FALSE(f.label.empty()) << k.name << "." << f.name;
        EXPECT_FALSE(f.tip.empty()) << k.name << "." << f.name;
        if (std::find(readOnly.begin(), readOnly.end(), f.name) != readOnly.end()) {
            EXPECT_FALSE(set(thing, f.name, f.def)) << k.name << "." << f.name << " is read only";
            continue;
        }
        ASSERT_TRUE(set(thing, f.name, f.def)) << k.name << "." << f.name;
        EXPECT_EQ(valueText(get(thing, f.name)), valueText(f.def)) << k.name << "." << f.name;
        const Value o = other(f);
        Value fitted;
        ASSERT_TRUE(fitValue(f, o, fitted)) << k.name << "." << f.name;
        ASSERT_TRUE(set(thing, f.name, o)) << k.name << "." << f.name;
        EXPECT_TRUE(closeTo(get(thing, f.name), fitted)) << k.name << "." << f.name << ": " << valueText(get(thing, f.name)) << " vs " << valueText(fitted);
    }
    EXPECT_FALSE(set(thing, "nothing", 1.0));
    EXPECT_EQ(valueText(get(thing, "nothing")), "");
}
} // namespace

TEST(EngineKinds, TheCameraMoodPortalAndMaterialAreReadAndWrittenByTheirDescriptions) {
    using namespace khy::parts;
    khy::Camera camera;
    everyFieldRoundTrips(cameraKind(), camera, cameraValue, setCameraValue);
    EXPECT_TRUE(setCameraValue(camera, "fov", 500.0)); // kept to its range
    EXPECT_FLOAT_EQ(camera.fovDegrees, 120.0f);

    khy::Mood mood;
    EXPECT_EQ(valueText(moodValue(mood, "sunHeight")), valueText(moodKind().fields[size_t(moodKind().find("sunHeight"))].def)); // unset: the default
    everyFieldRoundTrips(moodKind(), mood, moodValue, setMoodValue);
    if (!mood.sunElevationDegrees) FAIL() << "nothing there"; // set by a write: the mood keeps it
    EXPECT_TRUE(setMoodValue(mood, "sunColor", glm::vec3(6.0f, 2.0f, -1.0f))); // the sun's colour may pass 1, up to 4
    if (!mood.sunColor) FAIL() << "no sun colour";
    EXPECT_EQ(*mood.sunColor, glm::vec3(4.0f, 2.0f, 0.0f));
    EXPECT_TRUE(setMoodValue(mood, "fogColor", glm::vec3(2.0f))); // the fog's colour stays a colour
    EXPECT_EQ(mood.fog.color, glm::vec3(1.0f));

    khy::LightPortal portal;
    everyFieldRoundTrips(portalKind(), portal, portalValue, setPortalValue, { "centre", "size", "into" });
    portal.halfU = { 1.5f, 0.0f, 0.0f };
    EXPECT_EQ(std::get<glm::vec3>(portalValue(portal, "size")), glm::vec3(3.0f, 1.0f, 0.0f));

    khy::MaterialInfo steel;
    everyFieldRoundTrips(materialKind(), steel, materialValue, setMaterialValue);
    EXPECT_TRUE(setMaterialValue(steel, "breaks", std::string("bend")));
    EXPECT_EQ(steel.breaks, khy::BreakStyle::Bend);
    EXPECT_FALSE(setMaterialValue(steel, "breaks", std::string("melts"))); // not a way it breaks
    EXPECT_TRUE(setMaterialValue(steel, "compression", 250.0)); // the materials file's range, not the old drag's 2000
    EXPECT_FLOAT_EQ(steel.compression, 250.0f);
}

TEST(EngineKinds, ABodysStateIsReadOnlyAndItsSurfaceCanBeChanged) {
    using namespace khy::parts;
    khy::RigidWorld::BodyBox box;
    box.motion = khy::RigidWorld::Motion::Dynamic;
    box.center = { 1.0f, 2.0f, 3.0f };
    box.mass = 12.5f;
    khy::RigidWorld::Surface surface;
    EXPECT_EQ(std::get<std::string>(bodyValue(box, surface, "moves")), "dynamic");
    EXPECT_EQ(std::get<glm::vec3>(bodyValue(box, surface, "centre")), glm::vec3(1.0f, 2.0f, 3.0f));
    EXPECT_DOUBLE_EQ(std::get<double>(bodyValue(box, surface, "mass")), 12.5);
    for (const char* state : { "moves", "centre", "halfSize", "velocity", "spin", "mass" }) EXPECT_FALSE(setBodySurfaceValue(surface, state, 1.0)) << state;
    EXPECT_TRUE(setBodySurfaceValue(surface, "friction", 5.0)); // kept to 0..2
    EXPECT_FLOAT_EQ(surface.friction, 2.0f);
    EXPECT_TRUE(setBodySurfaceValue(surface, "bounce", 0.25));
    EXPECT_FLOAT_EQ(surface.restitution, 0.25f);
    EXPECT_TRUE(setBodySurfaceValue(surface, "surface", int64_t(7)));
    EXPECT_EQ(surface.material, 7u);
    EXPECT_EQ(std::get<int64_t>(bodyValue(box, surface, "surface")), 7);
    // The editor shows its state as read only, with why.
    const khy::editor::Prop moves = khy::editor::fieldProp(bodyKind().fields[size_t(bodyKind().find("moves"))], "Physics body",
                                                           [] { return khy::editor::PropValue(2); }, {}, "");
    EXPECT_EQ(moves.kind, khy::editor::PropKind::Choice);
    EXPECT_FALSE(moves.editable());

    const khy::LightProbeGrid probes;
    EXPECT_EQ(std::get<std::string>(probeGridValue(probes, -1.0f, "count")), "0 x 0 x 0");
    EXPECT_DOUBLE_EQ(std::get<double>(probeGridValue(probes, -1.0f, "baked")), 100.0); // below 0: done
    EXPECT_DOUBLE_EQ(std::get<double>(probeGridValue(probes, 0.25f, "baked")), 25.0);
    for (const FieldDesc& f : probeGridKind().fields) EXPECT_NE(valueText(probeGridValue(probes, 0.0f, f.name)), "") << f.name;
}

// G696: the inspector's collision layer rows come from the body's description, not hand-written rows.
TEST(EngineKinds, ABodysCollisionLayersAreDescribedAndItsLayerCanBeChanged) {
    using namespace khy::parts;
    const KindDesc& k = bodyKind();
    ASSERT_GE(k.find("layer"), 0);
    ASSERT_GE(k.find("collidesWith"), 0);
    EXPECT_EQ(k.fields[size_t(k.find("layer"))].type, FieldType::Int);
    EXPECT_DOUBLE_EQ(k.fields[size_t(k.find("layer"))].max, 31.0);
    EXPECT_EQ(k.fields[size_t(k.find("collidesWith"))].type, FieldType::String);

    const std::vector<std::string> names = { "ground", "players", "debris" };
    khy::RigidWorld::Surface surface;
    surface.layers = 1u << 2;
    surface.collidesWith = (1u << 0) | (1u << 2) | (1u << 5);
    EXPECT_EQ(std::get<int64_t>(bodyValue({}, surface, "layer")), 2);
    EXPECT_EQ(std::get<std::string>(bodyValue({}, surface, "collidesWith", names)), "ground, debris, layer 5") << "a layer the game didn't name";
    surface.layers = (1u << 4) | (1u << 1);
    EXPECT_EQ(std::get<int64_t>(bodyValue({}, surface, "layer")), 1) << "several layers: the lowest";
    EXPECT_EQ(layerListText(~0u, names), "every layer");
    EXPECT_EQ(layerListText(0u, names), "nothing");

    EXPECT_TRUE(setBodySurfaceValue(surface, "layer", int64_t(1)));
    EXPECT_EQ(surface.layers, 1u << 1) << "a layer puts it on that one layer";
    EXPECT_TRUE(setBodySurfaceValue(surface, "layer", int64_t(40)));
    EXPECT_EQ(surface.layers, 1u << 31) << "kept to 0..31";
    EXPECT_FALSE(setBodySurfaceValue(surface, "collidesWith", std::string("ground"))) << "read only: the script's line or a prefab says it";

    // The inspector's Layer list: the game's names, picked by position; the plain number without names.
    const FieldDesc choice = bodyLayerChoice(names);
    EXPECT_EQ(choice.type, FieldType::Enum);
    EXPECT_EQ(choice.options, names);
    const khy::editor::Prop row = khy::editor::fieldProp(choice, "Physics body", [] { return khy::editor::PropValue(1); }, [](const khy::editor::PropValue&) {}, "");
    EXPECT_EQ(row.kind, khy::editor::PropKind::Choice);
    EXPECT_EQ(row.name, "Layer");
    EXPECT_EQ(row.choices, names);
    EXPECT_EQ(bodyLayerChoice({}).type, FieldType::Int);
}

// G696: the Inspector's "Model file" rows come from a description, not hand-written rows.
TEST(EngineKinds, AModelFilesNumbersAreDescribedAndReadOnly) {
    using namespace khy::parts;
    khy::ModelData model;
    model.meshes.resize(2);
    model.meshes[0].indices.resize(6);
    model.meshes[1].indices.resize(3);
    model.materials.resize(1);
    model.bones.resize(4);
    model.animations.resize(2);
    EXPECT_EQ(std::get<int64_t>(modelFileValue(&model, "meshes")), 2);
    EXPECT_EQ(std::get<int64_t>(modelFileValue(&model, "triangles")), 3) << "6 + 3 indices";
    EXPECT_EQ(std::get<int64_t>(modelFileValue(&model, "materials")), 1);
    EXPECT_EQ(std::get<int64_t>(modelFileValue(&model, "bones")), 4);
    EXPECT_EQ(std::get<int64_t>(modelFileValue(&model, "clips")), 2);
    for (const FieldDesc& f : modelFileKind().fields) {
        EXPECT_EQ(f.type, FieldType::Int) << f.name;
        EXPECT_EQ(std::get<int64_t>(modelFileValue(nullptr, f.name)), 0) << "not loaded: " << f.name;
        EXPECT_FALSE(f.tip.empty()) << f.name;
    }
    EXPECT_EQ(std::get<std::string>(modelFileValue(&model, "weight")), "") << "not a field of the kind";
    const khy::editor::Prop clips = khy::editor::fieldProp(modelFileKind().fields[size_t(modelFileKind().find("clips"))], "Model file",
                                                           [] { return khy::editor::PropValue(2); }, {}, "");
    EXPECT_EQ(clips.name, "Clips");
    EXPECT_EQ(clips.kind, khy::editor::PropKind::Int);
    EXPECT_FALSE(clips.editable());
}

// G696: the Inspector's exposure, tone curve and ambient colour rows come from a description.
TEST(EngineKinds, TheScenesToneAndAmbientAreDescribedAndChangeTheLighting) {
    using namespace khy::parts;
    khy::Lighting lighting;
    EXPECT_DOUBLE_EQ(std::get<double>(sceneToneValue(lighting, "exposure")), 1.0);
    EXPECT_EQ(std::get<std::string>(sceneToneValue(lighting, "toneCurve")), "AgX");
    EXPECT_EQ(std::get<glm::vec3>(sceneToneValue(lighting, "ambient")), lighting.ambientColor);
    EXPECT_TRUE(setSceneToneValue(lighting, "toneCurve", std::string("Reinhard")));
    EXPECT_EQ(lighting.toneMapper, khy::ToneMapper::Reinhard);
    EXPECT_TRUE(setSceneToneValue(lighting, "toneCurve", int64_t(1))) << "an Enum takes its number too";
    EXPECT_EQ(lighting.toneMapper, khy::ToneMapper::ACES);
    EXPECT_FALSE(setSceneToneValue(lighting, "toneCurve", std::string("Filmic"))) << "not a curve the engine has";
    EXPECT_TRUE(setSceneToneValue(lighting, "exposure", 20.0));
    EXPECT_FLOAT_EQ(lighting.exposure, 8.0f) << "kept to 0.05..8";
    EXPECT_TRUE(setSceneToneValue(lighting, "ambient", glm::vec3(0.2f, 0.3f, 2.0f)));
    EXPECT_EQ(lighting.ambientColor, glm::vec3(0.2f, 0.3f, 1.0f)) << "a colour keeps to 0..1";
    EXPECT_FALSE(setSceneToneValue(lighting, "fog", 1.0));
    EXPECT_EQ(std::get<std::string>(sceneToneValue(lighting, "fog")), "");

    // The rows as the Inspector had them by hand: same names, section, list and resets.
    const KindDesc& k = sceneToneKind();
    const khy::editor::Prop curve = khy::editor::fieldProp(k.fields[size_t(k.find("toneCurve"))], "x", [] { return khy::editor::PropValue(0); },
                                                           [](const khy::editor::PropValue&) {}, "");
    EXPECT_EQ(curve.section, "Exposure and tone");
    EXPECT_EQ(curve.name, "Tone curve");
    EXPECT_EQ(curve.choices, (std::vector<std::string>{ "AgX", "ACES", "Reinhard", "None" })) << "ToneMapper's order";
    if (!curve.reset) FAIL() << "nothing there";
    EXPECT_EQ(std::get<int>(*curve.reset), 0);
    const khy::editor::Prop exposure = khy::editor::fieldProp(k.fields[size_t(k.find("exposure"))], "x", [] { return khy::editor::PropValue(1.0f); },
                                                              [](const khy::editor::PropValue&) {}, "");
    EXPECT_FLOAT_EQ(exposure.min, 0.05f);
    EXPECT_FLOAT_EQ(exposure.max, 8.0f);
    EXPECT_FLOAT_EQ(exposure.speed, 0.01f);
    if (!exposure.reset) FAIL() << "nothing to reset to";
    EXPECT_FLOAT_EQ(std::get<float>(*exposure.reset), 1.0f);
    const khy::editor::Prop ambient = khy::editor::fieldProp(k.fields[size_t(k.find("ambient"))], "x", [] { return khy::editor::PropValue(glm::vec3(0.15f)); },
                                                             [](const khy::editor::PropValue&) {}, "");
    EXPECT_EQ(ambient.name, "Ambient (no sky)");
    EXPECT_EQ(ambient.kind, khy::editor::PropKind::Colour);
}

// G696: the Inspector's material picture rows (texture, size, tint) come from a description.
TEST(EngineKinds, AMaterialsLookIsDescribedAndAChangeSetsOnlyThatField) {
    using namespace khy::parts;
    khy::MaterialInfo wood;
    wood.texture = "textures/planks.png";
    wood.textureSize = 2.0f;
    wood.textureTint = glm::vec3(0.5f, 1.0f, 1.0f); // sRGB, as the file writes it
    EXPECT_EQ(std::get<std::string>(materialLookValue(wood, "texture")), "textures/planks.png");
    EXPECT_DOUBLE_EQ(std::get<double>(materialLookValue(wood, "textureSize")), 2.0);
    const glm::vec3 tint = std::get<glm::vec3>(materialLookValue(wood, "textureTint"));
    EXPECT_NEAR(tint.x, std::pow(0.5f, 2.2f), 1e-5f) << "the inspector edits linear light";
    EXPECT_FLOAT_EQ(tint.y, 1.0f);

    khy::MaterialLook size;
    EXPECT_TRUE(materialLookChange("textureSize", 50.0, size));
    if (!size.textureSize) FAIL() << "nothing there";
    EXPECT_FLOAT_EQ(*size.textureSize, 20.0f) << "kept to 0.05..20";
    EXPECT_FALSE(size.texture.has_value()) << "a change sets only its own field";
    EXPECT_FALSE(size.textureTint.has_value());
    khy::MaterialLook red;
    EXPECT_TRUE(materialLookChange("textureTint", glm::vec3(std::pow(0.5f, 2.2f), 0.0f, 0.0f), red));
    if (!red.textureTint) FAIL() << "nothing there";
    EXPECT_NEAR(red.textureTint->x, 0.5f, 1e-4f) << "stored back as sRGB";
    khy::MaterialLook plain;
    EXPECT_TRUE(materialLookChange("texture", std::string(), plain));
    if (!plain.texture) FAIL() << "nothing there";
    EXPECT_EQ(*plain.texture, "") << "empty: plain colour";
    EXPECT_FALSE(materialLookChange("roughness", 0.5, plain));

    const KindDesc& k = materialLookKind();
    const khy::editor::Prop row = khy::editor::fieldProp(k.fields[size_t(k.find("textureSize"))], "Looks", [] { return khy::editor::PropValue(1.0f); },
                                                         [](const khy::editor::PropValue&) {}, "");
    EXPECT_EQ(row.name, "Texture size");
    EXPECT_EQ(row.unit, "m");
    EXPECT_FLOAT_EQ(row.min, 0.05f);
    EXPECT_FLOAT_EQ(row.max, 20.0f);
    EXPECT_FLOAT_EQ(row.speed, 0.01f);
    EXPECT_EQ(khy::editor::fieldProp(k.fields[size_t(k.find("texture"))], "Looks", [] { return khy::editor::PropValue(std::string()); }, {}, "").kind,
              khy::editor::PropKind::Text);
}

TEST(EngineKinds, AZonesRowsAreDescribedAndFollowItsShape) {
    using namespace khy::parts;
    khy::ZoneDesc gate;
    gate.shape = khy::ZoneDesc::Shape::Box;
    gate.position = glm::vec3(1.0f, 0.0f, -3.0f);
    gate.size = glm::vec3(4.0f, 2.0f, 1.0f);
    gate.yaw = glm::radians(30.0f);
    gate.who = "player";
    EXPECT_EQ(std::get<std::string>(zoneValue(gate, "shape")), "box");
    EXPECT_NEAR(std::get<double>(zoneValue(gate, "turn")), 30.0, 1e-4) << "the panel shows degrees, ZoneDesc keeps radians";
    EXPECT_EQ(std::get<glm::vec3>(zoneValue(gate, "size")), glm::vec3(4.0f, 2.0f, 1.0f));
    EXPECT_EQ(std::get<std::string>(zoneValue(gate, "who")), "player");
    EXPECT_EQ(std::get<std::string>(zoneValue(gate, "enabled")), "") << "not a described field";

    // The rows a shape shows: size and turn for a box, radius for a sphere, radius and height for a capsule.
    EXPECT_TRUE(zoneUsesField(gate, "size"));
    EXPECT_TRUE(zoneUsesField(gate, "turn"));
    EXPECT_FALSE(zoneUsesField(gate, "radius"));
    EXPECT_TRUE(setZoneValue(gate, "shape", std::string("capsule")));
    EXPECT_EQ(gate.shape, khy::ZoneDesc::Shape::Capsule);
    EXPECT_FALSE(zoneUsesField(gate, "size"));
    EXPECT_TRUE(zoneUsesField(gate, "radius"));
    EXPECT_TRUE(zoneUsesField(gate, "height"));
    EXPECT_TRUE(zoneUsesField(gate, "who"));
    EXPECT_FALSE(zoneUsesField(gate, "colour"));
    EXPECT_FALSE(setZoneValue(gate, "shape", std::string("cone"))) << "only box, sphere and capsule";
    EXPECT_EQ(gate.shape, khy::ZoneDesc::Shape::Capsule);

    // A change is kept to the described range and written to the zone itself.
    EXPECT_TRUE(setZoneValue(gate, "radius", 0.0));
    EXPECT_FLOAT_EQ(gate.radius, 0.05f) << "kept to 0.05..500";
    EXPECT_TRUE(setZoneValue(gate, "turn", 90.0));
    EXPECT_NEAR(gate.yaw, glm::radians(90.0f), 1e-5f);
    EXPECT_TRUE(setZoneValue(gate, "size", glm::vec3(0.0f, 2.0f, 5000.0f)));
    EXPECT_EQ(gate.size, glm::vec3(0.05f, 2.0f, 1000.0f));
    EXPECT_TRUE(setZoneValue(gate, "who", std::string("body agent")));
    EXPECT_TRUE(khy::zoneAccepts(gate, "agent"));
    EXPECT_FALSE(khy::zoneAccepts(gate, "player"));
    EXPECT_FALSE(setZoneValue(gate, "radius", std::string("big"))) << "a word can't be a radius";

    // The panel's rows carry the description's label, unit and step.
    const KindDesc& k = zoneKind();
    const FieldDesc& turn = k.fields[size_t(k.find("turn"))];
    EXPECT_EQ(turn.label, "Turn");
    EXPECT_EQ(turn.unit, "deg");
    EXPECT_DOUBLE_EQ(turn.step, 0.5);
    EXPECT_EQ(k.fields[size_t(k.find("who"))].label, "Counts");
    EXPECT_EQ(k.fields.front().options, (std::vector<std::string>{ "box", "sphere", "capsule" }));
}

TEST(EngineKinds, AWiresRowsAreDescribedUnderWhenAndSend) {
    using namespace khy::parts;
    khy::Wire w;
    EXPECT_TRUE(setWireValue(w, "from", std::string("button")));
    EXPECT_TRUE(setWireValue(w, "output", std::string("onEnter")));
    EXPECT_TRUE(setWireValue(w, "to", std::string("door")));
    EXPECT_TRUE(setWireValue(w, "input", std::string("enable")));
    EXPECT_TRUE(setWireValue(w, "arg", std::string("open")));
    EXPECT_TRUE(setWireValue(w, "delay", 900.0));
    EXPECT_TRUE(setWireValue(w, "once", true));
    EXPECT_EQ(w.from, "button");
    EXPECT_EQ(w.output, "onEnter");
    EXPECT_EQ(w.to, "door");
    EXPECT_EQ(w.input, "enable");
    EXPECT_EQ(w.arg, "open");
    EXPECT_FLOAT_EQ(w.delay, 600.0f) << "kept to 0..600 s";
    EXPECT_TRUE(w.once);
    EXPECT_EQ(std::get<std::string>(wireValue(w, "to")), "door");
    EXPECT_DOUBLE_EQ(std::get<double>(wireValue(w, "delay")), 600.0);
    EXPECT_TRUE(std::get<bool>(wireValue(w, "once")));
    EXPECT_EQ(std::get<std::string>(wireValue(w, "colour")), "") << "not a described field";
    EXPECT_FALSE(setWireValue(w, "delay", std::string("soon"))) << "a word can't be a delay";
    EXPECT_FALSE(setWireValue(w, "colour", 1.0));

    // The panel's two sections: the thing that fires and its output under When, the rest under Send, in this order.
    std::vector<std::string> when, send;
    for (const FieldDesc& f : wireKind().fields) (f.group == "When" ? when : send).push_back(f.name);
    EXPECT_EQ(when, (std::vector<std::string>{ "from", "output" }));
    EXPECT_EQ(send, (std::vector<std::string>{ "to", "input", "arg", "delay", "once" }));
    const KindDesc& k = wireKind();
    const FieldDesc& delay = k.fields[size_t(k.find("delay"))];
    EXPECT_EQ(delay.label, "Delay");
    EXPECT_EQ(delay.unit, "s");
    EXPECT_DOUBLE_EQ(delay.step, 0.01);
    EXPECT_EQ(k.fields[size_t(k.find("from"))].label, "Thing");
    EXPECT_EQ(k.fields[size_t(k.find("to"))].label, "Thing");
}

TEST(EngineKinds, APrefabPartsRowsAreDescribedAndFollowItsKind) {
    using namespace khy::parts;
    using K = khy::prefab::PartKind;
    // The rows each kind of part has.
    const auto rows = [](K kind) {
        khy::prefab::Part part;
        part.kind = kind;
        std::vector<std::string> out;
        for (const FieldDesc& f : prefabPartKind().fields)
            if (prefabPartUsesField(part, f.name)) out.push_back(f.name);
        return out;
    };
    EXPECT_EQ(rows(K::Light), (std::vector<std::string>{ "position", "turn", "color", "intensity", "range", "shadows", "inverseSquare", "spotOuter", "name" }));
    EXPECT_EQ(rows(K::Effect), (std::vector<std::string>{ "position", "turn", "effect", "scale", "name" }));
    EXPECT_EQ(rows(K::Sound), (std::vector<std::string>{ "position", "turn", "sound", "volume", "name" }));
    EXPECT_EQ(rows(K::Model), (std::vector<std::string>{ "position", "turn", "model", "scale", "name" }));
    EXPECT_EQ(rows(K::Prefab), (std::vector<std::string>{ "position", "turn", "prefab", "scale", "name" }));
    EXPECT_EQ(rows(K::Socket), (std::vector<std::string>{ "position", "turn", "name" }));
    EXPECT_EQ(rows(K::Origin), (std::vector<std::string>{ "position", "turn", "name" }));

    // Read and written on the part itself, kept to the described ranges.
    khy::prefab::Part torch;
    torch.kind = K::Light;
    EXPECT_TRUE(setPrefabPartValue(torch, "position", glm::vec3(0.0f, 1.2f, 500.0f)));
    EXPECT_EQ(torch.position, glm::vec3(0.0f, 1.2f, 100.0f)) << "kept to -100..100 m";
    EXPECT_TRUE(setPrefabPartValue(torch, "turn", glm::vec3(10.0f, 90.0f, 0.0f)));
    EXPECT_EQ(torch.rotationDegrees, glm::vec3(10.0f, 90.0f, 0.0f));
    EXPECT_TRUE(setPrefabPartValue(torch, "intensity", 250.0));
    EXPECT_FLOAT_EQ(torch.intensity, 100.0f);
    EXPECT_TRUE(setPrefabPartValue(torch, "range", 0.0));
    EXPECT_FLOAT_EQ(torch.range, 0.1f);
    EXPECT_TRUE(setPrefabPartValue(torch, "shadows", true));
    EXPECT_TRUE(torch.shadows);
    // The street lamp's pool (EDITOR's G899 follow-up row): inverse square fall-off is a row of a light too.
    EXPECT_TRUE(setPrefabPartValue(torch, "inverseSquare", true));
    EXPECT_TRUE(torch.inverseSquare);
    EXPECT_EQ(std::get<bool>(prefabPartValue(torch, "inverseSquare")), true);
    // G837: a Cone above 0 makes the light a spot, and only then is "Full light within" a row of it.
    EXPECT_FALSE(prefabPartUsesField(torch, "spotInner"));
    EXPECT_TRUE(setPrefabPartValue(torch, "spotOuter", 120.0));
    EXPECT_FLOAT_EQ(torch.spotOuter, khy::kSpotMaxDegrees) << "a cone is at most 89 degrees from its axis";
    EXPECT_TRUE(setPrefabPartValue(torch, "spotOuter", 35.0));
    EXPECT_TRUE(setPrefabPartValue(torch, "spotInner", 20.0));
    EXPECT_TRUE(prefabPartUsesField(torch, "spotInner"));
    EXPECT_DOUBLE_EQ(std::get<double>(prefabPartValue(torch, "spotInner")), 20.0);
    EXPECT_TRUE(setPrefabPartValue(torch, "color", glm::vec3(2.0f, 0.5f, -1.0f)));
    EXPECT_EQ(torch.color, glm::vec3(1.0f, 0.5f, 0.0f)) << "a colour is 0..1";
    EXPECT_TRUE(setPrefabPartValue(torch, "name", std::string("flame")));
    EXPECT_EQ(torch.name, "flame");
    EXPECT_EQ(std::get<std::string>(prefabPartValue(torch, "name")), "flame");
    EXPECT_DOUBLE_EQ(std::get<double>(prefabPartValue(torch, "range")), double(0.1f));

    // Each "what" field is the part's asset; scale and volume have their own ranges.
    khy::prefab::Part fire;
    fire.kind = K::Sound;
    EXPECT_TRUE(setPrefabPartValue(fire, "sound", std::string("fire.torch")));
    EXPECT_EQ(fire.asset, "fire.torch");
    EXPECT_EQ(std::get<std::string>(prefabPartValue(fire, "model")), "fire.torch") << "one asset, named after the part's kind";
    EXPECT_TRUE(setPrefabPartValue(fire, "volume", 9.0));
    EXPECT_FLOAT_EQ(fire.volume, 4.0f);
    EXPECT_TRUE(setPrefabPartValue(fire, "scale", 0.0));
    EXPECT_FLOAT_EQ(fire.scale, 0.01f);
    EXPECT_FALSE(setPrefabPartValue(fire, "volume", std::string("loud")));
    EXPECT_FALSE(setPrefabPartValue(fire, "colour", 1.0)) << "not a described field";
    EXPECT_EQ(std::get<std::string>(prefabPartValue(fire, "colour")), "");

    const KindDesc& k = prefabPartKind();
    const FieldDesc& turn = k.fields[size_t(k.find("turn"))];
    EXPECT_EQ(turn.label, "Turn");
    EXPECT_EQ(turn.unit, "deg");
    EXPECT_DOUBLE_EQ(turn.step, 0.5);
    EXPECT_EQ(k.fields[size_t(k.find("position"))].label, "Place");
}

TEST(EngineKinds, AnInspectorRowIsMadeFromAFieldDescription) {
    using namespace khy::parts;
    using khy::editor::PropKind;
    const KindDesc& l = lightKind();
    float strength = 1.0f;
    const khy::editor::Prop p = khy::editor::fieldProp(l.fields[size_t(l.find("intensity"))], "Light", [&] { return khy::editor::PropValue(strength); },
                                                       [&](const khy::editor::PropValue& v) { strength = std::get<float>(v); }, "Live only");
    EXPECT_EQ(p.name, "Strength");
    EXPECT_EQ(p.section, "Light");
    EXPECT_EQ(p.kind, PropKind::Float);
    EXPECT_FLOAT_EQ(p.max, 100.0f);
    EXPECT_FLOAT_EQ(p.speed, 0.02f);
    ASSERT_TRUE(p.reset.has_value());
    EXPECT_TRUE(khy::editor::apply(p, khy::editor::PropValue(500.0f)));
    EXPECT_FLOAT_EQ(strength, 100.0f); // the description's range keeps it
    auto kindOf = [](const KindDesc& k, const char* name) {
        return khy::editor::fieldProp(k.fields[size_t(k.find(name))], "S", {}, {}, "");
    };
    EXPECT_EQ(kindOf(l, "travels").kind, PropKind::Direction);
    EXPECT_EQ(kindOf(l, "color").kind, PropKind::ColourHdr);
    EXPECT_EQ(kindOf(l, "shadows").section, "Shadows"); // its group
    EXPECT_FALSE(kindOf(l, "position").reset.has_value()); // a place has no default
    const KindDesc& m = placedModelKind();
    EXPECT_EQ(kindOf(m, "turn").kind, PropKind::Angle);
    EXPECT_EQ(kindOf(m, "turn").unit, "");
    EXPECT_EQ(kindOf(m, "tint").kind, PropKind::Colour);
    EXPECT_EQ(kindOf(m, "visible").name, "Shown");
    EXPECT_FALSE(kindOf(m, "visible").editable());
    // An enum goes over as its number and back as its word.
    FieldDesc shape;
    shape.type = FieldType::Enum;
    shape.options = { "box", "sphere" };
    EXPECT_EQ(std::get<int>(khy::editor::propValue(shape, Value(std::string("sphere")))), 1);
    EXPECT_EQ(std::get<std::string>(khy::editor::partValue(shape, khy::editor::PropValue(1))), "sphere");
    EXPECT_EQ(khy::editor::fieldProp(shape, "S", {}, {}, "").choices.size(), 2u);
}
