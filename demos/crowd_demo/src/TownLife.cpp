#include "TownLife.h"

#include "kke/BigCrowd.h"
#include "kke/Random.h"

#include <array>
#include <string>

namespace kke_crowd {

namespace {

constexpr int h(int hour, int minute = 0) { return hour * 60 + minute; }
constexpr uint8_t kWeekdays = 0x1F, kMonToSat = 0x3F, kEveryDay = 0x7F;

// What sells under which name ("Okafor's Bakery", "Cafe Lindqvist").
std::string placeName(kke::LifePlaceKind kind, uint16_t owner, int block, int number) {
    const std::string who = kke::lifeLastName(owner);
    const std::string where = std::to_string(block + 1);
    switch (kind) {
    case kke::LifePlaceKind::Home: return "Flats " + where + static_cast<char>('A' + number % 26);
    case kke::LifePlaceKind::Shop: {
        static constexpr std::array<const char*, 8> trades{ "Books", "Shoes", "Flowers", "Hardware", "Clothes", "Records", "Toys", "Chemist" };
        return who + "'s " + trades[static_cast<size_t>(owner) % trades.size()];
    }
    case kke::LifePlaceKind::Bakery: return who + "'s Bakery";
    case kke::LifePlaceKind::Cafe: return "Cafe " + who;
    case kke::LifePlaceKind::CornerShop: return "Corner Shop " + where + static_cast<char>('A' + number % 26);
    case kke::LifePlaceKind::Office: return "Office Tower " + where;
    case kke::LifePlaceKind::CityHall: return "City Hall";
    case kke::LifePlaceKind::Park: return "Park " + where;
    case kke::LifePlaceKind::Plaza: return number == 0 ? "the hot dog stand" : "the plaza";
    case kke::LifePlaceKind::BusStop: return "Bus stop " + where;
    default: return "?";
    }
}

} // namespace

TownLife makeTownLife(const TownLayout& layout, const kke::CrowdTown& town, uint64_t seed) {
    TownLife out;
    kke::Rng rng(kke::deriveSeed(seed, "crowd.townlife"));
    std::array<int, static_cast<size_t>(kke::LifePlaceKind::Count) * 64> numbers{}; // per kind and block: how many so far
    auto add = [&](kke::LifeJob job, uint32_t place, int start, int end, uint8_t days, int count) {
        kke::LifeJobSlot s;
        s.place = place;
        s.job = job;
        s.start = start;
        s.end = end;
        s.days = days;
        s.count = count;
        out.jobs.push_back(s);
    };
    for (const TownPlace& tp : layout.places) {
        kke::LifePlace p;
        p.kind = tp.kind;
        p.node = town.nearestNode(tp.door);
        p.homes = tp.homes;
        p.post = tp.post;
        p.seats = tp.seats;
        p.interior = tp.interior;
        const size_t key = static_cast<size_t>(tp.kind) * 64 + static_cast<size_t>(tp.block % 64);
        p.name = placeName(tp.kind, static_cast<uint16_t>(rng.below(1024)), tp.block, numbers[key]++);
        const uint32_t at = static_cast<uint32_t>(out.places.size());
        // Opening hours and who works there.
        switch (tp.kind) {
        case kke::LifePlaceKind::Shop:
            p.opens = h(9);
            p.closes = h(18);
            add(kke::LifeJob::ShopAssistant, at, h(8, 45), h(18, 15), kMonToSat, 2);
            break;
        case kke::LifePlaceKind::Bakery:
            p.opens = h(7);
            p.closes = h(15);
            add(kke::LifeJob::Baker, at, h(5), h(13), kMonToSat, 1);
            add(kke::LifeJob::ShopAssistant, at, h(6, 45), h(15, 15), kMonToSat, 1);
            break;
        case kke::LifePlaceKind::Cafe:
            p.opens = h(7);
            p.closes = h(23);
            add(kke::LifeJob::CafeStaff, at, h(6, 30), h(15), kEveryDay, 2);
            add(kke::LifeJob::CafeStaff, at, h(15), h(23, 30), kEveryDay, 2);
            break;
        case kke::LifePlaceKind::CornerShop:
            p.opens = h(7);
            p.closes = h(23);
            add(kke::LifeJob::Shopkeeper, at, h(6, 45), h(15), kEveryDay, 1);
            add(kke::LifeJob::Shopkeeper, at, h(15), h(23, 15), kEveryDay, 1);
            break;
        // Task 156i: an office building of the office district has its own desks (TownPlace::desks); a tower 250.
        case kke::LifePlaceKind::Office: add(kke::LifeJob::OfficeWorker, at, h(9), h(17), kWeekdays, tp.desks > 0 ? tp.desks : 250); break;
        case kke::LifePlaceKind::CityHall: add(kke::LifeJob::Clerk, at, h(8, 30), h(16, 30), kWeekdays, 80); break;
        case kke::LifePlaceKind::Plaza:
            p.outdoor = true;
            if (tp.post >= 0 && numbers[key] == 1) add(kke::LifeJob::Vendor, at, h(11), h(19), kEveryDay, 1); // the hot dog stand
            else if (tp.post >= 0) add(kke::LifeJob::Busker, at, h(12), h(20), kEveryDay, 1);
            break;
        case kke::LifePlaceKind::Park: p.outdoor = true; break;
        default: break;
        }
        out.places.push_back(std::move(p));
    }
    // The streets are swept early, every day.
    add(kke::LifeJob::Sweeper, 0, h(6), h(14), kEveryDay, 8);
    return out;
}

bool townIsDark(const kke::Light& key, bool keyIsMoon) {
    if (keyIsMoon) return true;
    const float sunUp = key.enabled && key.isDirectional ? -key.direction.y : 1.0f;
    return sunUp < 0.17f; // about 10 degrees up and lower
}

namespace {

bool between(float h, float on, float off) { return on <= off ? (h >= on && h < off) : (h >= on || h < off); }

} // namespace

bool placeOpen(const kke::LifePlace& p, float hour) {
    if (p.opens == p.closes) return true;
    return between(hour, static_cast<float>(p.opens) / 60.0f - 0.5f, static_cast<float>(p.closes) / 60.0f + 0.5f);
}

float shopLight(const kke::LifePlace& p, float hour) {
    if (placeOpen(p, hour)) return 1.0f;
    // Closed: the window display from closing time to kShopWindowsOff (a shop that closes after it: none).
    const float closes = static_cast<float>(p.closes) / 60.0f + 0.5f;
    return closes < kShopWindowsOff && between(hour, closes, kShopWindowsOff) ? kShopWindowLight : 0.0f;
}

LampLook lampLook(TownLamp::Kind k, bool fade) {
    switch (k) {
    case TownLamp::Kind::Street:
        if (fade) return { { 1.0f, 0.78f, 0.50f }, 80.0f, 12.0f, true };
        return { { 1.0f, 0.78f, 0.50f }, 4.0f, 9.0f, false };
    case TownLamp::Kind::Shop: return { { 1.0f, 0.93f, 0.82f }, 5.0f, 7.0f };
    default: return { { 1.0f, 0.80f, 0.56f }, 3.0f, 5.5f };
    }
}

} // namespace kke_crowd
