#include "kke/LiveWatch.h"

#include "kke/AnimEdits.h"
#include "kke/AnimPlayer.h"
#include "kke/ClothEdits.h"
#include "kke/HairEdits.h"
#include "kke/MotionWarp.h"

#include <algorithm>
#include <type_traits>
#include <utility>

namespace kke::watch {
namespace {

struct Lists {
    std::vector<Player> players;
    std::vector<Machine> machines;
    std::vector<AnimatorEntry> animators;
    std::vector<World> worlds;
    std::vector<AiSource> aiWorlds;
    std::vector<CrowdSource> crowds;
    std::vector<MatcherSource> matchers;
    std::vector<std::pair<const AnimPlayer*, MotionCheck>> checks;
    std::shared_ptr<const ClothEdits> clothEdits;
    std::shared_ptr<const HairEdits> hairEdits;
    std::vector<std::shared_ptr<const WarpTrack>> warps;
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

void add(const std::string& name, const Animator& animator, uint64_t instance) {
    auto& v = lists().animators;
    auto it = std::find_if(v.begin(), v.end(), [&](const AnimatorEntry& e) { return e.animator == &animator; });
    if (it == v.end()) it = v.insert(v.end(), AnimatorEntry{ {}, &animator, 0 });
    it->name = name;
    it->instance = instance;
    ++lists().generation;
}

void remove(const Animator& animator) {
    auto& v = lists().animators;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const AnimatorEntry& e) { return e.animator == &animator; }), v.end());
    ++lists().generation;
}

void remove(const AnimPlayer& player) {
    auto& v = lists().players;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Player& p) { return p.player == &player; }), v.end());
    auto& c = lists().checks;
    c.erase(std::remove_if(c.begin(), c.end(), [&](const auto& e) { return e.first == &player; }), c.end());
    ++lists().generation;
}

void setMotionCheck(const AnimPlayer& player, MotionCheck check) {
    auto& c = lists().checks;
    c.erase(std::remove_if(c.begin(), c.end(), [&](const auto& e) { return e.first == &player; }), c.end());
    if (check.on && check.set && check.report) c.emplace_back(&player, std::move(check));
}

const MotionCheck* motionCheck(const AnimPlayer& player) {
    for (const auto& e : lists().checks)
        if (e.first == &player) return &e.second;
    return nullptr;
}

void remove(const fsm::StateMachine& machine) {
    auto& v = lists().machines;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Machine& m) { return m.machine == &machine; }), v.end());
    ++lists().generation;
}

void add(const std::string& name, RigidWorld& world) {
    for (World& w : lists().worlds)
        if (w.world == &world) {
            w.name = name;
            ++lists().generation;
            return;
        }
    lists().worlds.push_back(World{ name, &world });
    ++lists().generation;
}

void remove(const RigidWorld& world) {
    auto& v = lists().worlds;
    const size_t before = v.size();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const World& w) { return w.world == &world; }), v.end());
    if (v.size() != before) ++lists().generation;
}

const std::vector<World>& worlds() { return lists().worlds; }

void add(const std::string& name, const ai::AiWorld& world) {
    for (AiSource& w : lists().aiWorlds)
        if (w.world == &world) {
            w.name = name;
            ++lists().generation;
            return;
        }
    lists().aiWorlds.push_back(AiSource{ name, &world });
    ++lists().generation;
}

void remove(const ai::AiWorld& world) {
    auto& v = lists().aiWorlds;
    const size_t before = v.size();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const AiSource& w) { return w.world == &world; }), v.end());
    if (v.size() != before) ++lists().generation;
}

const std::vector<AiSource>& aiWorlds() { return lists().aiWorlds; }

void add(const std::string& name, const ai::Crowd& crowd) {
    for (CrowdSource& c : lists().crowds)
        if (c.crowd == &crowd) {
            c.name = name;
            ++lists().generation;
            return;
        }
    lists().crowds.push_back(CrowdSource{ name, &crowd });
    ++lists().generation;
}

void remove(const ai::Crowd& crowd) {
    auto& v = lists().crowds;
    const size_t before = v.size();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const CrowdSource& c) { return c.crowd == &crowd; }), v.end());
    if (v.size() != before) ++lists().generation;
}

const std::vector<CrowdSource>& crowds() { return lists().crowds; }

void add(const std::string& name, const mm::Matcher& matcher, uint64_t instance) {
    for (MatcherSource& m : lists().matchers)
        if (m.matcher == &matcher) {
            m.name = name;
            m.instance = instance;
            ++lists().generation;
            return;
        }
    lists().matchers.push_back(MatcherSource{ name, &matcher, instance });
    ++lists().generation;
}

void remove(const mm::Matcher& matcher) {
    auto& v = lists().matchers;
    const size_t before = v.size();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const MatcherSource& m) { return m.matcher == &matcher; }), v.end());
    if (v.size() != before) ++lists().generation;
}

const std::vector<MatcherSource>& matchers() { return lists().matchers; }

void setClothEdits(std::shared_ptr<const ClothEdits> edits) { lists().clothEdits = std::move(edits); }
const std::shared_ptr<const ClothEdits>& clothEdits() { return lists().clothEdits; }

void setHairEdits(std::shared_ptr<const HairEdits> edits) { lists().hairEdits = std::move(edits); }
const std::shared_ptr<const HairEdits>& hairEdits() { return lists().hairEdits; }

bool loadHairEdits(const std::string& file, std::string* error) {
    auto edits = std::make_shared<HairEdits>();
    if (!edits->load(file, error)) return false;
    setHairEdits(std::move(edits));
    return true;
}

bool loadClothEdits(const std::string& file, std::string* error) {
    auto edits = std::make_shared<ClothEdits>();
    if (!edits->load(file, error)) return false;
    setClothEdits(std::move(edits));
    return true;
}

void addWarp(std::shared_ptr<const WarpTrack> baked) {
    if (!baked) return;
    auto& w = lists().warps;
    std::erase_if(w, [&](const std::shared_ptr<const WarpTrack>& t) { return t->clip == baked->clip; });
    w.push_back(std::move(baked));
}

std::shared_ptr<const WarpTrack> warp(const std::string& clip) {
    for (const auto& t : lists().warps)
        if (t->clip == clip) return t;
    return nullptr;
}

const std::vector<Player>& players() { return lists().players; }
const std::vector<Machine>& machines() { return lists().machines; }
const std::vector<AnimatorEntry>& animators() { return lists().animators; }
uint64_t generation() { return lists().generation; }

void Scope::watch(const std::string& name, AnimPlayer& player, uint64_t instance, AnimationSet* clips, const ModelData* rig) {
    add(name, player, instance, clips, rig);
    if (std::find(m_players.begin(), m_players.end(), &player) == m_players.end()) m_players.push_back(&player);
}

void Scope::watch(const std::string& name, fsm::StateMachine& machine, uint64_t instance) {
    add(name, machine, instance);
    if (std::find(m_machines.begin(), m_machines.end(), &machine) == m_machines.end()) m_machines.push_back(&machine);
}

void Scope::watch(const std::string& name, const Animator& animator, uint64_t instance) {
    add(name, animator, instance);
    if (std::find(m_animators.begin(), m_animators.end(), &animator) == m_animators.end()) m_animators.push_back(&animator);
}

void Scope::watch(const std::string& name, RigidWorld& world) {
    add(name, world);
    if (std::find(m_worlds.begin(), m_worlds.end(), &world) == m_worlds.end()) m_worlds.push_back(&world);
}

void Scope::watch(const std::string& name, const ai::AiWorld& world) {
    add(name, world);
    if (std::find(m_aiWorlds.begin(), m_aiWorlds.end(), &world) == m_aiWorlds.end()) m_aiWorlds.push_back(&world);
}

void Scope::watch(const std::string& name, const ai::Crowd& crowd) {
    add(name, crowd);
    if (std::find(m_crowds.begin(), m_crowds.end(), &crowd) == m_crowds.end()) m_crowds.push_back(&crowd);
}

void Scope::clear() {
    for (const ai::AiWorld* w : m_aiWorlds) remove(*w);
    for (const ai::Crowd* c : m_crowds) remove(*c);
    m_aiWorlds.clear();
    m_crowds.clear();
    for (const AnimPlayer* p : m_players) remove(*p);
    for (const fsm::StateMachine* m : m_machines) remove(*m);
    for (const Animator* a : m_animators) remove(*a);
    m_players.clear();
    m_machines.clear();
    m_animators.clear();
    for (const RigidWorld* w : m_worlds) remove(*w);
    m_worlds.clear();
}

} // namespace kke::watch
