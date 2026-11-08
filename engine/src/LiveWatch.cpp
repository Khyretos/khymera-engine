#include "kke/LiveWatch.h"

#include "kke/AnimEdits.h"
#include "kke/AnimPlayer.h"

#include <algorithm>
#include <type_traits>
#include <utility>

namespace kke::watch {
namespace {

struct Lists {
    std::vector<Player> players;
    std::vector<Machine> machines;
    uint64_t generation = 0;
    std::shared_ptr<const AnimEdits> edits;
    uint64_t editsGeneration = 0;
};

Lists& lists() {
    static Lists l;
    return l;
}

template <class List, class T>
void put(List& list, const std::string& name, T& object, uint64_t instance) {
    for (auto& e : list) {
        if constexpr (std::is_same_v<T, AnimPlayer>) {
            if (e.player == &object) {
                e.name = name;
                e.instance = instance;
                return;
            }
        } else {
            if (e.machine == &object) {
                e.name = name;
                e.instance = instance;
                return;
            }
        }
    }
    typename List::value_type e;
    e.name = name;
    if constexpr (std::is_same_v<T, AnimPlayer>)
        e.player = &object;
    else
        e.machine = &object;
    e.instance = instance;
    list.push_back(std::move(e));
}

void applyEdits(const Player& p) {
    if (!p.player || !p.clips || !p.rig) return;
    static const AnimEdits none;
    applyAnimEdits(*p.clips, *p.rig, lists().edits ? *lists().edits : none);
    p.player->refreshClipLengths();
}

} // namespace

void add(const std::string& name, AnimPlayer& player, uint64_t instance, AnimationSet* clips, const ModelData* rig) {
    put(lists().players, name, player, instance);
    for (Player& p : lists().players)
        if (p.player == &player) {
            p.clips = clips;
            p.rig = rig;
            if (lists().edits) applyEdits(p);
        }
    ++lists().generation;
}

void setAnimEdits(std::shared_ptr<const AnimEdits> edits) {
    lists().edits = std::move(edits);
    ++lists().editsGeneration;
    for (const Player& p : lists().players) applyEdits(p);
}

const std::shared_ptr<const AnimEdits>& animEdits() { return lists().edits; }
uint64_t animEditsGeneration() { return lists().editsGeneration; }

void add(const std::string& name, fsm::StateMachine& machine, uint64_t instance) {
    put(lists().machines, name, machine, instance);
    ++lists().generation;
}

void remove(const AnimPlayer& player) {
    auto& v = lists().players;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Player& p) { return p.player == &player; }), v.end());
    ++lists().generation;
}

void remove(const fsm::StateMachine& machine) {
    auto& v = lists().machines;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Machine& m) { return m.machine == &machine; }), v.end());
    ++lists().generation;
}

const std::vector<Player>& players() { return lists().players; }
const std::vector<Machine>& machines() { return lists().machines; }
uint64_t generation() { return lists().generation; }

void Scope::watch(const std::string& name, AnimPlayer& player, uint64_t instance, AnimationSet* clips, const ModelData* rig) {
    add(name, player, instance, clips, rig);
    if (std::find(m_players.begin(), m_players.end(), &player) == m_players.end()) m_players.push_back(&player);
}

void Scope::watch(const std::string& name, fsm::StateMachine& machine, uint64_t instance) {
    add(name, machine, instance);
    if (std::find(m_machines.begin(), m_machines.end(), &machine) == m_machines.end()) m_machines.push_back(&machine);
}

void Scope::clear() {
    for (const AnimPlayer* p : m_players) remove(*p);
    for (const fsm::StateMachine* m : m_machines) remove(*m);
    m_players.clear();
    m_machines.clear();
}

} // namespace kke::watch
