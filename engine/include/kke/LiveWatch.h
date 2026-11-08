#pragma once
// LiveWatch: the animation players and state machines a game lets tools see
// by name (the editor's Animation and State Machine panels, docs/EDITOR.md).
//
// A game that owns an AnimPlayer or a kke::fsm::StateMachine itself (the
// starter game's PlayerBody does) adds it here so the editor can find it;
// the ones ModelModule and fsm.* make are found without this. Adding costs a
// name and a pointer and changes nothing the game does: the editor only
// reads, unless someone uses its controls. Main thread only. Remove before
// the object goes (watch::Scope does it for you).
#include <cstdint>
#include <string>
#include <vector>

namespace kke {
class AnimPlayer;
namespace fsm {
class StateMachine;
}

namespace watch {

struct Player {
    std::string name;            // what the editor's picker shows ("Player")
    AnimPlayer* player = nullptr;
    uint64_t instance = 0;       // the ModelModule instance it poses (0 = none)
};
struct Machine {
    std::string name;
    fsm::StateMachine* machine = nullptr;
    uint64_t instance = 0;       // a model instance it drives (0 = none)
};

// Adding the same object again renames it.
void add(const std::string& name, AnimPlayer& player, uint64_t instance = 0);
void add(const std::string& name, fsm::StateMachine& machine, uint64_t instance = 0);
void remove(const AnimPlayer& player);
void remove(const fsm::StateMachine& machine);
const std::vector<Player>& players();
const std::vector<Machine>& machines();
// Bumped by every add and remove: a tool holding a pointer it got from the
// lists checks this before using it again.
uint64_t generation();

// Removes what it added when it goes.
class Scope {
public:
    Scope() = default;
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() { clear(); }
    void watch(const std::string& name, AnimPlayer& player, uint64_t instance = 0);
    void watch(const std::string& name, fsm::StateMachine& machine, uint64_t instance = 0);
    void clear();

private:
    std::vector<const AnimPlayer*> m_players;
    std::vector<const fsm::StateMachine*> m_machines;
};

} // namespace watch
} // namespace kke
