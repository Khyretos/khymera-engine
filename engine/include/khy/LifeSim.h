#pragma once

// A living town (docs/LIVING_TOWN.md): everyone in a khy::CrowdTown gets a
// home, most of them a job with a shift, and a plan for each day (sleep, get
// up, go to work, lunch, an errand, the park, home, bed), made from who they
// are (early bird or night owl, how sociable, how much they go out) and the
// day of the week. LifeSim keeps the clock and says where each person goes;
// the town's walkers do the walking. Someone indoors (at home, at work, in a
// shop) is a number here and nothing on screen: the walker is hidden, costs
// nothing and isn't drawn. So the streets fill at the rush hours, empty at
// night, and the plaza fills at lunch, without anyone scripting it.
//
// Pure CPU and deterministic, like CrowdTown (docs/DETERMINISM.md): the same
// seed, places and ticks give the same town, and save() / load() carry it
// over exactly.

#include "khy/LifeProfile.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

class CrowdTown;

// What kind of place it is: a home, a shop, an office, a bus stop and so on.
enum class LifePlaceKind : uint8_t { Home, Shop, Bakery, Cafe, CornerShop, Office, CityHall, Park, Plaza, BusStop, Farm, Count };
// The place kind's name.
const char* lifePlaceKindName(LifePlaceKind kind);

// A resident's job.
enum class LifeJob : uint8_t {
    None,          // at home: between jobs, looking after the house
    Retired,
    ShopAssistant,
    Baker,
    CafeStaff,
    Shopkeeper,    // the corner shop
    OfficeWorker,
    Clerk,         // the city hall
    Vendor,        // the hot dog stand
    Busker,
    Sweeper,       // keeps the streets: walks them all shift
    OutOfTown,     // works somewhere else: off on the bus in the morning
    Farmer,        // out in the farm's fields and paddock (at its post)
    Count
};
// The job's name.
const char* lifeJobName(LifeJob job);

// What a resident is doing: sleeping, at home, at work, at lunch, shopping or at leisure.
enum class LifeActivity : uint8_t { Sleep, AtHome, Work, Lunch, Shopping, Leisure, Count };
// The activity's name.
const char* lifeActivityName(LifeActivity activity);

// Minutes in the town's day.
constexpr int kLifeDay = 24 * 60;
// A day's plan runs from this time (everyone asleep) to the same time the next day.
constexpr int kLifeDayStart = 4 * 60;

// A place in the town: its name, kind, doorway node, and how many homes or jobs.
struct LifePlace {
    std::string name;
    LifePlaceKind kind = LifePlaceKind::Home;
    uint32_t node = 0;      // the walkway node at its door (CrowdWalkMap)
    int homes = 0;          // Home: households that live there
    int opens = 0, closes = kLifeDay; // minutes after midnight (closes past midnight: more than kLifeDay)
    bool outdoor = false;   // a park or plaza: people there stay outside, sit, watch, walk round
    int post = -1;          // a CrowdSpot its worker stands at (the stand, the pitch; inside: behind the counter), -1 none
    std::vector<int> seats; // CrowdSpots people there for lunch or leisure take (tables, benches)
    bool first = false;     // Home: lived in before the rest (a cottage of one household is never left empty)
    // Furnished inside (CrowdSpot::inside spots): the people in it stay in sight, asleep in `beds`,
    // at `seats` (the table, the couch, the cafe's chairs, a shop's aisle) for the rest, and at work
    // at `post` (behind the counter). When those are full, or a place isn't furnished, they're out of sight.
    bool interior = false;
    std::vector<int> beds;
    // True when the place is open at that minute of the day.
    [[nodiscard]] bool openAt(int minute) const;
};

// Jobs a place offers: `count` people working start..end on the days in `days` (bit 0 Monday).
struct LifeJobSlot {
    uint32_t place = 0;
    LifeJob job = LifeJob::None;
    int start = 9 * 60, end = 17 * 60; // minutes after midnight
    uint8_t days = 0x1F;               // Monday to Friday
    int count = 1;
};

// One part of a day's plan, in minutes since the plan's start (kLifeDayStart).
struct LifeStep {
    uint16_t start = 0, end = 0;
    LifeActivity what = LifeActivity::AtHome;
    int32_t place = -1; // -1: out and about (a walk round the town)
};

// One resident: name, home, work place and habits.
struct LifeResident {
    uint16_t first = 0, last = 0; // names (lifeFirstName, lifeLastName)
    int32_t home = -1;            // a Home or, for those who live out of town, a BusStop
    int32_t work = -1;            // the place of the job (-1 none, or the streets)
    LifeJob job = LifeJob::None;
    int shiftStart = 0, shiftEnd = 0; // minutes after midnight
    uint8_t workDays = 0;
    float chronotype = 0.0f; // -1 up with the larks .. 1 a night owl
    float sociable = 0.5f;   // 0..1: lunch out, chats, evenings out
    float outgoing = 0.5f;   // 0..1: errands and walks

    // Today.
    std::array<LifeStep, 12> plan{};
    uint8_t steps = 0;
    uint8_t step = 0;        // the plan step it is doing or on its way to
    int planDay = -1;        // the day the plan was made for
    // Where it is.
    enum class Where : uint8_t { Inside, Walking, Outside, AtPost };
    Where where = Where::Inside;
    int32_t at = -1;         // the place it is in or at (-1 out and about)
    int32_t heading = -1;    // Walking: the place it walks to
    float travelMinutes = 0; // the step's walk, real minutes at walking speed (when the step began)
    float nextWalk = -1.0f;  // the walk to the next step's place, real minutes (-1: not worked out yet)
};

// How the town's day runs: how fast time goes, lunch, errands, and so on.
struct LifeSettings {
    float timeScale = 30.0f;      // town seconds per real second (30: a day in 48 minutes)
    float lunchOut = 0.6f;        // office and hall workers who go out at lunch (times how sociable)
    float errands = 0.5f;         // an errand on the way home (times how outgoing)
    float leisure = 0.55f;        // the park, the plaza or a walk after work
    float eveningOut = 0.3f;      // out again after dinner
    float retiredShare = 0.16f;
    float outOfTownShare = 0.12f; // of those of working age with no job in town
};

// Who is doing what now.
struct LifeCensus {
    std::array<uint32_t, static_cast<size_t>(LifeActivity::Count)> doing{};
    uint32_t inside = 0, walking = 0, outside = 0;
};

// A first name by number.
const char* lifeFirstName(uint16_t i);
// A last name by number.
const char* lifeLastName(uint16_t i);
const char* lifeDayName(int day); // Monday ...

// The town's life: gives each person a home and a job and decides where they are all day.
class LifeSim {
// Gives it the places and the jobs they offer; call before populate.
public:
    // The town's places and the jobs they offer. Call before populate.
    void setPlaces(std::vector<LifePlace> places, std::vector<LifeJobSlot> jobs);
    // The places.
    const std::vector<LifePlace>& places() const { return m_places; }
    // The jobs.
    const std::vector<LifeJobSlot>& jobs() const { return m_jobs; }
    // The settings.
    LifeSettings& settings() { return m_settings; }
    // The settings (read only).
    const LifeSettings& settings() const { return m_settings; }

    // One resident per walker of `town` (populated already): homes, jobs and
    // today's plans, everyone where their plan says at `hour` on day `day`.
    void populate(CrowdTown& town, uint64_t seed, int day = 0, float hour = 7.0f);
    void clear() { m_people.clear(); }                                        // nobody lives here any more
    size_t size() const { return m_people.size(); }                           // how many residents
    const std::vector<LifeResident>& residents() const { return m_people; } // one per town walker, in its order

    // Moves the clock by `dt` real seconds and sends people on: call before each town step.
    void step(float dt, CrowdTown& town);
    // Jumps to the next `hour` (today's if still ahead) and puts everyone where their plan says.
    void jumpTo(float hour, CrowdTown& town);

    double minutes() const { return m_minutes; } // since day 0's midnight
    int day() const { return static_cast<int>(m_minutes / kLifeDay); } // days since day 0 (its weekday is day % 7)
    float hour() const;                          // 0..24
    std::string clockText() const;               // "Tuesday 07:42"

    // Counts what people are doing now.
    LifeCensus census() const;
    // People inside a place now (homes, shops, offices).
    int inside(int place) const;
    std::string name(size_t person) const; // "First Last" ("" past the last resident)
    // A few lines about someone: job, home, work, what they're doing now and why.
    std::vector<std::string> describe(size_t person) const;
    // Their plan for today, a line a step ("07:10-08:30 at home").
    std::vector<std::string> planText(size_t person) const;
    // Their age in years: worked out from the seed and who they are (the retired 66 to 90, the rest 18 to 65),
    // the same after save and load; -1 past the last resident.
    int age(size_t person) const;
    // Their card (khy/LifeProfile.h, row 31b), from the sim as it is now: name, age, home, job, what they're doing,
    // today's plan, and needs worked out from their day so far (rest since they got up, food since their last
    // meal, company since they last were among people, times how sociable they are) and a mood from those.
    // An empty card (no name) past the last resident.
    LifeProfile profile(size_t person) const;

    // Everything that changes, as text (the places and jobs are the caller's
    // and must be the same when loading); load also puts the town's walkers
    // where the people are.
    std::string save() const;
    [[nodiscard]] bool load(const std::string& data, CrowdTown& town, std::string* error = nullptr); // false (and why) for another format
    uint64_t stateHash() const; // a hash of the clock and everyone's plan and place (two runs agree when it matches)

private:
    void assign(uint64_t seed);       // names, nature, homes (households in the flats) and jobs for everyone, from the seed
    void makePlan(size_t i, int day); // person i's plan for `day` (work days, weekend, their nature), the same for the same seed
    int planMinute() const; // minutes since this plan day's start
    int planDay() const;    // the day whose plan is running (it starts at kLifeDayStart)
    void settle(size_t i, CrowdTown& town); // straight to where the plan says now, without walking (start, jump, load)
    void begin(size_t i, CrowdTown& town);  // person i's current plan step starts: off toward its place (picked now if open)
    void arrive(size_t i, CrowdTown& town); // there: in through the door, or to a seat or a stroll outdoors
    // In through place p's door for `what`: to a bed, a seat or the counter when it's furnished, else out of sight.
    bool goIn(size_t i, CrowdTown& town, int p, LifeActivity what, bool hideIfFull = true);
    // A place of that kind open at minute `openAt` (-1: any time): the nearest along the walkways of a few picked
    // at random (-1: none). Moves `rng` on.
    int pick(LifePlaceKind kind, int nearNode, uint64_t& rng, int openAt, CrowdTown& town) const;
    // A plan step's place: as it is, or (-2 - activity) "somewhere for that" picked near nearNode, open at `minute`.
    int resolve(int place, int nearNode, uint64_t& seed, int minute, CrowdTown& town) const;
    float walkMinutes(size_t i, int place, const CrowdTown& town) const; // game minutes for person i to walk there (crossings included)
    int nodeOf(size_t i) const; // where it is now, as a node

    std::vector<LifePlace> m_places;
    std::vector<LifeJobSlot> m_jobs;
    std::vector<LifeResident> m_people;
    std::vector<int> m_inside; // per place
    LifeSettings m_settings;
    double m_minutes = 7.0 * 60.0;
    uint64_t m_seed = 1;
    uint64_t m_ticks = 0; // steps taken (paces the look for a free bed or seat)
};

} // namespace khy
