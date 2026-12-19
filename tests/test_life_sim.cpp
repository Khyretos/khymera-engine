#include "khy/BigCrowd.h"
#include "khy/Index.h"
#include "khy/LifeSim.h"
#include "khy/TaskPool.h"

#include "TownLayout.h"
#include "TownLife.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace {

// A small town: a 5 x 5 grid of walkway corners 20 m apart, a crossing in the middle.
struct SmallTown {
    khy::CrowdWalkMap map;
    std::vector<khy::CrowdSpot> spots;
    std::vector<khy::LifePlace> places;
    std::vector<khy::LifeJobSlot> jobs;
    int plaza = -1, office = -1, post = -1;
};

SmallTown smallTown() {
    SmallTown t;
    const int n = 5;
    std::vector<uint32_t> id(static_cast<size_t>(n * n));
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x)
            id[khy::toIndex(z * n + x)] = t.map.addNode(glm::vec3(static_cast<float>(x) * 20.0f, 0.0f, static_cast<float>(z) * 20.0f), 3.0f);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            if (x + 1 < n) t.map.link(id[khy::toIndex(z * n + x)], id[khy::toIndex(z * n + x + 1)], (z == 2 && x == 1) ? 0 : -1);
            if (z + 1 < n) t.map.link(id[khy::toIndex(z * n + x)], id[khy::toIndex((z + 1) * n + x)]);
        }
    auto node = [&](int x, int z) { return id[khy::toIndex(z * n + x)]; };
    auto place = [&](const char* name, khy::LifePlaceKind kind, uint32_t at) {
        khy::LifePlace p;
        p.name = name;
        p.kind = kind;
        p.node = at;
        t.places.push_back(p);
        return static_cast<int>(t.places.size() - 1);
    };
    auto job = [&](int at, khy::LifeJob j, int start, int end, uint8_t days, int count) {
        khy::LifeJobSlot s;
        s.place = static_cast<uint32_t>(at);
        s.job = j;
        s.start = start;
        s.end = end;
        s.days = days;
        s.count = count;
        t.jobs.push_back(s);
    };
    // Homes round the edge: 6 x 12 households of up to 4: room for everyone.
    for (int k = 0; k < 6; ++k) {
        const int h = place("Flats", khy::LifePlaceKind::Home, node(k % 5, k < 5 ? 0 : 4));
        t.places[static_cast<size_t>(h)].homes = 16;
    }
    const int shop = place("Shop", khy::LifePlaceKind::Shop, node(1, 1));
    t.places[static_cast<size_t>(shop)].opens = 9 * 60;
    t.places[static_cast<size_t>(shop)].closes = 18 * 60;
    const int bakery = place("Bakery", khy::LifePlaceKind::Bakery, node(3, 1));
    t.places[static_cast<size_t>(bakery)].opens = 7 * 60;
    t.places[static_cast<size_t>(bakery)].closes = 15 * 60;
    const int cafe = place("Cafe", khy::LifePlaceKind::Cafe, node(1, 3));
    t.places[static_cast<size_t>(cafe)].opens = 7 * 60;
    t.places[static_cast<size_t>(cafe)].closes = 23 * 60;
    t.office = place("Office", khy::LifePlaceKind::Office, node(3, 3));
    place("Park", khy::LifePlaceKind::Park, node(4, 2));
    t.places.back().outdoor = true;
    t.plaza = place("Plaza", khy::LifePlaceKind::Plaza, node(2, 2));
    t.places.back().outdoor = true;
    place("Bus stop", khy::LifePlaceKind::BusStop, node(0, 2));
    // The plaza: the busker's pitch (staff only), the audience (only while the busker plays), two tables.
    khy::CrowdSpot pitch;
    pitch.pos = glm::vec3(40.0f, 0.0f, 43.0f);
    pitch.action = khy::CrowdAction::Dance;
    pitch.staffOnly = true;
    t.spots.push_back(pitch);
    t.post = 0;
    khy::CrowdSpot audience;
    audience.pos = glm::vec3(40.0f, 0.0f, 38.0f);
    audience.action = khy::CrowdAction::Cheer;
    audience.spread = 2.0f;
    audience.capacity = 8;
    audience.needs = 0;
    t.spots.push_back(audience);
    for (int k = 0; k < 2; ++k) {
        khy::CrowdSpot table;
        table.pos = glm::vec3(36.0f + 8.0f * static_cast<float>(k), 0.0f, 37.0f);
        table.action = khy::CrowdAction::SitTalk;
        table.capacity = 1;
        t.spots.push_back(table);
        t.places[static_cast<size_t>(t.plaza)].seats.push_back(static_cast<int>(t.spots.size() - 1));
    }
    t.places[static_cast<size_t>(t.plaza)].post = t.post;
    job(shop, khy::LifeJob::ShopAssistant, 9 * 60, 18 * 60, 0x3F, 3);
    job(bakery, khy::LifeJob::Baker, 6 * 60, 14 * 60, 0x3F, 2);
    job(cafe, khy::LifeJob::CafeStaff, 15 * 60, 23 * 60, 0x7F, 2);
    job(t.office, khy::LifeJob::OfficeWorker, 9 * 60, 17 * 60, 0x1F, 60);
    job(t.plaza, khy::LifeJob::Busker, 12 * 60, 19 * 60, 0x7F, 1);
    job(0, khy::LifeJob::Sweeper, 6 * 60, 14 * 60, 0x7F, 2);
    return t;
}

struct World {
    SmallTown layout = smallTown();
    khy::CrowdTown town;
    khy::LifeSim life;
    explicit World(uint64_t seed = 7, float hour = 3.0f, uint32_t people = 200) {
        town.setMap(layout.map);
        town.setSpots(layout.spots);
        town.populate(people, { 2, 3 }, seed);
        life.setPlaces(layout.places, layout.jobs);
        life.settings().timeScale = 30.0f; // the demo's default
        life.populate(town, seed, 0, hour);
    }
    // Real seconds at 30 ticks a second.
    void run(float seconds, khy::TaskPool* pool = nullptr) {
        const int ticks = static_cast<int>(seconds * 30.0f);
        for (int k = 0; k < ticks; ++k) {
            life.step(1.0f / 30.0f, town);
            town.step(1.0f / 30.0f, pool);
        }
    }
    // Until the town's clock reads `hour` (today or on a later day).
    void runTo(float hour, khy::TaskPool* pool = nullptr) {
        double m = std::floor(life.minutes() / khy::kLifeDay) * khy::kLifeDay + static_cast<double>(hour) * 60.0;
        if (m <= life.minutes()) m += khy::kLifeDay;
        while (life.minutes() < m) {
            life.step(1.0f / 30.0f, town);
            town.step(1.0f / 30.0f, pool);
        }
    }
};

} // namespace

TEST(LifeSim, EveryoneLivesSomewhereAndTheJobsAreTaken) {
    World w;
    ASSERT_EQ(w.life.size(), 200u);
    std::vector<int> taken(w.layout.jobs.size(), 0);
    int retired = 0, outOfTown = 0;
    for (const khy::LifeResident& r : w.life.residents()) {
        ASSERT_GE(r.home, 0);
        EXPECT_EQ(w.life.places()[static_cast<size_t>(r.home)].kind, khy::LifePlaceKind::Home);
        EXPECT_GT(r.steps, 2u);
        // A plan is a day: in order, starts asleep and ends asleep.
        EXPECT_EQ(r.plan[0].what, khy::LifeActivity::Sleep);
        EXPECT_EQ(r.plan[r.steps - 1].what, khy::LifeActivity::Sleep);
        for (uint8_t k = 0; k + 1 < r.steps; ++k) {
            EXPECT_LT(r.plan[k].start, r.plan[k + 1].start);
            EXPECT_EQ(r.plan[k].end, r.plan[k + 1].start);
        }
        retired += r.job == khy::LifeJob::Retired;
        outOfTown += r.job == khy::LifeJob::OutOfTown;
        for (size_t s = 0; s < w.layout.jobs.size(); ++s)
            if (w.layout.jobs[s].job == r.job && (r.job == khy::LifeJob::Sweeper || static_cast<uint32_t>(r.work) == w.layout.jobs[s].place)) ++taken[s];
    }
    for (size_t s = 0; s < w.layout.jobs.size(); ++s) EXPECT_EQ(taken[s], w.layout.jobs[s].count) << "job slot " << s;
    EXPECT_GT(retired, 10);
    EXPECT_GT(outOfTown, 0);
    // At 3 in the morning everyone is indoors and nobody is drawn.
    const khy::LifeCensus c = w.life.census();
    EXPECT_EQ(c.inside, 200u);
    for (size_t i = 0; i < w.town.size(); ++i) EXPECT_TRUE(w.town.hidden(i));
    std::vector<khy::CrowdAgentGpu> gpu;
    w.town.write(gpu, 1.0f);
    for (const khy::CrowdAgentGpu& g : gpu) EXPECT_LT(g.spare, 0.0f);
}

TEST(LifeSim, AWorkingDay) {
    World w; // Monday, 03:00
    w.runTo(8.5f);
    const khy::LifeCensus rush = w.life.census();
    EXPECT_GT(rush.walking, 10u) << "people on their way at half past eight";
    w.runTo(10.5f);
    // Office workers are at the office mid-morning.
    int office = 0, there = 0;
    for (const khy::LifeResident& r : w.life.residents()) {
        if (r.job != khy::LifeJob::OfficeWorker) continue;
        ++office;
        there += r.where == khy::LifeResident::Where::Inside && r.at == w.layout.office;
    }
    ASSERT_GT(office, 40);
    EXPECT_GT(there, office * 8 / 10);
    // The busker plays from noon, and then the audience may gather.
    w.runTo(13.0f);
    EXPECT_TRUE(w.town.spotTaken(w.layout.post));
    int busking = 0;
    for (const khy::LifeResident& r : w.life.residents())
        busking += r.job == khy::LifeJob::Busker && r.where == khy::LifeResident::Where::AtPost;
    EXPECT_EQ(busking, 1);
    // Errands go to places that are open then.
    for (const khy::LifeResident& r : w.life.residents())
        for (uint8_t k = 0; k < r.steps; ++k) {
            if (r.plan[k].what != khy::LifeActivity::Shopping || r.plan[k].place < 0) continue;
            EXPECT_TRUE(w.life.places()[static_cast<size_t>(r.plan[k].place)].openAt((r.plan[k].start + khy::kLifeDayStart) % khy::kLifeDay + 10));
        }
    // Late at night the streets are empty again.
    w.runTo(3.5f);
    const khy::LifeCensus night = w.life.census();
    EXPECT_GT(night.inside, 190u);
    EXPECT_EQ(w.life.day(), 1);
}

// The wild edge (docs/WILDLIFE.md): a cottage up a trail over a hill is lived
// in before the flats, its people walk the trail on the hill's ground, and
// the farmers are at the paddock in the morning.
TEST(LifeSim, CottagesAndTheFarm) {
    SmallTown t = smallTown();
    // A trail from the corner (80, 0, 80) out to a cottage and on to a farm, over a hill.
    uint32_t last = 24; // node (4, 4)
    std::vector<uint32_t> trail;
    for (int k = 1; k <= 20; ++k) {
        last = [&] {
            const uint32_t n = t.map.addNode(glm::vec3(80.0f + 6.0f * static_cast<float>(k), 0.0f, 80.0f), 1.6f);
            t.map.link(last, n);
            return n;
        }();
        trail.push_back(last);
    }
    khy::LifePlace cottage;
    cottage.name = "Cottage A";
    cottage.kind = khy::LifePlaceKind::Home;
    cottage.node = trail[9];
    cottage.homes = 1;
    cottage.first = true;
    t.places.push_back(cottage);
    const int cottageAt = static_cast<int>(t.places.size() - 1);
    khy::CrowdSpot paddock;
    paddock.pos = glm::vec3(206.0f, 0.0f, 84.0f);
    paddock.spread = 6.0f;
    paddock.capacity = 4;
    paddock.staffOnly = true;
    t.spots.push_back(paddock);
    khy::LifePlace farm;
    farm.name = "the farm";
    farm.kind = khy::LifePlaceKind::Farm;
    farm.node = trail.back();
    farm.outdoor = true;
    farm.opens = 5 * 60;
    farm.closes = 20 * 60;
    farm.post = static_cast<int>(t.spots.size() - 1);
    t.places.push_back(farm);
    khy::LifeJobSlot farmers;
    farmers.place = static_cast<uint32_t>(t.places.size() - 1);
    farmers.job = khy::LifeJob::Farmer;
    farmers.start = 6 * 60;
    farmers.end = 14 * 60;
    farmers.days = 0x7F;
    farmers.count = 2;
    t.jobs.push_back(farmers);

    auto hill = [](float x, float z) { return 0.05f * std::max(0.0f, x - 82.0f) + 0.0f * z; };
    khy::CrowdTown town;
    town.setMap(t.map);
    town.setSpots(t.spots);
    town.setGround([&](float x, float z, float& y) {
        if (x < 82.0f) return false; // the town's own pavements
        y = hill(x, z);
        return true;
    });
    town.populate(400, { 2, 3 }, 5);
    khy::LifeSim life;
    life.setPlaces(t.places, t.jobs);
    life.settings().timeScale = 30.0f;
    life.populate(town, 5, 0, 5.0f);
    int cottagers = 0;
    for (const khy::LifeResident& r : life.residents()) cottagers += r.home == cottageAt;
    EXPECT_GE(cottagers, 1); // lived in, though the flats are full
    float highest = 0.0f;
    bool onTheHill = true;
    std::vector<khy::CrowdAgentGpu> gpu;
    while (life.hour() < 9.0f) {
        life.step(1.0f / 30.0f, town);
        town.step(1.0f / 30.0f, nullptr);
        town.write(gpu, 1.0f);
        for (size_t i = 0; i < town.size(); ++i) {
            if (town.hidden(i)) continue;
            const glm::vec3 p(gpu[i].posYaw);
            if (p.x > 83.0f) {
                onTheHill = onTheHill && std::fabs(p.y - hill(p.x, p.z)) < 0.25f;
                highest = std::max(highest, p.y);
            }
        }
    }
    EXPECT_TRUE(onTheHill);
    EXPECT_GT(highest, 3.0f); // someone went up the trail
    int atPost = 0;
    for (const khy::LifeResident& r : life.residents()) atPost += r.job == khy::LifeJob::Farmer && r.where == khy::LifeResident::Where::AtPost;
    EXPECT_EQ(atPost, 2);
    EXPECT_STREQ(khy::lifeJobName(khy::LifeJob::Farmer), "farmer");
}

TEST(LifeSim, FurnishedPlacesKeepTheirPeopleInSight) {
    // A cottage with two beds and a couch, and the cafe with a counter and two chairs: the people in
    // them are drawn there (at the spots, on the floor's height), not hidden at the door.
    SmallTown t = smallTown();
    auto inside = [&](glm::vec3 pos, khy::CrowdAction action, int capacity = 1, float spread = 0.0f) {
        khy::CrowdSpot s;
        s.pos = pos;
        s.action = action;
        s.capacity = capacity;
        s.spread = spread;
        s.staffOnly = true;
        s.inside = true;
        t.spots.push_back(s);
        return static_cast<int>(t.spots.size() - 1);
    };
    khy::LifePlace cottage;
    cottage.name = "Cottage A";
    cottage.kind = khy::LifePlaceKind::Home;
    cottage.node = 24; // the corner (80, 0, 80)
    cottage.homes = 1;
    cottage.first = true;
    cottage.interior = true;
    for (float x : { 84.0f, 85.0f }) cottage.beds.push_back(inside(glm::vec3(x, 1.8f, 84.0f), khy::CrowdAction::Sleep));
    for (float x : { 84.0f, 84.6f, 85.2f }) cottage.seats.push_back(inside(glm::vec3(x, 1.0f, 86.0f), khy::CrowdAction::Sit));
    t.places.push_back(cottage);
    const int cottageAt = static_cast<int>(t.places.size() - 1);
    int cafeAt = -1;
    for (size_t p = 0; p < t.places.size(); ++p)
        if (t.places[p].kind == khy::LifePlaceKind::Cafe) cafeAt = static_cast<int>(p);
    ASSERT_GE(cafeAt, 0);
    khy::LifePlace& cafe = t.places[static_cast<size_t>(cafeAt)];
    cafe.interior = true;
    cafe.post = inside(glm::vec3(18.0f, 0.0f, 58.0f), khy::CrowdAction::Idle, 2, 0.8f);
    for (float x : { 17.0f, 19.0f }) cafe.seats.push_back(inside(glm::vec3(x, 0.0f, 61.0f), khy::CrowdAction::Sit));

    khy::CrowdTown town;
    town.setMap(t.map);
    town.setSpots(t.spots);
    town.populate(200, { 2, 3 }, 9);
    khy::LifeSim life;
    life.setPlaces(t.places, t.jobs);
    life.settings().timeScale = 30.0f;
    life.populate(town, 9, 0, 3.0f);
    auto step = [&](float hour) {
        double m = std::floor(life.minutes() / khy::kLifeDay) * khy::kLifeDay + static_cast<double>(hour) * 60.0;
        if (m <= life.minutes()) m += khy::kLifeDay;
        while (life.minutes() < m) {
            life.step(1.0f / 30.0f, town);
            town.step(1.0f / 30.0f, nullptr);
        }
    };
    auto isOneOf = [](int spot, const std::vector<int>& list) { return std::find(list.begin(), list.end(), spot) != list.end(); };
    auto spotOf = [&](size_t i) { return town.walkers()[i].spot; };

    // 03:00: the cottage's people asleep in its beds (those beyond two in another room).
    int inBed = 0, out = 0, family = 0;
    for (size_t i = 0; i < life.size(); ++i) {
        const khy::LifeResident& r = life.residents()[i];
        if (r.home != cottageAt) continue;
        ++family;
        ASSERT_EQ(r.where, khy::LifeResident::Where::Inside);
        if (town.hidden(i)) {
            ++out;
            continue;
        }
        const khy::CrowdTown::Walker& w = town.walkers()[i];
        EXPECT_TRUE(isOneOf(w.spot, cottage.beds)) << i;
        EXPECT_EQ(w.state, khy::CrowdTown::AtSpot);
        EXPECT_NEAR(w.pos.y, 1.8f, 1e-4f); // on the mattress
        ++inBed;
    }
    ASSERT_GE(family, 1);
    EXPECT_EQ(inBed, std::min(family, 2));
    EXPECT_EQ(out, family - inBed);
    // Lying still the night through: nobody drifts off the bed, the ground isn't under them.
    step(4.5f);
    for (size_t i = 0; i < life.size(); ++i)
        if (life.residents()[i].home == cottageAt && isOneOf(spotOf(i), cottage.beds)) { EXPECT_NEAR(town.walkers()[i].pos.y, 1.8f, 1e-4f); }

    // 21:00: the cafe's evening staff behind the counter, the cottage's people home on the couch or in bed.
    step(21.0f);
    int staff = 0, behind = 0, asleep = 0, awake = 0, inBeds = 0, onSeats = 0;
    for (size_t i = 0; i < life.size(); ++i) {
        const khy::LifeResident& r = life.residents()[i];
        if (r.where != khy::LifeResident::Where::Inside) continue;
        if (r.at == cafeAt && r.job == khy::LifeJob::CafeStaff) {
            ++staff;
            behind += spotOf(i) == cafe.post && !town.hidden(i);
        }
        if (r.at == cottageAt) {
            // Early to bed: a bed (both taken: another room); else the couch.
            if (r.plan[r.step].what == khy::LifeActivity::Sleep) {
                ++asleep;
                inBeds += isOneOf(spotOf(i), cottage.beds) && !town.hidden(i);
            } else {
                ++awake;
                onSeats += isOneOf(spotOf(i), cottage.seats) && !town.hidden(i);
            }
        }
    }
    EXPECT_EQ(staff, 2);
    EXPECT_EQ(behind, 2);
    EXPECT_GE(asleep + awake, 1);
    EXPECT_EQ(inBeds, std::min(asleep, 2));
    EXPECT_EQ(onSeats, std::min(awake, 3));
    // Out of the door: the seat is free again for the next one.
    for (size_t i = 0; i < life.size(); ++i)
        if (life.residents()[i].at == cottageAt && life.residents()[i].where == khy::LifeResident::Where::Inside && spotOf(i) >= 0) {
            town.show(i, cottage.node);
            EXPECT_LT(town.walkers()[i].spot, 0);
            break;
        }
    // A save keeps them where they are.
    khy::CrowdTown again;
    again.setMap(t.map);
    again.setSpots(t.spots);
    again.populate(200, { 2, 3 }, 9);
    khy::LifeSim loaded;
    loaded.setPlaces(t.places, t.jobs);
    std::string error;
    ASSERT_TRUE(loaded.load(life.save(), again, &error)) << error;
    int drawnInside = 0;
    for (size_t i = 0; i < loaded.size(); ++i)
        drawnInside += loaded.residents()[i].where == khy::LifeResident::Where::Inside && !again.hidden(i) && again.walkers()[i].spot >= 0;
    EXPECT_GE(drawnInside, 2);
}

TEST(LifeSim, SameSeedSameTown) {
    auto run = [](khy::TaskPool* pool) {
        World w(11, 6.0f);
        w.run(240.0f, pool); // two hours of town time
        return std::make_pair(w.life.stateHash(), w.town.stateHash());
    };
    khy::TaskPool pool(4);
    const auto a = run(nullptr), b = run(&pool);
    EXPECT_EQ(a.first, b.first);
    EXPECT_EQ(a.second, b.second);
    World other(12, 6.0f);
    other.run(240.0f);
    EXPECT_NE(a.first, other.life.stateHash());
}

TEST(LifeSim, SavesAndLoads) {
    World w(5, 7.0f);
    w.run(240.0f);
    const std::string data = w.life.save();
    World fresh(99, 1.0f);
    std::string error;
    ASSERT_TRUE(fresh.life.load(data, fresh.town, &error)) << error;
    EXPECT_EQ(fresh.life.stateHash(), w.life.stateHash());
    EXPECT_EQ(fresh.life.clockText(), w.life.clockText());
    // Whoever is indoors is hidden; whoever is out is drawn.
    for (size_t i = 0; i < fresh.life.size(); ++i)
        EXPECT_EQ(fresh.town.hidden(i), fresh.life.residents()[i].where == khy::LifeResident::Where::Inside) << i;
    // Carries on from there.
    fresh.run(30.0f);
    EXPECT_GT(fresh.life.minutes(), w.life.minutes());
    // Not a save, or a cut one: refused, and nothing changes.
    const uint64_t before = fresh.life.stateHash();
    EXPECT_FALSE(fresh.life.load("hello", fresh.town, &error));
    EXPECT_FALSE(fresh.life.load(data.substr(0, data.size() / 2), fresh.town, &error));
    EXPECT_EQ(fresh.life.stateHash(), before);
}

TEST(LifeSim, JumpsToAnHour) {
    World w(3, 6.0f);
    w.life.jumpTo(11.0f, w.town);
    EXPECT_NEAR(w.life.hour(), 11.0f, 0.01f);
    EXPECT_EQ(w.life.day(), 0);
    w.life.jumpTo(9.0f, w.town); // the next 9 o'clock: tomorrow's
    EXPECT_EQ(w.life.day(), 1);
    int working = 0;
    for (const khy::LifeResident& r : w.life.residents())
        working += r.where == khy::LifeResident::Where::Inside && r.plan[r.step].what == khy::LifeActivity::Work;
    EXPECT_GT(working, 40);
    // Who someone is, in a few lines.
    const std::vector<std::string> card = w.life.describe(0);
    ASSERT_GE(card.size(), 4u);
    EXPECT_NE(card[0].find(w.life.name(0)), std::string::npos);
    EXPECT_FALSE(w.life.planText(0).empty());
}

// Row 31b: everyone has a card (khy/LifeProfile.h) from the live sim: name, age, home, job, what they're doing,
// today's plan, needs and a mood; at night they're asleep and rested, by the evening the early risers are tired.
TEST(LifeSim, EveryoneHasAProfile) {
    World w(9, 3.0f);
    auto check = [&w](const char* when) {
        for (size_t i = 0; i < w.life.size(); ++i) {
            const khy::LifeProfile p = w.life.profile(i);
            EXPECT_TRUE(p.complete()) << when << ": person " << i << " (" << p.name << ")";
            EXPECT_EQ(p.kind, khy::LifeProfile::Kind::Person);
            EXPECT_EQ(p.name, w.life.name(i));
            EXPECT_EQ(p.years, w.life.age(i));
            const khy::LifeResident& r = w.life.residents()[i];
            if (r.job == khy::LifeJob::Retired) {
                EXPECT_GE(p.years, 66) << p.name;
            } else {
                EXPECT_LE(p.years, 65) << p.name;
            }
            EXPECT_GE(p.years, 18);
            EXPECT_EQ(p.schedule.size(), static_cast<size_t>(r.steps));
            const std::vector<std::string> lines = khy::lifeProfileLines(p);
            ASSERT_GE(lines.size(), 7u);
            EXPECT_EQ(lines[0], p.name);
        }
    };
    check("03:00");
    int asleep = 0;
    for (size_t i = 0; i < w.life.size(); ++i) asleep += w.life.profile(i).mood == "asleep";
    EXPECT_GT(asleep, 180) << "at 3 in the morning";
    w.runTo(10.5f);
    check("10:30");
    w.runTo(21.5f);
    check("21:30");
    float rest = 0.0f;
    int awake = 0;
    for (size_t i = 0; i < w.life.size(); ++i) {
        const khy::LifeProfile p = w.life.profile(i);
        if (p.mood == "asleep") continue;
        ++awake;
        rest += p.needs[0].value;
    }
    ASSERT_GT(awake, 0);
    EXPECT_GT(rest / static_cast<float>(awake), 0.5f) << "up since the morning: tired by half past nine";
    // The same person is the same age after a save and load, and past the last resident there is no card.
    const std::string data = w.life.save();
    World fresh(9, 1.0f);
    std::string error;
    ASSERT_TRUE(fresh.life.load(data, fresh.town, &error)) << error;
    for (size_t i = 0; i < w.life.size(); i += 17) EXPECT_EQ(fresh.life.age(i), w.life.age(i));
    EXPECT_TRUE(w.life.profile(w.life.size()).name.empty());
    EXPECT_FALSE(w.life.profile(w.life.size()).complete());
    EXPECT_EQ(w.life.age(w.life.size()), -1);
}

// ---------------------------------------------------------------- the crowd demo's town

namespace {

struct DemoTown {
    khy_crowd::TownLayout layout = khy_crowd::buildTown({});
    khy::CrowdTown town;
    khy::LifeSim life;
    explicit DemoTown(uint32_t people, float hour, float speed) {
        town.setMap(layout.map);
        town.setSpots(layout.spots);
        town.populate(people, { 4, 4, 4 }, 1234);
        khy_crowd::TownLife tl = khy_crowd::makeTownLife(layout, town, 11);
        life.setPlaces(std::move(tl.places), std::move(tl.jobs));
        life.settings().timeScale = speed;
        life.populate(town, 1234, 0, hour);
    }
    void tick(khy::TaskPool* pool) {
        life.step(1.0f / 30.0f, town);
        town.step(1.0f / 30.0f, pool);
    }
};

} // namespace

TEST(LifeSim, TheCrowdDemosTownComesToLife) {
    DemoTown d(3000, 7.0f, 30.0f); // the demo's default speed
    // Every kind of place the demo builds, with its doors on the walkways.
    std::array<int, static_cast<size_t>(khy::LifePlaceKind::Count)> kinds{};
    for (const khy::LifePlace& p : d.life.places()) {
        ++kinds[static_cast<size_t>(p.kind)];
        EXPECT_LT(p.node, d.layout.map.nodes.size());
    }
    for (size_t k = 0; k < kinds.size(); ++k)
        if (static_cast<khy::LifePlaceKind>(k) != khy::LifePlaceKind::Farm) { // the wild edge's (CrowdDemoModule::addEdgeLife)
            EXPECT_GT(kinds[k], 0) << khy::lifePlaceKindName(static_cast<khy::LifePlaceKind>(k));
        }
    int homesRoom = 0;
    for (const khy::LifePlace& p : d.life.places()) homesRoom += p.homes;
    // Households: most of 3000 people live in town (task 156i: the office district between the towers
    // has no flats, 942 households for 1262 with one district).
    EXPECT_GT(homesRoom, 900);
    // Mid-morning the offices are full; after noon the busker and the hot dog vendor are at their posts.
    khy::TaskPool pool(4);
    while (d.life.hour() < 11.0f) d.tick(&pool);
    // (Those not at their desks are on their way to lunch: from the corner towers the plaza is a long walk.)
    int office = 0, working = 0, atOffice = 0, toLunch = 0;
    for (const khy::LifeResident& r : d.life.residents()) {
        if (r.job != khy::LifeJob::OfficeWorker) continue;
        ++office;
        const khy::LifeActivity now = r.plan[r.step].what;
        toLunch += now == khy::LifeActivity::Lunch;
        if (now != khy::LifeActivity::Work) continue;
        ++working;
        atOffice += r.where == khy::LifeResident::Where::Inside && r.at == r.work;
    }
    EXPECT_GT(office, 600);
    EXPECT_EQ(working + toLunch, office);
    EXPECT_GT(atOffice, working * 95 / 100);
    while (d.life.hour() < 13.0f) d.tick(&pool);
    int posts = 0;
    for (const khy::LifeResident& r : d.life.residents()) posts += r.where == khy::LifeResident::Where::AtPost;
    EXPECT_EQ(posts, 2); // the hot dog vendor and the busker
}

// Task 133i: two shop clerks stood inside each other. Through the demo town's day, at the hours its shops
// and cafes are busiest, no two people drawn indoors stand closer than kMinApart (indoors nobody's
// avoidance moves them: their places alone keep them apart, LivingTown.NobodyIndoorsStandsInsideAnother).
TEST(LifeSim, NoTwoPeopleIndoorsOverlap) {
    constexpr float kMinApart = 0.5f;
    DemoTown d(3000, 8.0f, 30.0f);
    khy::TaskPool pool(4);
    int looked = 0;
    for (float hour : { 10.0f, 15.05f, 21.0f }) {
        while (d.life.hour() < hour) d.tick(&pool);
        std::vector<glm::vec3> in;
        for (size_t i = 0; i < d.town.size(); ++i) {
            const khy::CrowdTown::Walker& w = d.town.walkers()[i];
            if (d.town.hidden(i) || w.state != khy::CrowdTown::AtSpot || w.spot < 0) continue;
            if (!d.town.spots()[static_cast<size_t>(w.spot)].inside) continue;
            in.push_back(w.pos);
        }
        std::sort(in.begin(), in.end(), [](const glm::vec3& a, const glm::vec3& b) { return a.x < b.x; });
        int close = 0;
        float closest = 1e9f;
        for (size_t a = 0; a < in.size(); ++a)
            for (size_t b = a + 1; b < in.size() && in[b].x - in[a].x < kMinApart; ++b) {
                const glm::vec3 dd = in[b] - in[a];
                if (std::fabs(dd.y) > 1.0f) continue;
                const float apart = std::sqrt(dd.x * dd.x + dd.z * dd.z);
                closest = std::min(closest, apart);
                close += apart < kMinApart;
            }
        std::printf("[ indoors %05.2f ] %zu people at their places, the closest two %.2f m apart\n", static_cast<double>(hour), in.size(), static_cast<double>(closest));
        EXPECT_EQ(close, 0) << "at " << hour;
        looked += static_cast<int>(in.size());
    }
    EXPECT_GT(looked, 300);
}

// A whole weekday of the demo's town, an hour a row: who is doing what, and
// what the town's tick costs. Run by hand (it takes a while):
//   KHY_LIFE_DAY_CSV=day.csv khy_tests --gtest_also_run_disabled_tests --gtest_filter=*ADayInTheDemoTown*
TEST(LifeSim, DISABLED_ADayInTheDemoTown) {
    DemoTown d(3000, 4.0f, 30.0f);
    khy::TaskPool pool(4);
    const char* path = std::getenv("KHY_LIFE_DAY_CSV");
    std::FILE* f = path ? std::fopen(path, "w") : nullptr;
    if (f) std::fputs("hour,asleep,at_home,at_work,lunch,shopping,out,on_the_way,life_ms,town_ms\n", f);
    double lifeMs = 0.0, townMs = 0.0;
    int ticks = 0, hour = 4;
    while (d.life.minutes() < 28.0 * 60.0) {
        // determinism: ok (measures the tick's cost for the report)
        const auto a = std::chrono::steady_clock::now();
        d.life.step(1.0f / 30.0f, d.town);
        // determinism: ok (measures the tick's cost for the report)
        const auto b = std::chrono::steady_clock::now();
        d.town.step(1.0f / 30.0f, &pool);
        // determinism: ok (measures the tick's cost for the report)
        const auto c = std::chrono::steady_clock::now();
        lifeMs += std::chrono::duration<double, std::milli>(b - a).count();
        townMs += std::chrono::duration<double, std::milli>(c - b).count();
        ++ticks;
        const int now = static_cast<int>(d.life.minutes() / 60.0);
        if (now == hour) continue;
        hour = now;
        const khy::LifeCensus cs = d.life.census();
        auto n = [&](khy::LifeActivity x) { return cs.doing[static_cast<size_t>(x)]; };
        if (f)
            std::fprintf(f, "%d,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f\n", hour % 24, n(khy::LifeActivity::Sleep), n(khy::LifeActivity::AtHome),
                         n(khy::LifeActivity::Work), n(khy::LifeActivity::Lunch), n(khy::LifeActivity::Shopping), n(khy::LifeActivity::Leisure), cs.walking,
                         lifeMs / ticks, townMs / ticks);
        lifeMs = townMs = 0.0;
        ticks = 0;
    }
    if (f) std::fclose(f);
    EXPECT_EQ(d.life.day(), 1);
}
