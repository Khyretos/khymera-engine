#include "khy/LifeSim.h"

#include "khy/BigCrowd.h"
#include "khy/Hash.h"
#include "khy/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace khy {

namespace {

// A few names from everywhere (the town's people come from all over).
constexpr const char* kFirst[] = {
    "Ana",    "Bram",   "Chen",    "Dalia",  "Emre",   "Fatima", "Gijs",   "Hana",   "Ivo",    "Jada",   "Kofi",   "Lucia",
    "Maarten", "Noor",  "Oscar",   "Priya",  "Quinn",  "Rosa",   "Sem",    "Tariq",  "Uma",    "Viktor", "Wen",    "Ximena",
    "Yusuf",  "Zoe",    "Amara",   "Bas",    "Carmen", "Daan",   "Elena",  "Finn",   "Gloria", "Hugo",   "Ines",   "Joris",
    "Kim",    "Lars",   "Mei",     "Nadia",  "Omar",   "Paula",  "Ruben",  "Sara",   "Thijs",  "Valeria", "Willem", "Yara",
    "Aisha",  "Bilal",  "Clara",   "Diego",  "Esther", "Femke",  "Grace",  "Hamza",  "Isa",    "Jesse",  "Lotte",  "Mateo",
    "Nina",   "Pablo",  "Saskia",  "Tomas",
};
constexpr const char* kLast[] = {
    "Okafor",  "de Vries", "Garcia",  "Chen",    "Jansen",  "Haddad",  "Bakker",   "Lopez",   "Visser",  "Nakamura", "Smit",   "Mensah",
    "Mulder",  "Silva",    "de Boer", "Kowalski", "Bos",    "Rossi",   "Vos",      "Ramirez", "Peters",  "Hendriks", "Ali",    "van Dijk",
    "Torres",  "Dekker",   "Novak",   "Kaya",    "Brouwer", "Diaz",    "Meijer",   "Osei",    "Kuipers", "Moreno",   "Yilmaz", "Huisman",
    "Fernandez", "Postma", "Ivanova", "Singh",   "Veenstra", "Castro", "Sanders",  "Park",    "Koster",  "Ortega",   "Jonker", "Nguyen",
    "Prins",   "Reyes",    "Wouters", "Adeyemi", "Hoekstra", "Vargas", "Schouten", "Kim",     "Willems", "Ruiz",     "Boer",   "Morales",
    "Verhoef", "Navarro",  "Blom",    "Mendes",
};
constexpr uint16_t kFirstCount = static_cast<uint16_t>(sizeof(kFirst) / sizeof(kFirst[0]));
constexpr uint16_t kLastCount = static_cast<uint16_t>(sizeof(kLast) / sizeof(kLast[0]));

constexpr const char* kDays[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };

float unit(Rng& r) { return static_cast<float>(r.next() >> 8) * (1.0f / 16777216.0f); }
int roundTo5(float m) { return static_cast<int>(std::lround(m / 5.0f)) * 5; }

std::string hhmm(int minute) {
    minute = ((minute % kLifeDay) + kLifeDay) % kLifeDay;
    char t[8];
    std::snprintf(t, sizeof t, "%02d:%02d", minute / 60, minute % 60);
    return t;
}

bool worksAtPost(LifeJob j) { return j == LifeJob::Vendor || j == LifeJob::Busker || j == LifeJob::Farmer; }
bool hasJobInTown(LifeJob j) { return j != LifeJob::None && j != LifeJob::Retired && j != LifeJob::OutOfTown; }

} // namespace

const char* lifePlaceKindName(LifePlaceKind kind) {
    switch (kind) {
    case LifePlaceKind::Home: return "home";
    case LifePlaceKind::Shop: return "shop";
    case LifePlaceKind::Bakery: return "bakery";
    case LifePlaceKind::Cafe: return "cafe";
    case LifePlaceKind::CornerShop: return "corner shop";
    case LifePlaceKind::Office: return "office";
    case LifePlaceKind::CityHall: return "city hall";
    case LifePlaceKind::Park: return "park";
    case LifePlaceKind::Plaza: return "plaza";
    case LifePlaceKind::BusStop: return "bus stop";
    case LifePlaceKind::Farm: return "farm";
    default: return "?";
    }
}

const char* lifeJobName(LifeJob job) {
    switch (job) {
    case LifeJob::None: return "at home";
    case LifeJob::Retired: return "retired";
    case LifeJob::ShopAssistant: return "shop assistant";
    case LifeJob::Baker: return "baker";
    case LifeJob::CafeStaff: return "cafe staff";
    case LifeJob::Shopkeeper: return "shopkeeper";
    case LifeJob::OfficeWorker: return "office worker";
    case LifeJob::Clerk: return "clerk";
    case LifeJob::Vendor: return "hot dog vendor";
    case LifeJob::Busker: return "busker";
    case LifeJob::Sweeper: return "street sweeper";
    case LifeJob::OutOfTown: return "works out of town";
    case LifeJob::Farmer: return "farmer";
    default: return "?";
    }
}

const char* lifeActivityName(LifeActivity a) {
    switch (a) {
    case LifeActivity::Sleep: return "asleep";
    case LifeActivity::AtHome: return "at home";
    case LifeActivity::Work: return "work";
    case LifeActivity::Lunch: return "lunch";
    case LifeActivity::Shopping: return "shopping";
    case LifeActivity::Leisure: return "out";
    default: return "?";
    }
}

const char* lifeFirstName(uint16_t i) { return kFirst[i % kFirstCount]; }
const char* lifeLastName(uint16_t i) { return kLast[i % kLastCount]; }
const char* lifeDayName(int day) { return kDays[((day % 7) + 7) % 7]; }

bool LifePlace::openAt(int minute) const {
    if (opens <= 0 && closes >= kLifeDay) return true;
    const int m = ((minute % kLifeDay) + kLifeDay) % kLifeDay;
    if (closes <= kLifeDay) return m >= opens && m < closes;
    return m >= opens || m < closes - kLifeDay; // open past midnight
}

// ---------------------------------------------------------------- the clock

float LifeSim::hour() const { return static_cast<float>(std::fmod(m_minutes, static_cast<double>(kLifeDay)) / 60.0); }

std::string LifeSim::clockText() const {
    return std::string(lifeDayName(day())) + " " + hhmm(static_cast<int>(std::floor(m_minutes)));
}

int LifeSim::planDay() const { return static_cast<int>(std::floor((m_minutes - kLifeDayStart) / kLifeDay)); }

int LifeSim::planMinute() const {
    const double m = m_minutes - kLifeDayStart - static_cast<double>(planDay()) * kLifeDay;
    return std::clamp(static_cast<int>(std::floor(m)), 0, kLifeDay - 1);
}

// ---------------------------------------------------------------- who lives and works where

void LifeSim::setPlaces(std::vector<LifePlace> places, std::vector<LifeJobSlot> jobs) {
    m_places = std::move(places);
    m_jobs = std::move(jobs);
    m_inside.assign(m_places.size(), 0);
    m_people.clear();
}

int LifeSim::pick(LifePlaceKind kind, int nearNode, uint64_t& seed, int openAt, CrowdTown& town) const {
    // A few of that kind at random, open then; the nearest of them along the walkways.
    Rng rng(seed);
    seed = rng.next64();
    std::vector<int> all;
    for (size_t p = 0; p < m_places.size(); ++p)
        if (m_places[p].kind == kind && (openAt < 0 || m_places[p].openAt(openAt))) all.push_back(static_cast<int>(p));
    if (all.empty()) return -1;
    int best = -1;
    float bestLen = 1e30f;
    for (int k = 0; k < 4; ++k) {
        const int p = all[rng.below(static_cast<uint32_t>(all.size()))];
        const float len = nearNode < 0 ? 0.0f : town.routeLength(static_cast<uint32_t>(nearNode), m_places[static_cast<size_t>(p)].node);
        if (len < bestLen) {
            bestLen = len;
            best = p;
        }
    }
    return best;
}

void LifeSim::assign(uint64_t seed) {
    Rng rng(deriveSeed(seed, "life.assign"));
    const size_t n = m_people.size();
    for (LifeResident& r : m_people) {
        r.first = static_cast<uint16_t>(rng.below(kFirstCount));
        r.last = static_cast<uint16_t>(rng.below(kLastCount));
        r.chronotype = std::clamp(unit(rng) + unit(rng) - 1.0f, -1.0f, 1.0f);
        r.sociable = unit(rng);
        r.outgoing = unit(rng);
    }
    // Homes: households of one to four in the flats, in a shuffled order; who doesn't fit lives out of town.
    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i) order[i] = i;
    for (size_t i = n; i > 1; --i) std::swap(order[i - 1], order[rng.below(static_cast<uint32_t>(i))]);
    std::vector<int> stops;
    for (size_t p = 0; p < m_places.size(); ++p)
        if (m_places[p].kind == LifePlaceKind::BusStop) stops.push_back(static_cast<int>(p));
    size_t at = 0;
    // The homes marked first (the cottages), then the rest in their order.
    std::vector<size_t> homes;
    for (int pass = 0; pass < 2; ++pass)
        for (size_t p = 0; p < m_places.size(); ++p)
            if (m_places[p].kind == LifePlaceKind::Home && m_places[p].first == (pass == 0)) homes.push_back(p);
    for (size_t p : homes) {
        if (at >= n) break;
        for (int h = 0; h < m_places[p].homes && at < n; ++h) {
            const int size = 1 + static_cast<int>(rng.below(4));
            const uint16_t family = static_cast<uint16_t>(rng.below(kLastCount));
            for (int k = 0; k < size && at < n; ++k) {
                LifeResident& r = m_people[order[at++]];
                r.home = static_cast<int32_t>(p);
                if (k > 0 && rng.below(3) != 0) r.last = family; // most of a household share a name
                if (k == 0) r.last = family;
            }
        }
    }
    for (; at < n; ++at) m_people[order[at]].home = stops.empty() ? -1 : stops[rng.below(static_cast<uint32_t>(stops.size()))];
}

void LifeSim::populate(CrowdTown& town, uint64_t seed, int day, float hour) {
    m_seed = seed;
    m_people.assign(town.size(), LifeResident{});
    m_inside.assign(m_places.size(), 0);
    m_minutes = static_cast<double>(day) * kLifeDay + static_cast<double>(std::clamp(hour, 0.0f, 23.99f)) * 60.0;
    if (m_people.empty()) return;
    assign(seed);

    // Jobs: each opening goes to the nearest-living of a few people still looking.
    Rng rng(deriveSeed(seed, "life.jobs"));
    const size_t n = m_people.size();
    std::vector<size_t> looking;
    for (size_t i = 0; i < n; ++i) {
        if (unit(rng) < m_settings.retiredShare) m_people[i].job = LifeJob::Retired;
        else looking.push_back(i);
    }
    std::vector<size_t> openings; // slot index per opening
    for (size_t s = 0; s < m_jobs.size(); ++s)
        for (int k = 0; k < m_jobs[s].count; ++k) openings.push_back(s);
    for (size_t i = openings.size(); i > 1; --i) std::swap(openings[i - 1], openings[rng.below(static_cast<uint32_t>(i))]);
    for (size_t s : openings) {
        if (looking.empty()) break;
        const LifeJobSlot& slot = m_jobs[s];
        const uint32_t workNode = slot.place < m_places.size() ? m_places[slot.place].node : 0;
        size_t bestK = 0;
        float bestLen = 1e30f;
        for (int t = 0; t < 6; ++t) {
            const size_t k = rng.below(static_cast<uint32_t>(looking.size()));
            const LifeResident& c = m_people[looking[k]];
            const float len = c.home < 0 ? 1e9f : town.routeLength(m_places[static_cast<size_t>(c.home)].node, workNode);
            if (len < bestLen) {
                bestLen = len;
                bestK = k;
            }
        }
        LifeResident& r = m_people[looking[bestK]];
        looking[bestK] = looking.back();
        looking.pop_back();
        r.job = slot.job;
        r.work = slot.job == LifeJob::Sweeper ? -1 : static_cast<int32_t>(slot.place);
        r.shiftStart = slot.start;
        r.shiftEnd = slot.end;
        r.workDays = slot.days;
        // Office hours are flexible: early birds come in early.
        if (slot.job == LifeJob::OfficeWorker) {
            const int shift = roundTo5(r.chronotype * 40.0f);
            r.shiftStart += shift;
            r.shiftEnd += shift;
        }
    }
    // Some of those left work out of town: off to the bus stop in the morning.
    for (size_t k : looking) {
        LifeResident& r = m_people[k];
        if (unit(rng) >= m_settings.outOfTownShare / std::max(0.01f, 1.0f - m_settings.retiredShare) * 2.0f) continue;
        int stop = -1;
        uint64_t s = rng.next64();
        if (r.home >= 0) stop = pick(LifePlaceKind::BusStop, static_cast<int>(m_places[static_cast<size_t>(r.home)].node), s, -1, town);
        if (stop < 0) continue;
        r.job = LifeJob::OutOfTown;
        r.work = stop;
        r.shiftStart = roundTo5(8.0f * 60.0f + r.chronotype * 45.0f);
        r.shiftEnd = r.shiftStart + 9 * 60;
        r.workDays = 0x1F;
    }
    for (size_t i = 0; i < n; ++i) {
        makePlan(i, planDay());
        settle(i, town);
    }
}

// ---------------------------------------------------------------- a day's plan

void LifeSim::makePlan(size_t i, int day) {
    LifeResident& r = m_people[i];
    r.planDay = day;
    r.step = 0;
    r.steps = 0;
    r.nextWalk = -1.0f;
    Rng rng(deriveSeed(m_seed, "life.plan") ^ splitmix64((static_cast<uint64_t>(i) << 20) ^ static_cast<uint64_t>(day + 1000)));
    auto jitter = [&](float a) { return (unit(rng) * 2.0f - 1.0f) * a; };
    const int weekday = ((day % 7) + 7) % 7;
    const bool weekend = weekday >= 5;
    const bool works = hasJobInTown(r.job) || r.job == LifeJob::OutOfTown ? ((r.workDays >> weekday) & 1u) != 0 : false;
    const int home = r.home;

    // Absolute minutes after this day's midnight (past 24:00 for after midnight).
    int wake = roundTo5(6.0f * 60.0f + 45.0f + r.chronotype * 70.0f + jitter(20.0f) + (weekend ? 75.0f : 0.0f));
    int bed = roundTo5(23.0f * 60.0f + r.chronotype * 60.0f + jitter(30.0f) + (weekday == 4 || weekday == 5 ? 50.0f : 0.0f));
    int ws = 0, we = 0;
    if (works) {
        ws = r.shiftStart;
        we = r.shiftEnd > r.shiftStart ? r.shiftEnd : r.shiftEnd + kLifeDay;
        wake = std::min(wake, ws - 35 - static_cast<int>(rng.below(30)));
        bed = std::max(bed, std::min(we + 60, kLifeDay + kLifeDayStart - 60));
    }
    wake = std::max(wake, kLifeDayStart + 30);
    bed = std::clamp(bed, wake + 8 * 60, kLifeDay + kLifeDayStart - 30);

    struct S {
        int at;
        LifeActivity what;
        int place;
    };
    std::vector<S> s;
    s.push_back({ kLifeDayStart, LifeActivity::Sleep, home });
    s.push_back({ wake, LifeActivity::AtHome, home });
    // Places are picked near where the person will be; the town isn't known here, so by kind only
    // (the nearest of a few is chosen when the step begins: see begin()). -2 marks "pick when going".
    auto outing = [&](int at, LifeActivity what, int length) {
        s.push_back({ at, what, -2 - static_cast<int>(what) });
        s.push_back({ at + length, LifeActivity::AtHome, home });
    };
    if (works) {
        // A late shift leaves the morning free.
        if (ws - wake > 180 && unit(rng) < 0.3f + 0.5f * r.outgoing)
            outing(roundTo5(static_cast<float>(wake) + 60.0f + unit(rng) * 60.0f), LifeActivity::Shopping, roundTo5(15.0f + unit(rng) * 25.0f));
        s.push_back({ ws, LifeActivity::Work, r.job == LifeJob::Sweeper ? -1 : r.work });
        if ((r.job == LifeJob::OfficeWorker || r.job == LifeJob::Clerk) && ws < 12 * 60 && we > 14 * 60 &&
            unit(rng) < m_settings.lunchOut * (0.5f + r.sociable)) {
            const int l = roundTo5(12.0f * 60.0f + jitter(35.0f));
            s.push_back({ l, LifeActivity::Lunch, -2 - static_cast<int>(LifeActivity::Lunch) });
            s.push_back({ l + roundTo5(30.0f + unit(rng) * 25.0f), LifeActivity::Work, r.work });
        }
        int t = we;
        if (unit(rng) < m_settings.errands * (0.5f + r.outgoing) && t < 20 * 60) {
            s.push_back({ t, LifeActivity::Shopping, -2 - static_cast<int>(LifeActivity::Shopping) });
            t += roundTo5(15.0f + unit(rng) * 25.0f);
        }
        if (unit(rng) < m_settings.leisure * (0.4f + r.outgoing) && t < 19 * 60 + 30) {
            s.push_back({ t, LifeActivity::Leisure, -2 - static_cast<int>(LifeActivity::Leisure) });
            t += roundTo5(40.0f + unit(rng) * 70.0f);
        }
        s.push_back({ t, LifeActivity::AtHome, home });
    } else {
        // A free day: the bakery or a shop in the morning, out late morning, out again in the afternoon.
        if (unit(rng) < 0.35f + 0.45f * r.outgoing)
            outing(roundTo5(std::max(static_cast<float>(wake) + 30.0f, 8.0f * 60.0f) + unit(rng) * 90.0f), LifeActivity::Shopping,
                   roundTo5(15.0f + unit(rng) * 25.0f));
        if (unit(rng) < m_settings.leisure * (0.5f + r.outgoing))
            outing(roundTo5(10.0f * 60.0f + 30.0f + unit(rng) * 60.0f), LifeActivity::Leisure, roundTo5(45.0f + unit(rng) * 75.0f));
        if (unit(rng) < m_settings.leisure * (0.4f + r.outgoing))
            outing(roundTo5(14.0f * 60.0f + unit(rng) * 120.0f), unit(rng) < 0.4f ? LifeActivity::Shopping : LifeActivity::Leisure,
                   roundTo5(30.0f + unit(rng) * 80.0f));
    }
    // Out again after dinner.
    if (bed > 21 * 60 + 30 && (!works || we < 19 * 60) && unit(rng) < m_settings.eveningOut * (0.5f + r.sociable) * (weekend || weekday == 4 ? 1.6f : 1.0f))
        outing(roundTo5(19.0f * 60.0f + 15.0f + unit(rng) * 75.0f), LifeActivity::Leisure, roundTo5(40.0f + unit(rng) * 60.0f));
    s.push_back({ bed, LifeActivity::Sleep, home });

    // In time order, each after the last, and the same thing twice in a row once.
    std::stable_sort(s.begin(), s.end(), [](const S& a, const S& b) { return a.at < b.at; });
    std::vector<S> clean;
    for (const S& x : s) {
        if (x.at < kLifeDayStart || x.at >= kLifeDayStart + kLifeDay) continue;
        if (!clean.empty() && x.at <= clean.back().at + 4) {
            // Two at once: the later in the list wins (an outing after work replaces "home").
            if (clean.size() > 1) clean.back() = { clean.back().at, x.what, x.place };
            continue;
        }
        if (!clean.empty() && clean.back().what == x.what && clean.back().place == x.place) continue;
        clean.push_back(x);
    }
    // Sleep never gives way: the last step is bed.
    if (clean.back().what != LifeActivity::Sleep && bed < kLifeDayStart + kLifeDay) clean.push_back({ bed, LifeActivity::Sleep, home });
    if (clean.size() > r.plan.size()) {
        clean.erase(clean.begin() + static_cast<std::ptrdiff_t>(r.plan.size() - 1), clean.end() - 1);
    }
    for (size_t k = 0; k < clean.size(); ++k) {
        LifeStep& st = r.plan[k];
        st.start = static_cast<uint16_t>(clean[k].at - kLifeDayStart);
        st.end = static_cast<uint16_t>(k + 1 < clean.size() ? clean[k + 1].at - kLifeDayStart : kLifeDay);
        st.what = clean[k].what;
        st.place = clean[k].place;
    }
    r.steps = static_cast<uint8_t>(clean.size());
}

// ---------------------------------------------------------------- going places

int LifeSim::nodeOf(size_t i) const {
    const LifeResident& r = m_people[i];
    if (r.where != LifeResident::Where::Walking && r.at >= 0) return static_cast<int>(m_places[static_cast<size_t>(r.at)].node);
    if (r.where == LifeResident::Where::Walking && r.heading >= 0) return -1; // worked out from the walker
    return -1;
}

float LifeSim::walkMinutes(size_t i, int place, const CrowdTown& town) const {
    if (place < 0 || static_cast<size_t>(place) >= m_places.size()) return 0.0f;
    const LifeResident& r = m_people[i];
    int from = nodeOf(i);
    if (from < 0 && i < town.size()) from = static_cast<int>(town.walkers()[i].node);
    if (from < 0) return 0.0f;
    int crossings = 0;
    const float len = town.routeLength(static_cast<uint32_t>(from), m_places[static_cast<size_t>(place)].node, &crossings);
    const float speed = i < town.size() ? std::max(0.3f, town.walkers()[i].speed) : 1.0f;
    (void)r;
    // A little slower than flat out (people in the way), and a red light at half the crossings, half of it waited.
    const float wait = static_cast<float>(crossings) * town.settings().lightSeconds * 0.25f;
    return (len / speed * 1.15f + wait) / 60.0f;
}

// Turns "a cafe or the plaza at lunch" into a place, near where the person is.
int LifeSim::resolve(int place, int nearNode, uint64_t& seed, int minute, CrowdTown& town) const {
    if (place > -2) return place;
    const auto what = static_cast<LifeActivity>(-2 - place);
    Rng rng(seed);
    seed = rng.next64();
    const float u = unit(rng);
    LifePlaceKind kind = LifePlaceKind::Park;
    switch (what) {
    case LifeActivity::Lunch: kind = u < 0.4f ? LifePlaceKind::Plaza : u < 0.75f ? LifePlaceKind::Cafe : LifePlaceKind::Bakery; break;
    case LifeActivity::Shopping:
        kind = u < 0.5f ? LifePlaceKind::Shop : u < 0.75f ? LifePlaceKind::Bakery : LifePlaceKind::CornerShop;
        break;
    default:
        if (u < 0.22f) return -1; // a walk round the town
        kind = u < 0.55f ? LifePlaceKind::Park : u < 0.85f ? LifePlaceKind::Plaza : LifePlaceKind::Cafe;
        break;
    }
    int p = pick(kind, nearNode, seed, minute, town);
    if (p < 0 && what == LifeActivity::Shopping) p = pick(LifePlaceKind::CornerShop, nearNode, seed, minute, town);
    if (p < 0 && what != LifeActivity::Shopping) p = pick(LifePlaceKind::Plaza, nearNode, seed, minute, town);
    return p; // -1: nothing open, a walk instead
}

void LifeSim::begin(size_t i, CrowdTown& town) {
    LifeResident& r = m_people[i];
    LifeStep& st = r.plan[r.step];
    r.nextWalk = -1.0f;
    int from = nodeOf(i);
    if (from < 0) from = static_cast<int>(town.walkers()[i].node);
    if (st.place <= -2) {
        uint64_t seed = splitmix64(m_seed ^ (static_cast<uint64_t>(i) << 24) ^ static_cast<uint64_t>(r.planDay * 31 + r.step));
        const int minute = (st.start + kLifeDayStart) % kLifeDay + 10;
        st.place = resolve(st.place, from, seed, minute, town);
    }
    const int p = st.place;
    const bool here = p >= 0 && p == r.at && r.where != LifeResident::Where::Walking;
    if (here) {
        // Still in: from the couch to bed, from the table to the counter.
        if (r.where == LifeResident::Where::Inside && m_places[static_cast<size_t>(p)].interior) goIn(i, town, p, st.what);
        return;
    }
    // Out of where it was.
    if (r.where == LifeResident::Where::Inside && r.at >= 0) {
        --m_inside[static_cast<size_t>(r.at)];
        town.show(i, m_places[static_cast<size_t>(r.at)].node);
    }
    r.at = -1;
    r.heading = p;
    r.travelMinutes = walkMinutes(i, p, town);
    if (p < 0) {
        // Out and about (a walk, the sweeper's round): the town's own wandering.
        town.release(i);
        r.where = LifeResident::Where::Outside;
        return;
    }
    const LifePlace& place = m_places[static_cast<size_t>(p)];
    if (st.what == LifeActivity::Work && worksAtPost(r.job) && place.post >= 0 && town.claimSpot(i, place.post)) {
        r.where = LifeResident::Where::Walking;
        return;
    }
    town.sendTo(i, place.node);
    r.where = LifeResident::Where::Walking;
}

void LifeSim::arrive(size_t i, CrowdTown& town) {
    LifeResident& r = m_people[i];
    const int p = r.heading;
    if (p < 0) return;
    const LifePlace& place = m_places[static_cast<size_t>(p)];
    r.at = p;
    r.nextWalk = -1.0f;
    if (place.outdoor) {
        // A seat at a table or a bench when there's one free; else a walk round.
        r.where = LifeResident::Where::Outside;
        if (!place.seats.empty()) {
            const size_t start = static_cast<size_t>(splitmix64(m_seed ^ i ^ static_cast<uint64_t>(r.planDay)) % place.seats.size());
            for (size_t k = 0; k < place.seats.size(); ++k)
                if (town.claimSpot(i, place.seats[(start + k) % place.seats.size()])) return;
        }
        town.release(i);
        return;
    }
    r.where = LifeResident::Where::Inside;
    ++m_inside[static_cast<size_t>(p)];
    goIn(i, town, p, r.plan[r.step].what);
}

bool LifeSim::goIn(size_t i, CrowdTown& town, int p, LifeActivity what, bool hideIfFull) {
    const LifePlace& place = m_places[static_cast<size_t>(p)];
    if (place.interior) {
        if (what == LifeActivity::Work && place.post >= 0 && town.claimSpot(i, place.post)) return true;
        const std::vector<int>& spots = what == LifeActivity::Sleep && !place.beds.empty() ? place.beds : place.seats;
        if (!spots.empty() && what != LifeActivity::Work) {
            // Each their own bed, chair or corner of the couch, the same one each day.
            const size_t start = static_cast<size_t>(splitmix64(m_seed ^ (static_cast<uint64_t>(i) * 0x9E37u)) % spots.size());
            for (size_t k = 0; k < spots.size(); ++k)
                if (town.claimSpot(i, spots[(start + k) % spots.size()])) return true;
        }
    }
    if (hideIfFull) town.hide(i); // another room, the back of the shop
    return false;
}

void LifeSim::settle(size_t i, CrowdTown& town) {
    // Straight to where the plan says now (the start, a jump, a load): no walking.
    LifeResident& r = m_people[i];
    if (r.where == LifeResident::Where::Inside && r.at >= 0) --m_inside[static_cast<size_t>(r.at)];
    const int pm = planMinute();
    uint8_t k = 0;
    while (k + 1 < r.steps && r.plan[k + 1].start <= pm) ++k;
    r.step = k;
    r.where = LifeResident::Where::Outside;
    r.at = -1;
    LifeStep& st = r.plan[k];
    if (st.place <= -2) {
        uint64_t seed = splitmix64(m_seed ^ (static_cast<uint64_t>(i) << 24) ^ static_cast<uint64_t>(r.planDay * 31 + k));
        const int from = r.home >= 0 ? static_cast<int>(m_places[static_cast<size_t>(r.home)].node) : -1;
        st.place = resolve(st.place, from, seed, (st.start + kLifeDayStart) % kLifeDay + 10, town);
    }
    const int p = st.place;
    r.heading = p;
    r.nextWalk = -1.0f;
    if (p < 0) {
        // Somewhere on the walkways.
        const uint32_t node = static_cast<uint32_t>(splitmix64(m_seed ^ i) % std::max<size_t>(1, town.map().nodes.size()));
        town.show(i, node);
        town.release(i);
        return;
    }
    const LifePlace& place = m_places[static_cast<size_t>(p)];
    town.show(i, place.node);
    if (st.what == LifeActivity::Work && worksAtPost(r.job) && place.post >= 0 && town.claimSpot(i, place.post)) {
        r.where = LifeResident::Where::Walking;
        return;
    }
    r.where = LifeResident::Where::Walking;
    arrive(i, town);
}

void LifeSim::step(float dt, CrowdTown& town) {
    if (m_people.empty() || dt <= 0.0f) return;
    ++m_ticks;
    const float scale = std::max(0.0f, m_settings.timeScale);
    m_minutes += static_cast<double>(dt) * static_cast<double>(scale) / 60.0;
    const int day = planDay();
    const int pm = planMinute();
    const size_t n = std::min(m_people.size(), town.size());
    for (size_t i = 0; i < n; ++i) {
        LifeResident& r = m_people[i];
        if (r.planDay != day) {
            // A new day (everyone's in bed at kLifeDayStart): today's plan, starting asleep where they are.
            const int at = r.at;
            const LifeResident::Where where = r.where;
            makePlan(i, day);
            r.at = at;
            r.where = where;
        }
        // On to the next step when it's time to set off for it (its walk before its start).
        bool changed = false;
        while (r.step + 1 < r.steps) {
            LifeStep& next = r.plan[r.step + 1];
            if (r.nextWalk < 0.0f) {
                if (next.place <= -2) {
                    // "A cafe or the plaza": chosen now, near where they are.
                    uint64_t seed = splitmix64(m_seed ^ (static_cast<uint64_t>(i) << 24) ^ static_cast<uint64_t>(r.planDay * 31 + r.step + 1));
                    int from = nodeOf(i);
                    if (from < 0) from = static_cast<int>(town.walkers()[i].node);
                    next.place = resolve(next.place, from, seed, (next.start + kLifeDayStart) % kLifeDay + 10, town);
                }
                r.nextWalk = walkMinutes(i, next.place, town);
            }
            const float lead = r.nextWalk * scale; // real minutes of walking, as town minutes
            if (static_cast<float>(pm) + lead < static_cast<float>(next.start)) break;
            ++r.step;
            r.nextWalk = -1.0f;
            changed = true;
        }
        if (changed) {
            begin(i, town);
            continue;
        }
        if (r.where == LifeResident::Where::Inside && r.at >= 0 && town.hidden(i) && m_places[static_cast<size_t>(r.at)].interior &&
            ((m_ticks + i) & 15u) == 0) {
            // In another room: out to a bed or seat someone has left (a few times a second, not every tick).
            goIn(i, town, r.at, r.plan[r.step].what, false);
            continue;
        }
        if (r.where == LifeResident::Where::Walking) {
            const CrowdTown::Walker& w = town.walkers()[i];
            if (w.state == CrowdTown::AtSpot && w.directed) {
                r.where = r.plan[r.step].what == LifeActivity::Work ? LifeResident::Where::AtPost : LifeResident::Where::Outside;
                r.at = r.heading;
            } else if (town.arrived(i)) {
                arrive(i, town);
            }
        }
    }
}

void LifeSim::jumpTo(float hour, CrowdTown& town) {
    const double target = static_cast<double>(std::clamp(hour, 0.0f, 23.99f)) * 60.0;
    double base = std::floor(m_minutes / kLifeDay) * kLifeDay;
    if (base + target <= m_minutes) base += kLifeDay;
    m_minutes = base + target;
    const int day = planDay();
    for (size_t i = 0; i < m_people.size() && i < town.size(); ++i) {
        if (m_people[i].planDay != day) makePlan(i, day);
        settle(i, town);
    }
}

// ---------------------------------------------------------------- what's going on

LifeCensus LifeSim::census() const {
    LifeCensus c;
    for (const LifeResident& r : m_people) {
        if (r.steps == 0) continue;
        switch (r.where) {
        case LifeResident::Where::Inside: ++c.inside; break;
        case LifeResident::Where::Walking: ++c.walking; break;
        default: ++c.outside; break;
        }
        if (r.where != LifeResident::Where::Walking) ++c.doing[static_cast<size_t>(r.plan[r.step].what)];
    }
    return c;
}

int LifeSim::inside(int place) const {
    return place >= 0 && static_cast<size_t>(place) < m_inside.size() ? m_inside[static_cast<size_t>(place)] : 0;
}

std::string LifeSim::name(size_t i) const {
    if (i >= m_people.size()) return {};
    return std::string(lifeFirstName(m_people[i].first)) + " " + lifeLastName(m_people[i].last);
}

std::vector<std::string> LifeSim::planText(size_t i) const {
    std::vector<std::string> out;
    if (i >= m_people.size()) return out;
    const LifeResident& r = m_people[i];
    for (uint8_t k = 0; k < r.steps; ++k) {
        const LifeStep& st = r.plan[k];
        std::string where;
        if (st.place >= 0) where = m_places[static_cast<size_t>(st.place)].name;
        else if (st.place == -1) where = st.what == LifeActivity::Work ? "the streets" : "a walk round town";
        else where = "somewhere to pick";
        out.push_back((k == r.step ? "> " : "  ") + hhmm(st.start + kLifeDayStart) + " " + lifeActivityName(st.what) + ": " + where);
    }
    return out;
}

std::vector<std::string> LifeSim::describe(size_t i) const {
    std::vector<std::string> out;
    if (i >= m_people.size()) return out;
    const LifeResident& r = m_people[i];
    std::string job = lifeJobName(r.job);
    if (r.work >= 0 && hasJobInTown(r.job)) job += " at " + m_places[static_cast<size_t>(r.work)].name;
    if (r.job != LifeJob::None && r.job != LifeJob::Retired) job += " (" + hhmm(r.shiftStart) + "-" + hhmm(r.shiftEnd) + ")";
    out.push_back(name(i) + ", " + job);
    std::string home = r.home >= 0 ? m_places[static_cast<size_t>(r.home)].name : "nowhere";
    if (r.home >= 0 && m_places[static_cast<size_t>(r.home)].kind == LifePlaceKind::BusStop) home = "out of town (the bus from " + home + ")";
    out.push_back("Lives: " + home);
    std::string traits = r.chronotype < -0.35f ? "an early bird" : r.chronotype > 0.35f ? "a night owl" : "neither early nor late";
    traits += r.sociable > 0.65f ? ", sociable" : r.sociable < 0.35f ? ", keeps to themselves" : "";
    traits += r.outgoing > 0.65f ? ", always out" : r.outgoing < 0.35f ? ", a homebody" : "";
    out.push_back("Is " + traits);
    if (r.steps > 0) {
        const LifeStep& st = r.plan[r.step];
        const std::string place = st.place >= 0 ? m_places[static_cast<size_t>(st.place)].name : st.what == LifeActivity::Work ? "the streets" : "town";
        std::string now;
        switch (r.where) {
        case LifeResident::Where::Walking:
            now = std::string("walking to ") + place + " for " + lifeActivityName(st.what) + " at " + hhmm(st.start + kLifeDayStart);
            break;
        case LifeResident::Where::Inside: now = std::string(lifeActivityName(st.what)) + " in " + place; break;
        case LifeResident::Where::AtPost: now = "working at " + place; break;
        default: now = std::string(lifeActivityName(st.what)) + (st.place >= 0 ? " at " + place : " round town"); break;
        }
        out.push_back("Now: " + now + " until " + hhmm(st.end + kLifeDayStart));
        if (r.step + 1 < r.steps) {
            const LifeStep& nx = r.plan[r.step + 1];
            out.push_back("Next: " + hhmm(nx.start + kLifeDayStart) + " " + lifeActivityName(nx.what));
        }
    }
    return out;
}

int LifeSim::age(size_t i) const {
    if (i >= m_people.size()) return -1;
    const uint64_t index = i;
    const uint64_t h = hash64(&index, sizeof index, deriveSeed(m_seed, "life.age"));
    const uint32_t u = static_cast<uint32_t>(h >> 32);
    if (m_people[i].job == LifeJob::Retired) return 66 + static_cast<int>(u % 25u);
    return 18 + static_cast<int>(u % 48u);
}

LifeProfile LifeSim::profile(size_t i) const {
    LifeProfile p;
    if (i >= m_people.size()) return p;
    const LifeResident& r = m_people[i];
    p.kind = LifeProfile::Kind::Person;
    p.species = "person";
    p.name = name(i);
    p.years = age(i);
    p.age = std::to_string(p.years);
    p.home = r.home >= 0 ? m_places[static_cast<size_t>(r.home)].name : "nowhere";
    if (r.home >= 0 && m_places[static_cast<size_t>(r.home)].kind == LifePlaceKind::BusStop) p.home = "out of town (the bus from " + p.home + ")";
    p.job = lifeJobName(r.job);
    if (r.work >= 0 && hasJobInTown(r.job)) p.job += " at " + m_places[static_cast<size_t>(r.work)].name;
    if (r.job != LifeJob::None && r.job != LifeJob::Retired) p.job += ", " + hhmm(r.shiftStart) + "-" + hhmm(r.shiftEnd);
    p.doing = "at home";
    for (const std::string& line : describe(i))
        if (line.rfind("Now: ", 0) == 0) p.doing = line.substr(5);
    p.schedule = planText(i);

    // Needs from the day so far, in minutes since the plan's start (04:00, everyone asleep).
    const int now = planMinute();
    const bool planned = r.steps > 0;
    const LifeStep* cur = planned ? &r.plan[std::min<size_t>(r.step, r.steps - 1u)] : nullptr;
    const bool asleep = cur && cur->what == LifeActivity::Sleep && r.where == LifeResident::Where::Inside;
    const int wake = planned && r.plan[0].what == LifeActivity::Sleep ? r.plan[0].end : 7 * 60 - kLifeDayStart;
    int lastMeal = wake + 20, lastCompany = wake;
    for (uint8_t k = 0; k < r.steps; ++k) {
        const LifeStep& st = r.plan[k];
        if (st.start > now) break;
        const int until = std::min<int>(st.end, now);
        if (st.what == LifeActivity::Lunch) lastMeal = std::max(lastMeal, until);
        // Dinner at home: an evening at home (17:00 to 21:00) eats half an hour in.
        if (st.what == LifeActivity::AtHome && st.start >= 13 * 60 && st.start <= 17 * 60 && st.start + 30 <= now) lastMeal = std::max(lastMeal, st.start + 30);
        const bool among = st.what == LifeActivity::Work || st.what == LifeActivity::Lunch || st.what == LifeActivity::Leisure || st.what == LifeActivity::Shopping;
        if (among && !(k == r.step && r.where == LifeResident::Where::Walking)) lastCompany = std::max(lastCompany, until);
    }
    auto clamp01 = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    const float rest = asleep ? 0.1f : clamp01(static_cast<float>(now - wake) / (16.0f * 60.0f));
    const float food = asleep ? 0.2f : clamp01(static_cast<float>(now - lastMeal) / (5.0f * 60.0f));
    const float company = asleep ? 0.0f : clamp01(r.sociable * static_cast<float>(now - lastCompany) / (6.0f * 60.0f));
    p.needs = { { "rest", rest }, { "food", food }, { "company", company } };
    if (asleep) p.mood = "asleep";
    else if (rest > 0.8f) p.mood = "tired";
    else if (food > 0.75f) p.mood = "hungry";
    else if (company > 0.6f) p.mood = "lonely";
    else if (cur && cur->what == LifeActivity::Leisure) p.mood = "relaxed";
    else if (cur && cur->what == LifeActivity::Work) p.mood = "busy";
    else p.mood = "content";
    return p;
}

// ---------------------------------------------------------------- saving

std::string LifeSim::save() const {
    std::ostringstream o;
    char buf[64];
    o << "khy-life 1\n";
    std::snprintf(buf, sizeof buf, "%.17g", m_minutes);
    o << buf << ' ' << m_seed << ' ' << m_people.size() << ' ' << m_places.size() << '\n';
    for (const LifeResident& r : m_people) {
        o << r.first << ' ' << r.last << ' ' << r.home << ' ' << r.work << ' ' << static_cast<int>(r.job) << ' ' << r.shiftStart << ' ' << r.shiftEnd
          << ' ' << static_cast<int>(r.workDays);
        for (float f : { r.chronotype, r.sociable, r.outgoing, r.travelMinutes }) {
            std::snprintf(buf, sizeof buf, " %.9g", static_cast<double>(f));
            o << buf;
        }
        o << ' ' << static_cast<int>(r.step) << ' ' << r.planDay << ' ' << static_cast<int>(r.where) << ' ' << r.at << ' ' << r.heading << ' '
          << static_cast<int>(r.steps);
        for (uint8_t k = 0; k < r.steps; ++k)
            o << ' ' << r.plan[k].start << ' ' << r.plan[k].end << ' ' << static_cast<int>(r.plan[k].what) << ' ' << r.plan[k].place;
        o << '\n';
    }
    return o.str();
}

bool LifeSim::load(const std::string& data, CrowdTown& town, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    std::istringstream in(data);
    std::string magic;
    int version = 0;
    in >> magic >> version;
    if (magic != "khy-life" || version != 1) return fail("not a town save (or a newer one)");
    double minutes = 0.0;
    uint64_t seed = 0;
    size_t people = 0, places = 0;
    in >> minutes >> seed >> people >> places;
    if (!in || !std::isfinite(minutes) || minutes < 0.0) return fail("damaged header");
    if (places != m_places.size()) return fail("saved with other places");
    if (people != town.size()) return fail("saved with another number of people");
    std::vector<LifeResident> loaded(people);
    const int placeCount = static_cast<int>(m_places.size());
    auto placeOk = [&](int p, bool allowPick) { return p >= (allowPick ? -2 - static_cast<int>(LifeActivity::Count) : -1) && p < placeCount; };
    for (LifeResident& r : loaded) {
        int job = 0, days = 0, step = 0, where = 0, steps = 0;
        in >> r.first >> r.last >> r.home >> r.work >> job >> r.shiftStart >> r.shiftEnd >> days >> r.chronotype >> r.sociable >> r.outgoing >>
            r.travelMinutes >> step >> r.planDay >> where >> r.at >> r.heading >> steps;
        if (!in || job < 0 || job >= static_cast<int>(LifeJob::Count) || where < 0 || where > 3 || steps < 0 ||
            steps > static_cast<int>(r.plan.size()) || step < 0 || (steps > 0 && step >= steps) || !placeOk(r.home, false) || !placeOk(r.work, false) ||
            !placeOk(r.at, false) || !placeOk(r.heading, false))
            return fail("damaged person");
        r.job = static_cast<LifeJob>(job);
        r.workDays = static_cast<uint8_t>(days);
        r.step = static_cast<uint8_t>(step);
        r.where = static_cast<LifeResident::Where>(where);
        r.steps = static_cast<uint8_t>(steps);
        for (int k = 0; k < steps; ++k) {
            int what = 0;
            in >> r.plan[static_cast<size_t>(k)].start >> r.plan[static_cast<size_t>(k)].end >> what >> r.plan[static_cast<size_t>(k)].place;
            if (!in || what < 0 || what >= static_cast<int>(LifeActivity::Count) || !placeOk(r.plan[static_cast<size_t>(k)].place, true))
                return fail("damaged plan");
            r.plan[static_cast<size_t>(k)].what = static_cast<LifeActivity>(what);
        }
    }
    m_minutes = minutes;
    m_seed = seed;
    m_people = std::move(loaded);
    // The walkers: indoors hidden at their door; outdoors put back at their place (or, on the way, at where they were going).
    m_inside.assign(m_places.size(), 0);
    for (size_t i = 0; i < m_people.size(); ++i) {
        LifeResident& r = m_people[i];
        r.nextWalk = -1.0f;
        if (r.where == LifeResident::Where::Inside && r.at >= 0) {
            town.show(i, m_places[static_cast<size_t>(r.at)].node);
            ++m_inside[static_cast<size_t>(r.at)];
            goIn(i, town, r.at, r.steps > 0 ? r.plan[r.step].what : LifeActivity::Sleep);
            continue;
        }
        const int p = r.where == LifeResident::Where::Walking ? r.heading : r.at;
        town.show(i, p >= 0 ? m_places[static_cast<size_t>(p)].node : static_cast<uint32_t>(splitmix64(m_seed ^ i) % std::max<size_t>(1, town.map().nodes.size())));
        if (r.where == LifeResident::Where::Walking && p >= 0) {
            const LifePlace& place = m_places[static_cast<size_t>(p)];
            if (!(r.steps > 0 && r.plan[r.step].what == LifeActivity::Work && worksAtPost(r.job) && place.post >= 0 && town.claimSpot(i, place.post)))
                town.sendTo(i, place.node);
        } else if (r.where == LifeResident::Where::AtPost && p >= 0 && m_places[static_cast<size_t>(p)].post >= 0) {
            town.claimSpot(i, m_places[static_cast<size_t>(p)].post);
        } else {
            town.release(i);
        }
    }
    return true;
}

uint64_t LifeSim::stateHash() const {
    uint64_t h = hash64(&m_minutes, sizeof(m_minutes), 0x6c696665ull);
    for (const LifeResident& r : m_people) {
        const int32_t v[10] = { r.home, r.work, static_cast<int32_t>(r.job), r.shiftStart, r.shiftEnd, r.step, r.planDay,
                                static_cast<int32_t>(r.where), r.at, r.heading };
        h = hash64(v, sizeof(v), h);
        for (uint8_t k = 0; k < r.steps; ++k) {
            const int32_t s[4] = { r.plan[k].start, r.plan[k].end, static_cast<int32_t>(r.plan[k].what), r.plan[k].place };
            h = hash64(s, sizeof(s), h);
        }
    }
    return h;
}

} // namespace khy
