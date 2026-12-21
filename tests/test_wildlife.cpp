// The crowd demo's wild edge (demos/crowd_demo/src/Wildlife.h, docs/WILDLIFE.md):
// the species file, the ring round the town, and a day of the animals on
// khy::ai with no renderer (pure CPU, deterministic).
#include "TestEnv.h"
#include "TimingBudget.h"
#include "Wildlife.h"
#include "khy/Text.h"
#include "khy/Steps.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace khy_crowd;
namespace fs = std::filesystem;

namespace {

void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

WildManifest manifest() {
    WildManifest m;
    std::string error;
    EXPECT_TRUE(loadWildManifest(std::string(KHY_SOURCE_DIR) + "/demos/crowd_demo/data/wildlife.json", m, &error)) << error;
    return m;
}

// Every species as if baked: idle, walk, run, sleep clips (so pick() has something to choose).
std::vector<Wildlife::Kind> kindsFor(const WildManifest& m) {
    std::vector<Wildlife::Kind> kinds(m.species.size());
    for (size_t i = 0; i < kinds.size(); ++i) {
        kinds[i].id = m.species[i].id;
        kinds[i].body = static_cast<int>(i);
        kinds[i].layers = 2;
        for (khy::CrowdAction a : { khy::CrowdAction::Idle, khy::CrowdAction::Walk, khy::CrowdAction::Run, khy::CrowdAction::Sleep, khy::CrowdAction::Cheer }) {
            khy::CrowdClipBake& c = kinds[i].clips[static_cast<size_t>(a)];
            c.frames = 30;
            c.duration = 1.0f;
            c.speed = a == khy::CrowdAction::Walk ? 1.2f : a == khy::CrowdAction::Run ? 6.0f : 0.0f;
        }
    }
    return kinds;
}

float hills(float x, float z) { return 0.002f * std::sqrt(x * x + z * z) + 0.5f * std::sin(x * 0.01f); }

// Grass everywhere, a tuft a square metre (what ScriptTerrain::graze does, without the GPU's tufts).
struct Lawn {
    std::map<std::pair<int, int>, float> eaten; // cell -> how much of its tuft is gone (0..0.85)
    float bite(float x, float z, float r, float b) {
        float got = 0.0f;
        for (int cz = static_cast<int>(std::floor(z - r)); cz <= static_cast<int>(std::ceil(z + r)); ++cz)
            for (int cx = static_cast<int>(std::floor(x - r)); cx <= static_cast<int>(std::ceil(x + r)); ++cx) {
                if ((float(cx) - x) * (float(cx) - x) + (float(cz) - z) * (float(cz) - z) > r * r) continue;
                float& e = eaten[{ cx, cz }];
                const float before = e;
                e = std::min(0.85f, e + b);
                got += e - before;
            }
        return got;
    }
    float left(float x, float z, float r) const {
        float have = 0.0f;
        for (int cz = static_cast<int>(std::floor(z - r)); cz <= static_cast<int>(std::ceil(z + r)); ++cz)
            for (int cx = static_cast<int>(std::floor(x - r)); cx <= static_cast<int>(std::ceil(x + r)); ++cx) {
                if ((float(cx) - x) * (float(cx) - x) + (float(cz) - z) * (float(cz) - z) > r * r) continue;
                auto it = eaten.find({ cx, cz });
                have += 1.0f - (it == eaten.end() ? 0.0f : it->second / 0.85f);
            }
        return have;
    }
};

struct Day {
    std::map<std::string, std::map<int, std::pair<int, int>>> asleep; // species -> hour -> (asleep, alive)
    uint64_t hash = 0;
    double msPerStep = 0.0;
    double msPerFrame = 0.0; // at 60 frames a second, 20:00 to 20:10 (dusk: everyone up)
    size_t animals = 0;
    bool onGround = true;
    std::vector<std::string> chronicle;
    float eaten = 0.0f;   // tufts' worth of grass
    int killed = 0, dragged = 0; // dragged: kills seen being dragged home
    int hiddenMost = 0;   // the most burrowers underground at once
};

// A day from 12:00 to 12:00, 20 town minutes a real second (x1200), stepped at 10 Hz.
Day aDay(uint64_t seed) {
    const WildManifest m = manifest();
    Wildlife w;
    w.setKinds(kindsFor(m), m);
    w.setGround(hills);
    const WildEdge edge = makeWildEdge(m, 105.0f, seed);
    Lawn lawn;
    w.setGrazing({ [&lawn](float x, float z, float r, float b) { return lawn.bite(x, z, r, b); },
                   [&lawn](float x, float z, float r) { return lawn.left(x, z, r); } });
    w.populate(edge, seed, 12.0f);
    Day d;
    std::vector<uint32_t> dragging;
    d.animals = w.size();
    const float dt = 0.1f, hoursPerSecond = 20.0f / 60.0f;
    double total = 0.0;
    int steps = 0;
    for (const float t : khy::stepsBelow<float>(0.0f, 24.0f / hoursPerSecond, dt)) {
        const float hour = std::fmod(12.0f + t * hoursPerSecond, 24.0f);
        const auto start = std::chrono::steady_clock::now();
        w.step(dt, hour, {});
        total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        ++steps;
        int hidden = 0;
        for (const Wildlife::Animal& a : w.animals()) {
            hidden += a.hidden;
            if (a.dragging && std::find(dragging.begin(), dragging.end(), a.dragging) == dragging.end()) dragging.push_back(a.dragging);
        }
        d.hiddenMost = std::max(d.hiddenMost, hidden);
        const int whole = static_cast<int>(std::lround(hour * 10.0f));
        if (whole % 10 == 0) {
            const int h = whole / 10;
            std::map<std::string, std::pair<int, int>> counts;
            for (const Wildlife::Animal& a : w.animals()) {
                if (a.dead) continue;
                const khy::ai::Agent* ag = w.ai().agent(a.id);
                auto& c = counts[w.kinds()[static_cast<size_t>(a.kind)].id];
                ++c.second;
                // Asleep, or on its way to bed (an hour is 3 s here: little time to walk home).
                if (ag && w.ai().actionName(a.id) == "sleep") ++c.first;
            }
            for (const auto& [id, c] : counts) d.asleep[id][h] = c;
        }
    }
    for (const Wildlife::Animal& a : w.animals()) {
        const khy::ai::Agent* ag = w.ai().agent(a.id);
        if (!ag || !std::isfinite(ag->position.x) || std::fabs(ag->position.y - hills(ag->position.x, ag->position.z)) > 0.05f) d.onGround = false;
    }
    {
        // 600 frames in 6 stretches of 100; the fastest stretch's average is the one checked (what a frame costs when nothing else
        // takes the CPU): one average over all 600 failed in WSL suite-repeat under load (13 Dec). The world keeps going, so every
        // stretch is ten seconds of the same dusk.
        double best = 1e30;
        for (int part = 0; part < 6; ++part) {
            double frames = 0.0;
            for (int i = 0; i < 100; ++i) {
                const int f = part * 100 + i;
                const auto start = std::chrono::steady_clock::now();
                w.step(1.0f / 60.0f, 20.0f + static_cast<float>(f) / 3600.0f, {});
                frames += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            }
            best = std::min(best, frames / 100.0);
        }
        d.msPerFrame = best;
    }
    d.hash = w.stateHash();
    d.eaten = w.grassEaten();
    d.dragged = static_cast<int>(dragging.size());
    for (const Wildlife::Kind& k : w.kinds()) d.killed += k.killed;
    d.msPerStep = total / steps;
    d.chronicle.assign(w.chronicle().begin(), w.chronicle().end());
    return d;
}

} // namespace

TEST(Wildlife, TheSpeciesFileReads) {
    const WildManifest m = manifest();
    ASSERT_GE(m.species.size(), 17u);
    const WildSpeciesDef* wolf = nullptr;
    for (const WildSpeciesDef& d : m.species)
        if (d.id == "wolf") wolf = &d;
    ASSERT_TRUE(wolf);
    EXPECT_EQ(wolf->actions[static_cast<size_t>(khy::CrowdAction::Call)].front(), "Wolfr_Howl");
    EXPECT_GT(wolf->speeds[static_cast<size_t>(khy::CrowdAction::Run)], 5.0f);
    EXPECT_EQ(wolf->model.find("{forest}"), std::string::npos);
    EXPECT_NE(wolf->model.find("Malbers"), std::string::npos);
    EXPECT_EQ(wildActionOf("howl"), khy::CrowdAction::Count);
    // A wrong key is an error, not silently dropped.
    const std::string bad = (khy_test::tempRoot() / "khy_wild_bad.json").string();
    {
        std::ofstream o(bad);
        o << R"({"species":[{"id":"x","actions":{"howl":["a"]}}]})";
    }
    WildManifest out;
    std::string error;
    EXPECT_FALSE(loadWildManifest(bad, out, &error));
    EXPECT_NE(error.find("howl"), std::string::npos);
    std::filesystem::remove(bad);
}

TEST(Wildlife, TheRingSitsRoundTheTown) {
    const WildManifest m = manifest();
    const WildEdge e = makeWildEdge(m, 105.0f, 3);
    EXPECT_GT(e.inner, 105.0f * 1.41f);
    EXPECT_GT(glm::length(e.lake), e.inner);
    EXPECT_GT(glm::length(e.farm), e.inner);
    EXPECT_EQ(e.cottages.size(), 5u);
    ASSERT_EQ(e.dens.size(), m.species.size());
    for (size_t i = 0; i < m.species.size(); ++i) {
        EXPECT_EQ(static_cast<int>(e.dens[i].size()), m.species[i].groups) << m.species[i].id;
        for (const glm::vec2& d : e.dens[i]) EXPECT_GT(glm::length(d - e.lake), e.lakeRadius + 7.0f) << m.species[i].id << " den in the lake";
    }
    int bins = 0;
    for (const WildEdge::Spot& s : e.spots)
        if (s.kind == "bins") {
            ++bins;
            EXPECT_LT(std::max(std::fabs(s.pos.x), std::fabs(s.pos.y)), 115.0f);
        }
    EXPECT_EQ(bins, 12);
    // The same seed, the same ring.
    const WildEdge again = makeWildEdge(m, 105.0f, 3);
    EXPECT_EQ(again.lake, e.lake);
    EXPECT_EQ(again.dens.back(), e.dens.back());
}

TEST(Wildlife, ADayOnTheEdge) {
    const Day d = aDay(11);
    EXPECT_GT(d.animals, 150u);
    EXPECT_TRUE(d.onGround);
    auto share = [&](const char* id, int hour) {
        const auto& c = d.asleep.at(id).at(hour);
        return c.second ? static_cast<float>(c.first) / static_cast<float>(c.second) : 0.0f;
    };
    // Day animals asleep at 02:00 and up at noon; night ones the other way round.
    EXPECT_GT(share("deer", 2), 0.6f);
    EXPECT_LT(share("deer", 13), 0.2f);
    EXPECT_GT(share("raccoon", 13), 0.6f);
    EXPECT_LT(share("raccoon", 1), 0.3f);
    EXPECT_GT(share("sheep", 2), 0.6f);
    bool howled = false;
    for (const std::string& line : d.chronicle) howled = howled || line.find("howl") != std::string::npos;
    std::printf("[ wildlife ] %zu animals, %.3f ms a step (10 Hz), %.3f ms a frame at 60 fps (of 16.7); chronicle:\n", d.animals, d.msPerStep, d.msPerFrame);
    for (const std::string& line : d.chronicle) std::printf("   %s\n", line.c_str());
    (void)howled; // the evening's howl may have scrolled off by noon; the AI test checks howling itself
    // The burrowers went underground for the night (rabbits, foxes by day).
    EXPECT_GT(d.hiddenMost, 10);
    // Machine-relative (as G525): 1 ms on the reference machine, times how much slower this CPU is by the reference loop
    // (khy_test::machineSlowness, at most 5x), so a slower gate (Windows read 1.12 ms) gets room and a 2x slowdown still fails.
    const double slow = khy_test::machineSlownessNow(khy_test::kReferenceLoopMs); // under the same load as the day just run
    std::printf("[ wildlife ] this machine is %.2fx the reference, limit %.3f ms\n", slow, khy_test::timingLimitMs(1.0) * slow);
    EXPECT_LT(d.msPerFrame, khy_test::timingLimitMs(1.0) * slow); // optimised build; Debug (the cloud) gets twelve times as much
}

// Ten minutes of a hungry afternoon in real time: the grazers crop the
// meadows, the hunters kill and drag what they killed home to the den.
TEST(Wildlife, GrazersEatAndHuntersTakeKillsHome) {
    const WildManifest m = manifest();
    Wildlife w;
    w.setKinds(kindsFor(m), m);
    w.setGround(hills);
    Lawn lawn;
    w.setGrazing({ [&lawn](float x, float z, float r, float b) { return lawn.bite(x, z, r, b); },
                   [&lawn](float x, float z, float r) { return lawn.left(x, z, r); } });
    w.populate(makeWildEdge(m, 105.0f, 5), 5, 16.0f);
    for (const Wildlife::Animal& a : w.animals()) w.ai().setNeed(a.id, "hunger", 0.9f);
    std::vector<uint32_t> dragged;
    int home = 0;
    for (int f = 0; f < 6000; ++f) {
        w.step(0.1f, 16.0f + static_cast<float>(f) * 0.1f / 3600.0f, {});
        for (const Wildlife::Animal& a : w.animals())
            if (a.dragging && std::find(dragged.begin(), dragged.end(), a.dragging) == dragged.end()) dragged.push_back(a.dragging);
    }
    for (const std::string& line : w.chronicle()) home += line.find("dragged") != std::string::npos;
    int killed = 0;
    for (const Wildlife::Kind& k : w.kinds()) killed += k.killed;
    std::printf("[ wildlife ] 10 minutes: grass eaten %.0f tufts, %d meadows of %zu still open, %d killed, %d dragged off (%d home in the last lines)\n",
                static_cast<double>(w.grassEaten()), w.meadowsOpen(), makeWildEdge(m, 105.0f, 5).meadows.size(), killed, static_cast<int>(dragged.size()), home);
    for (const std::string& line : w.chronicle()) std::printf("   %s\n", line.c_str());
    EXPECT_GT(w.grassEaten(), 100.0f);
    EXPECT_GT(killed, 0);
    EXPECT_GT(dragged.size(), 0u);
    // A dragged kill is a body behind its hunter, not left lying.
    for (const Wildlife::Animal& a : w.animals())
        if (a.dragging) {
            const khy::ai::Agent* h = w.ai().agent(a.id);
            const khy::ai::Agent* p = w.ai().agent(a.dragging);
            ASSERT_TRUE(h && p);
            EXPECT_LT(glm::length(h->position - p->position), 4.0f);
        }
}

// Herds and packs have young: drawn smaller, close to their mothers, growing.
TEST(Wildlife, YoungKeepToTheirMothers) {
    const WildManifest m = manifest();
    Wildlife w;
    w.setKinds(kindsFor(m), m);
    w.setGround(hills);
    w.populate(makeWildEdge(m, 105.0f, 6), 6, 10.0f);
    for (int f = 0; f < 600; ++f) w.step(0.1f, 10.0f + static_cast<float>(f) * 0.1f / 3600.0f, {});
    int young = 0, close = 0;
    for (const Wildlife::Animal& a : w.animals()) {
        if (a.dead || a.age >= 0.6f || !a.mother) continue;
        ++young;
        const khy::ai::Agent* y = w.ai().agent(a.id);
        const khy::ai::Agent* mum = w.ai().agent(a.mother);
        ASSERT_TRUE(y && mum);
        close += glm::length(y->position - mum->position) < 10.0f;
    }
    EXPECT_GT(young, 8);
    EXPECT_GE(close * 10, young * 8) << close << " of " << young << " by their mothers";
    // Drawn smaller (spare 2 + scale: engine/shaders/crowd_common.glsl agentScale), the grown at their size.
    std::vector<khy::CrowdAgentGpu> out;
    w.write(out);
    int small = 0;
    for (const khy::CrowdAgentGpu& g : out)
        if (g.spare >= 2.0f) {
            ++small;
            EXPECT_LT(g.spare - 2.0f, 1.0f);
            EXPECT_GT(g.spare - 2.0f, 0.4f);
        }
    int drawnYoung = 0;
    for (const Wildlife::Animal& a : w.animals()) drawnYoung += !a.dead && !a.hidden && a.age < 1.0f;
    EXPECT_EQ(small, drawnYoung); // (a rabbit in its burrow isn't drawn)
    // And they grow.
    float before = 0.0f, after = 0.0f;
    for (const Wildlife::Animal& a : w.animals()) before += a.age;
    for (int f = 0; f < 100; ++f) w.step(0.1f, 10.2f, {});
    for (const Wildlife::Animal& a : w.animals()) after += a.age;
    EXPECT_GT(after, before);
}

TEST(Wildlife, SameSeedSameDay) { EXPECT_EQ(aDay(4).hash, aDay(4).hash); }

TEST(Wildlife, EveryDrawnAnimalIsWritten) {
    const WildManifest m = manifest();
    Wildlife w;
    std::vector<Wildlife::Kind> kinds = kindsFor(m);
    kinds[0].body = -1; // a species whose pack is missing: simulated, not drawn
    w.setKinds(kinds, m);
    w.populate(makeWildEdge(m, 105.0f, 2), 2, 9.0f);
    w.step(0.1f, 9.0f, { glm::vec3(110.0f, 0.0f, 0.0f) });
    std::vector<khy::CrowdAgentGpu> out;
    w.write(out);
    size_t drawn = 0;
    for (const Wildlife::Animal& a : w.animals()) drawn += a.kind != 0 && !a.hidden ? 1 : 0;
    EXPECT_EQ(out.size(), drawn);
    for (const khy::CrowdAgentGpu& g : out) EXPECT_GE(g.spare, 0.0f);
    EXPECT_FALSE(w.describe(0).empty());
    EXPECT_FALSE(w.census().empty());
}

// A clip file has bones and takes but no mesh (MalberS' "Deer Walk.FBX", the
// polyperfect horse's SKM_Horse_Animations.fbx). It must load as clips: the
// soucouyant run of 2026-11-08 drew only 7 of 17 species because each of
// these threw "contains no triangle meshes" and took its animal with it.
TEST(Wildlife, AClipFileWithNoMeshLoadsItsTake) {
    const fs::path dir = khy_test::tempRoot() / "khy_wild_clip_file";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const char* oldCache = std::getenv("KHY_MODEL_CACHE");
    const std::string keepCache = oldCache ? oldCache : "";
    setEnv("KHY_MODEL_CACHE", (dir / "cache").string());
    auto node = [](const char* name, const char* type, double y) {
        return std::string("\tModel: \"Model::") + name + "\", \"" + type + "\" {\n\t\tVersion: 232\n\t\tProperties60:  {\n" +
               "\t\t\tProperty: \"Lcl Translation\", \"Lcl Translation\", \"A+\",0," + khy::floatText(y) + ",0\n\t\t}\n\t}\n";
    };
    const int64_t second = 46186158000LL; // FBX time units per second
    std::string keys;
    for (int f = 0; f <= 30; ++f) keys += (f ? "," : "") + std::to_string(f * second / 30) + "," + khy::floatText(f * 0.1) + ",L";
    std::string fbx = "; FBX 6.1.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 6100\n}\nObjects:  {\n";
    fbx += node("CG", "Null", 0) + node("Hips", "Null", 1) + node("Spine", "Null", 0.2) + node("Head", "Null", 0.3);
    fbx += "}\nConnections:  {\n\tConnect: \"OO\", \"Model::CG\", \"Model::Scene\"\n\tConnect: \"OO\", \"Model::Hips\", \"Model::CG\"\n"
           "\tConnect: \"OO\", \"Model::Spine\", \"Model::Hips\"\n\tConnect: \"OO\", \"Model::Head\", \"Model::Spine\"\n}\n";
    fbx += "Takes:  {\n\tCurrent: \"Take 001\"\n\tTake: \"Take 001\" {\n\t\tFileName: \"Take_001.tak\"\n";
    fbx += "\t\tLocalTime: 0," + std::to_string(second) + "\n\t\tReferenceTime: 0," + std::to_string(second) + "\n";
    fbx += "\t\tModel: \"Model::Hips\" {\n\t\t\tVersion: 1.1\n\t\t\tChannel: \"Transform\" {\n\t\t\t\tChannel: \"T\" {\n"
           "\t\t\t\t\tChannel: \"X\" {\n\t\t\t\t\t\tDefault: 0\n\t\t\t\t\t\tKeyVer: 4005\n\t\t\t\t\t\tKeyCount: 31\n\t\t\t\t\t\tKey: " +
           keys + "\n\t\t\t\t\t\tColor: 1,1,1\n\t\t\t\t\t}\n\t\t\t\t\tLayerType: 1\n\t\t\t\t}\n\t\t\t}\n\t\t}\n\t}\n}\n";
    const fs::path file = dir / "Deer Walk.FBX";
    std::ofstream(file, std::ios::binary) << fbx;

    const khy::ModelData clips = loadWildClips(file.string());
    EXPECT_TRUE(clips.meshes.empty());
    EXPECT_GE(clips.bones.size(), 3u);
    ASSERT_EQ(clips.animations.size(), 1u);
    EXPECT_EQ(clips.animations[0].name, "Deer Walk"); // named for its file: the manifest's actions use these names

    setEnv("KHY_MODEL_CACHE", keepCache);
    fs::remove_all(dir);
}

// Every species' model is a file with a body. A clip file named as the
// model (the horse's SKM_Horse_Animations.fbx) has no skin to draw.
TEST(Wildlife, NoSpeciesUsesItsClipFileAsItsBody) {
    const WildManifest m = manifest();
    for (const WildSpeciesDef& d : m.species) {
        EXPECT_FALSE(d.model.empty()) << d.id;
        for (const std::string& c : d.clips) EXPECT_NE(c, d.model) << d.id << ": the model is also one of its clip files";
        if (d.id == "horse") { EXPECT_NE(d.model.find("_Rig.fbx"), std::string::npos) << "the horse's skin is in SKM_Horse_Rig.fbx"; }
    }
}

// What a sent copy draws: only the CC0 farm animals, from the packs folder.
TEST(Wildlife, TheShippedAnimalsAreTheFarmOnes) {
    WildManifest m;
    std::string error;
    ASSERT_TRUE(loadWildManifest(std::string(KHY_SOURCE_DIR) + "/demos/crowd_demo/data/wildlife_shipped.json", m, &error)) << error;
    EXPECT_EQ(m.assets, "synty");
    ASSERT_EQ(m.species.size(), 4u);
    for (const WildSpeciesDef& d : m.species) {
        EXPECT_EQ(d.lives, "farm") << d.id;
        EXPECT_EQ(d.model.rfind("Farm Animals Animated  by Quaternius/FBX/", 0), 0u) << d.model;
    }
    EXPECT_EQ(manifest().assets, "unity-store"); // the developer's own packs
}

// Row 32: rain and storms send the wild to shelter. Heavy rain at midday: those that shelter bed down at their dens
// (the burrowers underground), the huddlers lie low where they are, the ones that ignore it carry on; a drizzle
// brings them out again; a storm counts whatever the rain; the off-switch (KHY_OPTION_WILD_WEATHER=off) changes nothing.
TEST(Wildlife, RainSendsThemToShelter) {
    const WildManifest m = manifest();
    // Two copies of the same wild (one seed): one stays dry, the other gets the rain, and they are compared at the
    // same moment. (BUILD g1221: compared with itself a minute earlier, the wet one had also grown 3 minutes hungrier,
    // hunger 1/240 a second: everyone starving went out to graze, the burrowers too, and rain looked like it did the
    // opposite.)
    Wildlife w, dryTwin;
    for (Wildlife* x : { &w, &dryTwin }) {
        x->setKinds(kindsFor(m), m);
        x->setGround(hills);
        x->populate(makeWildEdge(m, 105.0f, 8), 8, 13.0f);
    }
    float clock = 0.0f;
    auto run = [&w, &dryTwin, &clock](float seconds) {
        for (const float t : khy::stepsBelow<float>(0.0f, seconds, 0.1f)) {
            const float hour = 13.0f + (clock + t) / 3600.0f;
            w.step(0.1f, hour, {});
            dryTwin.step(0.1f, hour, {});
        }
        clock += seconds;
    };
    struct Look {
        int grown = 0, outOfRain = 0, sheltering = 0, ignoring = 0, hidden = 0, cows = 0, cowsLow = 0;
        float home = 0.0f; // mean metres from the den of the grown ones that shelter
    };
    auto look = [&m](Wildlife& x) {
        Look l;
        int homes = 0;
        for (const Wildlife::Animal& a : x.animals()) {
            if (a.dead) continue;
            const khy::ai::Agent* ag = x.ai().agent(a.id);
            if (!ag) continue;
            const WildSpeciesDef& d = m.species[static_cast<size_t>(a.kind)];
            const std::string act = x.ai().actionName(a.id);
            const bool rainAct = act == "shelter" || act == "huddle";
            l.sheltering += rainAct;
            l.hidden += a.hidden;
            if (d.rain == WildSpeciesDef::Rain::Ignore) {
                l.ignoring += rainAct; // never: it has no such action
                continue;
            }
            if (a.age < 1.0f || a.dragging) continue; // the young follow their mothers, a hunter drags its kill
            ++l.grown;
            l.outOfRain += rainAct || act == "sleep"; // asleep at its time is out of the rain too
            if (d.id == "cow") {
                ++l.cows;
                l.cowsLow += act == "huddle";
            }
            if (d.rain != WildSpeciesDef::Rain::Huddle) {
                l.home += glm::length(glm::vec2(ag->position.x - ag->home.x, ag->position.z - ag->home.z));
                ++homes;
            }
        }
        if (homes) l.home /= static_cast<float>(homes);
        return l;
    };
    // The species file says who does what: the beaver ignores it, cows huddle, rabbits burrow, deer shelter.
    for (const WildSpeciesDef& d : m.species) {
        if (d.id == "beaver" || d.id == "goose") {
            EXPECT_EQ(d.rain, WildSpeciesDef::Rain::Ignore) << d.id;
        }
        if (d.id == "cow") {
            EXPECT_EQ(d.rain, WildSpeciesDef::Rain::Huddle);
        }
        if (d.id == "rabbit") {
            EXPECT_EQ(d.rain, WildSpeciesDef::Rain::Burrow);
        }
        if (d.id == "deer") {
            EXPECT_EQ(d.rain, WildSpeciesDef::Rain::Shelter);
        }
    }

    run(20.0f);
    EXPECT_EQ(look(w).sheltering, 0) << "no rain, no sheltering";
    EXPECT_FALSE(w.sheltering());

    w.setWeather(0.3f, false); // a drizzle: nothing yet
    EXPECT_FALSE(w.sheltering());
    w.setWeather(0.6f, false); // the engine's "rain"
    EXPECT_TRUE(w.sheltering());
    EXPECT_FLOAT_EQ(w.rainFelt(), 0.75f);
    ASSERT_FALSE(w.chronicle().empty());
    EXPECT_NE(w.chronicle().front().find("shelter"), std::string::npos) << w.chronicle().front();
    run(45.0f); // long enough to walk home; at 65 s hunger is at most 0.77, under the 0.85 that sends a starving one out
    const Look wet = look(w), dry = look(dryTwin);
    EXPECT_EQ(dry.sheltering, 0) << "the dry twin: no rain, no sheltering";
    std::printf("[ wildlife ] dry: %d of %d grown out of the rain, %.0f m from their dens, %d underground; rain: %d of %d, %.0f m, %d underground, %d of %d cows lying low\n",
                dry.outOfRain, dry.grown, static_cast<double>(dry.home), dry.hidden, wet.outOfRain, wet.grown, static_cast<double>(wet.home), wet.hidden,
                wet.cowsLow, wet.cows);
    for (const std::string& line : w.census()) std::printf("   %s\n", line.c_str());
    EXPECT_GT(wet.sheltering, 0);
    EXPECT_EQ(wet.ignoring, 0);
    // Most of the grown ones are out of the rain (the rest: starving, hunting, or running from something).
    EXPECT_GE(wet.outOfRain * 10, wet.grown * 6) << wet.outOfRain << " of " << wet.grown;
    EXPECT_GT(wet.outOfRain, dry.outOfRain);
    EXPECT_LT(wet.home, dry.home) << "they went home";
    EXPECT_GE(wet.hidden, dry.hidden) << "the burrowers went underground";
    EXPECT_GE(wet.cowsLow * 2, wet.cows) << "the cows lie low where they are";
    // What the follow panel says about one sheltering.
    bool said = false;
    for (size_t i = 0; i < w.animals().size() && !said; ++i)
        for (const std::string& line : w.describe(i)) said = said || line.find("till the rain stops") != std::string::npos;
    EXPECT_TRUE(said);

    // Still raining a little (above 0.2): they stay put. A drizzle: they come out.
    w.setWeather(0.25f, false);
    EXPECT_TRUE(w.sheltering());
    w.setWeather(0.1f, false);
    EXPECT_FALSE(w.sheltering());
    EXPECT_NE(w.chronicle().front().find("come out"), std::string::npos) << w.chronicle().front();
    run(30.0f);
    EXPECT_EQ(look(w).sheltering, 0) << "the rain is over";

    // A storm is a storm however light its rain.
    w.setWeather(0.0f, true);
    EXPECT_FLOAT_EQ(w.rainFelt(), 1.0f);
    EXPECT_NE(w.chronicle().front().find("storm"), std::string::npos) << w.chronicle().front();

    // Off: no rain action at all, setWeather does nothing (the animals as before row 32).
    Wildlife off;
    off.settings().weather = false;
    off.setKinds(kindsFor(m), m);
    off.setGround(hills);
    off.populate(makeWildEdge(m, 105.0f, 8), 8, 13.0f);
    off.setWeather(1.0f, true);
    EXPECT_FALSE(off.sheltering());
    for (const WildSpeciesDef& d : m.species) {
        if (const khy::ai::Species* s = off.ai().species(d.id)) {
            for (const khy::ai::UtilityAction& a : s->actions) {
                EXPECT_TRUE(a.name != "shelter" && a.name != "huddle") << d.id;
            }
        }
    }
    // A species file with a wrong rain is an error.
    const std::string bad = (khy_test::tempRoot() / "khy_wild_bad_rain.json").string();
    {
        std::ofstream o(bad);
        o << R"({"species":[{"id":"x","rain":"umbrella"}]})";
    }
    WildManifest out;
    std::string error;
    EXPECT_FALSE(loadWildManifest(bad, out, &error));
    EXPECT_NE(error.find("umbrella"), std::string::npos);
    std::filesystem::remove(bad);
}

// Row 31b: every animal has a card (khy/LifeProfile.h) from the live sim: species, age, den, what it's doing,
// its day, its needs and its mood.
TEST(Wildlife, EveryAnimalHasAProfile) {
    const WildManifest m = manifest();
    Wildlife w;
    w.setKinds(kindsFor(m), m);
    w.setGround(hills);
    w.populate(makeWildEdge(m, 105.0f, 9), 9, 15.0f);
    for (int f = 0; f < 600; ++f) w.step(0.1f, 15.0f + static_cast<float>(f) * 0.1f / 3600.0f, {});
    ASSERT_GT(w.size(), 100u);
    int young = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const Wildlife::Animal& a = w.animals()[i];
        const khy::LifeProfile p = w.profile(i);
        EXPECT_EQ(p.kind, khy::LifeProfile::Kind::Animal);
        EXPECT_EQ(p.name, w.name(i));
        EXPECT_FALSE(p.species.empty());
        EXPECT_FALSE(p.home.empty());
        if (a.dead) {
            EXPECT_EQ(p.mood, "dead");
            continue;
        }
        EXPECT_TRUE(p.complete()) << p.name;
        EXPECT_GE(p.needs.size(), 3u) << p.name << ": hunger, thirst, tiredness";
        if (a.age < 1.0f) {
            ++young;
            EXPECT_NE(p.age.find("grown"), std::string::npos) << p.name;
        }
        const std::vector<std::string> lines = khy::lifeProfileLines(p);
        ASSERT_GE(lines.size(), 7u);
        EXPECT_EQ(lines[0], p.name);
        EXPECT_EQ(lines[1].rfind(p.species, 0), 0u) << lines[1];
    }
    EXPECT_GT(young, 0);
    EXPECT_TRUE(w.profile(w.size()).name.empty());
}

// 10b: the raccoon and the cougar stood still on the PC (B32 on 40992f280): their walk and run clips never reached
// the bake. Every species asks for an idle, a walk and a run, and a pack's own names still find them.
TEST(Wildlife, EverySpeciesAsksForIdleWalkAndRun) {
    const WildManifest m = manifest();
    ASSERT_FALSE(m.species.empty());
    for (const WildSpeciesDef& d : m.species)
        for (khy::CrowdAction a : { khy::CrowdAction::Idle, khy::CrowdAction::Walk, khy::CrowdAction::Run })
            EXPECT_FALSE(d.actions[static_cast<size_t>(a)].empty()) << d.id << " asks for no " << khy::crowdActionName(a) << " clip";
}

TEST(Wildlife, APacksOwnWalkAndRunNamesAreFound) {
    std::array<std::vector<std::string>, khy::kCrowdActions> names{};
    names[static_cast<size_t>(khy::CrowdAction::Walk)] = { "Rac_Walk 1" }; // the manifest's (not in the files)
    const std::vector<std::string> files = { "Rac_Idle01",        "Rac_Walk Back",   "Rac_Walk Forward", "Rac_Turn Left Walk", "Rac_Trot Forward",
                                             "Rac_Run Start",     "Rac_Run Forward", "Rac_Run End",      "Coug_Gallop",        "Armature|Rac_Swim Forward",
                                             "Rac_Death1",        "Rac_Idle Smell" };
    addLooseClipNames(names, files);
    const auto& walk = names[static_cast<size_t>(khy::CrowdAction::Walk)];
    ASSERT_GE(walk.size(), 2u);
    EXPECT_EQ(walk[0], "Rac_Walk 1") << "the manifest's names stay first";
    EXPECT_EQ(walk[1], "Rac_Walk Forward");
    EXPECT_EQ(std::count(walk.begin(), walk.end(), std::string("Rac_Walk Back")), 0);
    EXPECT_EQ(std::count(walk.begin(), walk.end(), std::string("Rac_Turn Left Walk")), 0);
    const auto& run = names[static_cast<size_t>(khy::CrowdAction::Run)];
    ASSERT_FALSE(run.empty());
    EXPECT_EQ(run[0], "Rac_Run Forward");
    EXPECT_EQ(std::count(run.begin(), run.end(), std::string("Rac_Run Start")), 0);
    EXPECT_EQ(std::count(run.begin(), run.end(), std::string("Rac_Run End")), 0);
    EXPECT_EQ(std::count(run.begin(), run.end(), std::string("Coug_Gallop")), 1);
    EXPECT_EQ(names[static_cast<size_t>(khy::CrowdAction::Trot)].front(), "Rac_Trot Forward");
    EXPECT_EQ(names[static_cast<size_t>(khy::CrowdAction::Idle)].front(), "Rac_Idle01");
    EXPECT_EQ(names[static_cast<size_t>(khy::CrowdAction::Swim)].front(), "Armature|Rac_Swim Forward");
}

TEST(Wildlife, AClipGlobWithTwoStarsTakesTheSubfolders) {
    const fs::path dir = khy_test::tempRoot() / "khy_wild_glob";
    fs::remove_all(dir);
    fs::create_directories(dir / "Cougar/Anims/Locomotion");
    fs::create_directories(dir / "Cougar/Anims/Sneak");
    for (const char* f : { "Cougar/Anims/Coug_Idle01.fbx", "Cougar/Anims/Locomotion/Coug_Walk.fbx", "Cougar/Anims/Sneak/Coug_Sneak.fbx", "Cougar/Anims/notes.txt" })
        std::ofstream(dir / f) << "x";
    const std::vector<std::string> deep = wildGlob(dir.string(), "Cougar/Anims/**/*.fbx");
    EXPECT_EQ(deep.size(), 3u);
    EXPECT_EQ(wildGlob(dir.string(), "Cougar/Anims/*.fbx").size(), 1u) << "one star stays in its folder";
    fs::remove_all(dir);
}

TEST(Wildlife, OnASlopeNoFeetFloat) {
    WildManifest m;
    WildSpeciesDef d;
    d.id = "cougar";
    d.height = 0.85f;
    d.length = 1.6f;
    m.species.push_back(d);
    Wildlife w;
    w.setKinds({ Wildlife::Kind{} }, m);
    w.setGround([](float x, float) { return x; }); // 45 degrees, uphill to +X
    Wildlife::Animal a;
    khy::ai::Agent up;
    up.position = glm::vec3(0.0f);
    up.yaw = 90.0f; // facing +X: up the slope
    EXPECT_NEAR(w.feetY(a, up), -0.8f, 1e-4f) << "lowered to the ground under its tail";
    khy::ai::Agent across = up;
    across.yaw = 0.0f; // along the slope's level line
    EXPECT_NEAR(w.feetY(a, across), 0.0f, 1e-4f);
}
