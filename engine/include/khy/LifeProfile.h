#pragma once

// Who someone is, for a card you open by clicking them (row 31b): a person of
// the living town (khy::LifeSim::profile) or an animal of the wild
// (the crowd demo's Wildlife::profile), read from the live simulation each
// time it is asked for, never stored. People have a name, an age, a home, a
// job, what they are doing now, today's plan and how they are (rest, food,
// company); animals a species, an age, a den, what they are doing, their day,
// their needs (hunger, thirst, tiredness) and their mood. Portraits and
// talking to them come later.

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// One need on a card: 0 fine .. 1 can't wait.
struct LifeNeed {
    std::string name; // "hunger", "rest", "company", "thirst", "tiredness"
    float value = 0.0f;
};

// A card's worth about one person or animal.
struct LifeProfile {
    // A person of the town or an animal of the wild.
    enum class Kind : uint8_t { Person, Animal };
    Kind kind = Kind::Person;
    std::string name;    // "Ana de Vries", "Deer 42"
    std::string species; // an animal's ("Deer"); a person's is "person"
    int years = -1;      // a person's age in years (-1: not in years, see `age`)
    std::string age;     // as the card says it: "34", "young, 40% grown", "grown"
    std::string home;    // where it lives: a flat, a cottage, "out of town", a den, the farm
    std::string job;     // a person's job and shift ("baker at Bakery 2, 06:00-14:00"); empty for an animal
    std::string doing;   // what it is doing now ("working at Bakery 2 until 14:00", "grazing")
    std::vector<std::string> schedule; // today's plan, a line a step ("> 09:00 work: Office 1"), or an animal's day
    std::vector<LifeNeed> needs;       // how it is
    std::string mood;    // "content", "tired", "afraid" ...

    // True when the card has everything it shows: a name, an age, a home, what it is doing, needs and a mood,
    // and for a person a job and a plan (an animal's job is empty).
    [[nodiscard]] bool complete() const;
};

// The card as lines of text, for a panel: name, age, home, job, now, needs, mood, then the plan.
std::vector<std::string> lifeProfileLines(const LifeProfile& p);

} // namespace khy
