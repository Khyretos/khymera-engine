# khy/LifeProfile.h

Who someone is, for a card you open by clicking them (row 31b): a person of the living town (khy::LifeSim::profile) or an animal of the wild (the crowd demo's Wildlife::profile), read from the live simulation each time it is asked for, never stored. People have a name, an age, a home, a job, what they are doing now, today's plan and how they are (rest, food, company); animals a species, an age, a den, what they are doing, their day, their needs (hunger, thirst, tiredness) and their mood. Portraits and talking to them come later.

- `struct LifeNeed`: One need on a card: 0 fine .. 1 can't wait.
- `struct LifeProfile`: A card's worth about one person or animal.
- `enum class Kind : uint8_t`: A person of the town or an animal of the wild.
- `[[nodiscard]] bool complete() const`: True when the card has everything it shows: a name, an age, a home, what it is doing, needs and a mood, and for a person a job and a plan (an animal's job is empty).
- `std::vector<std::string> lifeProfileLines(const LifeProfile& p)`: The card as lines of text, for a panel: name, age, home, job, now, needs, mood, then the plan.
