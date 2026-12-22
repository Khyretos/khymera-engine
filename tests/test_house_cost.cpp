// What a fully kitted breakable house costs (Kees 2026-11-29: "worst case scenario, house fully kitted out ... walls
// and stucco ... sinks, kitchens ... how would that perform?"). A 10 x 8 m one-storey house made the way Kreative
// Destruction builds its hut: walls of studs with drywall inside, sheathing and stucco outside, every sheet screwed to
// the studs it covers; a concrete floor; a kitchen (cabinets, worktop, sink, fridge, stove), a bathroom and 150 small
// things (chairs, bottles, lamps, plates). Everything is breakable. Measured: what it takes to make, the memory, the
// triangles a whole house draws, and the step (physics, breakables, fasteners) while it stands and while one wall is
// being knocked down; then the same house cut lazily (nothing cut up front, each hit cuts round itself). CPU only (no GPU here): the draw side is counted, not timed.
#include "khy/Fasteners.h"
#include "khy/Platform.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

// Resident memory now (MB): the engine's own reading, on every platform.
double residentMb() { return khy::platform::residentMemoryMb(); }

struct House {
    khy::RigidWorld w;
    khy::RigidBreakables br{ w };
    khy::Fasteners screws{ br };
    std::vector<khy::RigidBreakables::ObjectId> walls, things;
    size_t sheets = 0, letGo = 0;
    double wallCutMs = 0, wallAddMs = 0, screwMs = 0, thingCutMs = 0, thingAddMs = 0;

    // Lazy: nothing is cut up front; every part is one piece and a hit cuts round itself (Options::fracture,
    // RigidBreakables "real fracture"): the house is ready at once, the cutting is paid where and when it is hit.
    bool lazy = false;
    explicit House(int threads, bool lazyCut = false) : w([threads] {
        khy::RigidWorld::Settings s;
        s.threads = threads;
        return s;
    }()) {
        lazy = lazyCut;
        screws.onLetGo = [this](khy::Fasteners::Id, const khy::Fastener&) { ++letGo; };
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
    }

    static khy::RigidFracture::Material material(const char* name) {
        khy::RigidFracture::Material m;
        EXPECT_TRUE(khy::structureMaterial(name, m)) << name;
        return m;
    }

    // One wall `length` long along x (turned by `yaw` about its start `at`): studs every 0.4 m, drywall inside,
    // sheathing and stucco outside (`outside`), each sheet screwed to every stud it covers every 0.3 m up.
    void wall(glm::vec3 at, float length, bool outside, bool alongZ) {
        const float h = 2.6f, stud = 0.05f, depth = 0.1f, sheetW = 1.2f;
        std::vector<khy::StructurePart> parts;
        std::vector<float> studX;
        for (int xStep = 0; float(xStep) * 0.4f <= length - stud + 1e-3f; ++xStep) {
            const float x = float(xStep) * 0.4f;
            studX.push_back(x + stud * 0.5f);
        }
        for (float x : studX) {
            khy::StructurePart p;
            p.centre = glm::vec3(x, h * 0.5f, 0.0f);
            p.size = glm::vec3(stud, h, depth);
            p.material = 0;
            p.anchor = true;
            parts.push_back(p);
        }
        // Sheets: z > 0 inside (drywall 12 mm), z < 0 outside (sheathing 12 mm, then stucco 20 mm on it).
        struct Layer { float z, thick; uint8_t mat; float chunk; };
        std::vector<Layer> layers = { { depth * 0.5f + 0.006f, 0.012f, 1, 0.35f } };
        if (outside) {
            layers.push_back({ -depth * 0.5f - 0.006f, 0.012f, 0, 0.4f });
            layers.push_back({ -depth * 0.5f - 0.012f - 0.01f, 0.02f, 2, 0.4f });
        }
        std::vector<std::pair<size_t, Layer>> sheetParts;
        for (const Layer& l : layers)
            for (int x0Step = 0; float(x0Step) * sheetW < length - 1e-3f; ++x0Step) {
                const float x0 = float(x0Step) * sheetW;
                const float x1 = std::min(length, x0 + sheetW);
                khy::StructurePart p;
                p.centre = glm::vec3((x0 + x1) * 0.5f, h * 0.5f, l.z);
                p.size = glm::vec3(x1 - x0, h, l.thick);
                p.material = l.mat;
                p.chunk = lazy ? 0.0f : l.chunk;
                p.seed = uint32_t(parts.size() + 1);
                sheetParts.emplace_back(parts.size(), l);
                parts.push_back(p);
            }
        khy::StructureOptions so;
        so.cell = 0.05f;
        const auto cut = Clock::now();
        khy::RigidFracture f = khy::makeStructure(parts, { material("wood"), material("brick") /* drywall: gypsum breaks like a soft brick */, material("concrete") }, so);
        wallCutMs += msSince(cut);
        const auto added = Clock::now();
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.fracture.enabled = lazy;
        o.density = 600.0f;
        const glm::quat turn = alongZ ? glm::angleAxis(glm::radians(-90.0f), glm::vec3(0, 1, 0)) : glm::quat(1, 0, 0, 0);
        const auto id = br.add(std::move(f), at, turn, o);
        walls.push_back(id);
        wallAddMs += msSince(added);
        const auto screwed = Clock::now();
        // Screws: through each drywall and sheathing sheet into the studs behind it (stucco is held by its bonds).
        for (const auto& [index, l] : sheetParts) {
            if (l.mat == 2) continue;
            ++sheets;
            const khy::StructurePart& s = parts[index];
            const float x0 = s.centre.x - s.size.x * 0.5f, x1 = s.centre.x + s.size.x * 0.5f;
            const float face = l.z > 0.0f ? l.z + l.thick * 0.5f : l.z - l.thick * 0.5f;
            const glm::vec3 inward(0.0f, 0.0f, l.z > 0.0f ? -1.0f : 1.0f);
            for (float x : studX) {
                if (x < x0 || x > x1) continue;
                for (int yStep = 0; 0.15f + float(yStep) * 0.3f < h - 0.1f; ++yStep) {
                    const float y = 0.15f + float(yStep) * 0.3f;
                    khy::FastenerDesc d;
                    d.kind = khy::FastenerKind::Screw;
                    d.position = at + turn * glm::vec3(x, y, face);
                    d.axis = turn * inward;
                    screws.add(d);
                }
            }
        }
        screwMs += msSince(screwed);
    }

    // One breakable thing (a cabinet, a bottle): a box of `mat` cut in pieces `chunk` wide (0 = whole).
    void thing(glm::vec3 centre, glm::vec3 size, const char* mat, float chunk) {
        khy::StructurePart p;
        p.size = size;
        p.chunk = lazy ? 0.0f : chunk;
        p.seed = uint32_t(things.size() + 7);
        khy::StructureOptions so;
        so.cell = std::clamp(std::min({ size.x, size.y, size.z }) * 0.25f, 0.01f, 0.05f);
        khy::RigidFracture::Material m = material(mat);
        khy::RigidBreakables::Options o;
        o.density = m.density;
        o.fracture.enabled = lazy;
        const auto cut = Clock::now();
        khy::RigidFracture f = khy::makeStructure({ p }, { m }, so);
        thingCutMs += msSince(cut);
        const auto added = Clock::now();
        things.push_back(br.add(std::move(f), centre, glm::quat(1, 0, 0, 0), o));
        thingAddMs += msSince(added);
    }

    void build() {
        // The floor.
        thing(glm::vec3(5.0f, 0.1f, 4.0f), glm::vec3(10.0f, 0.2f, 8.0f), "concrete", 0.0f);
        const float y = 0.2f;
        // Outside walls and three inside ones (kitchen, bathroom, bedroom).
        wall(glm::vec3(0.0f, y, 0.0f), 10.0f, true, false);
        wall(glm::vec3(0.0f, y, 8.0f), 10.0f, true, false);
        wall(glm::vec3(0.0f, y, 0.0f), 8.0f, true, true);
        wall(glm::vec3(10.0f, y, 0.0f), 8.0f, true, true);
        wall(glm::vec3(4.0f, y, 0.2f), 7.6f, false, true);
        wall(glm::vec3(4.2f, y, 4.0f), 5.6f, false, false);
        wall(glm::vec3(7.0f, y, 4.2f), 3.6f, false, true);
        // The kitchen: 8 cabinets, a stone worktop, a steel sink, a fridge and a stove.
        for (int i = 0; i < 8; ++i) thing(glm::vec3(0.6f + 0.62f * float(i), y + 0.45f, 0.5f), glm::vec3(0.6f, 0.9f, 0.6f), "wood", 0.2f);
        thing(glm::vec3(2.8f, y + 0.92f, 0.5f), glm::vec3(5.0f, 0.04f, 0.62f), "stone", 0.3f);
        thing(glm::vec3(1.5f, y + 0.85f, 0.5f), glm::vec3(0.6f, 0.12f, 0.45f), "steel", 0.0f);
        thing(glm::vec3(5.5f, y + 0.9f, 0.5f), glm::vec3(0.7f, 1.8f, 0.7f), "steel", 0.0f);
        thing(glm::vec3(3.2f, y + 0.45f, 1.4f), glm::vec3(0.6f, 0.9f, 0.6f), "steel", 0.0f);
        // The bathroom: toilet, basin, bath (ceramic as stone), a mirror (glass).
        thing(glm::vec3(8.0f, y + 0.2f, 7.4f), glm::vec3(0.4f, 0.4f, 0.6f), "stone", 0.12f);
        thing(glm::vec3(9.0f, y + 0.8f, 7.6f), glm::vec3(0.5f, 0.15f, 0.4f), "stone", 0.12f);
        thing(glm::vec3(8.5f, y + 0.3f, 5.0f), glm::vec3(1.7f, 0.6f, 0.75f), "stone", 0.25f);
        thing(glm::vec3(9.0f, y + 1.5f, 7.9f), glm::vec3(0.6f, 0.8f, 0.01f), "glass", 0.15f);
        // 150 small things on the floor round the rooms: chairs, plates, bottles, lamps.
        const char* mats[] = { "wood", "glass", "plastic", "wood", "stone" };
        for (int i = 0; i < 150; ++i) {
            const float s = 0.12f + 0.06f * float(i % 5);
            const glm::vec3 at(0.8f + 0.6f * float(i % 14), y + s * 0.5f + 0.001f, 1.6f + 0.7f * float((i / 14) % 9));
            thing(at, glm::vec3(s, s * 1.3f, s), mats[i % 5], s * 0.5f);
        }
    }

    size_t pieces() const {
        size_t n = 0;
        for (auto id : walls) n += br.fracture(id)->chunks.size();
        for (auto id : things) n += br.fracture(id)->chunks.size();
        return n;
    }
    size_t bonds() const {
        size_t n = 0;
        for (auto id : walls) n += br.fracture(id)->bonds.size();
        for (auto id : things) n += br.fracture(id)->bonds.size();
        return n;
    }
    size_t bodies() const {
        size_t n = 0;
        for (auto id : walls) n += br.bodyCount(id);
        for (auto id : things) n += br.bodyCount(id);
        return n;
    }
    // Triangles drawn for it whole: every piece's share of the outside.
    size_t triangles() const {
        size_t n = 0;
        for (auto list : { &walls, &things })
            for (auto id : *list)
                for (const auto& c : br.fracture(id)->chunks) n += c.outerFaces.size() / 3;
        return n;
    }

    struct Times { double world = 0, breakables = 0, fasteners = 0, worst = 0; int steps = 0; };
    Times run(int steps, const std::function<void(int)>& each = {}) {
        Times t;
        for (int i = 0; i < steps; ++i) {
            if (each) each(i);
            const auto a = Clock::now();
            w.step(1.0f / 60.0f);
            const auto b = Clock::now();
            br.step(1.0f / 60.0f, w.takeContacts());
            const auto c = Clock::now();
            screws.update(1.0f / 60.0f);
            const auto d = Clock::now();
            const double wa = std::chrono::duration<double, std::milli>(b - a).count();
            const double bb = std::chrono::duration<double, std::milli>(c - b).count();
            const double fc = std::chrono::duration<double, std::milli>(d - c).count();
            t.world += wa;
            t.breakables += bb;
            t.fasteners += fc;
            t.worst = std::max(t.worst, wa + bb + fc);
        }
        t.steps = steps;
        return t;
    }
};

void print(const char* what, const House::Times& t) {
    const double n = std::max(1, t.steps);
    std::printf("[ house ] %-34s step %.2f ms (physics %.2f, breakables %.2f, fasteners %.3f), worst %.2f ms\n", what,
                (t.world + t.breakables + t.fasteners) / n, t.world / n, t.breakables / n, t.fasteners / n, t.worst);
}

} // namespace

TEST(HouseCost, AFullyKittedBreakableHouse) {
    // About 35 s on 4 cloud cores (the cutting): a measurement, run on purpose with KHY_HOUSE_BENCH=1.
    if (const char* on = std::getenv("KHY_HOUSE_BENCH"); !on || on[0] != '1') GTEST_SKIP() << "KHY_HOUSE_BENCH=1 runs it";
    for (const bool lazy : { false, true }) {
        const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
        const double before = residentMb();
        const auto made = Clock::now();
        House h(-1, lazy);
        h.build();
        const double makeMs = msSince(made);
        const double mb = residentMb() - before;
        std::printf("[ house%s ] %u cores; made in %.0f ms: %zu walls + %zu things, %zu pieces, %zu bonds, %zu bodies, %zu screws on %zu sheets\n",
                    lazy ? " lazy" : "", cores, makeMs, h.walls.size(), h.things.size(), h.pieces(), h.bonds(), h.bodies(), h.screws.holding(), h.sheets);
        std::printf("[ house ] making: walls cut %.0f ms + added %.0f ms, screws %.0f ms, things cut %.0f ms + added %.0f ms\n", h.wallCutMs,
                    h.wallAddMs, h.screwMs, h.thingCutMs, h.thingAddMs);
        std::printf("[ house ] memory %.0f MB; drawn whole: %zu triangles\n", mb, h.triangles());
        EXPECT_GT(h.screws.holding(), 1000u) << "screws found their sheets and studs";
        print("settling (2 s)", h.run(120));
        print("standing, nothing touched (2 s)", h.run(120));
        // Working on one wall: a sledge blow on the kitchen wall twice a second (KD's sledge: radius 0.9, push 22).
        const House::Times work = h.run(240, [&](int i) {
            if (i % 30 == 0) h.br.blast(glm::vec3(1.0f + 0.25f * float(i / 30), 1.2f, -0.05f), 60.0f, 0.5f, 4.0f);
        });
        print("one wall knocked down (4 s)", work);
        std::printf("[ house ] after: %zu bodies, %zu screws holding, %zu let go\n", h.bodies(), h.screws.holding(), h.letGo);
        print("rubble settling (4 s)", h.run(240));
        print("standing again (2 s)", h.run(120));
    }
}
