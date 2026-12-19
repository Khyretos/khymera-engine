// Movesets: weapons, combo tables, builds and the combo runner (khy/Moveset.h, task 175).
#include "khy/Moveset.h"
#include "khy/Isolation.h"

#include "khy/DataFile.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

namespace khy {

const char* toString(StrikeKind k) {
    switch (k) {
    case StrikeKind::Edge: return "edge";
    case StrikeKind::Face: return "face";
    case StrikeKind::Point: return "point";
    }
    return "edge";
}

const char* toString(MoveInput in) { return in == MoveInput::Heavy ? "heavy" : "light"; }

// ------------------------------------------------------------ Build

Build Build::light() {
    Build b;
    b.name = "light";
    b.mass = 60.0f;
    b.strength = 0.85f;
    b.agility = 1.1f;
    return b;
}

Build Build::medium() { return Build{}; }

Build Build::heavy() {
    Build b;
    b.name = "heavy";
    b.mass = 95.0f;
    b.strength = 1.2f;
    b.agility = 0.92f;
    return b;
}

float Build::speed() const {
    const float m = std::max(mass, 20.0f);
    return std::clamp(agility * std::pow(75.0f / m, 0.3f), 0.5f, 2.0f);
}

float Build::power() const {
    const float m = std::max(mass, 20.0f);
    return std::clamp(strength * std::pow(m / 75.0f, 0.3f), 0.3f, 3.0f);
}

AttackDesc Build::apply(AttackDesc a) const {
    const float s = speed(), p = power();
    const float before = a.windup + a.active + a.recovery;
    // Anticipation and recovery follow the body's speed; the active part
    // only partly, so a quick fighter's hit still reads as a hit.
    a.windup /= s;
    a.recovery /= s;
    a.active = std::max(1.0f / 60.0f, a.active / std::sqrt(s));
    const float after = a.windup + a.active + a.recovery;
    if (before > 0.0f && after > 0.0f)
        for (AttackWindow& w : a.windows) {
            w.from *= after / before;
            w.to *= after / before;
        }
    a.damage *= p;
    a.poiseDamage *= p;
    a.knockback *= p;
    a.momentum *= p;
    a.guardDamage *= p;
    return a;
}

CombatStats Build::apply(CombatStats st) const {
    const float s = speed();
    st.mass = mass;
    st.maxPoise *= mass / 75.0f;
    st.staminaRegen *= std::clamp(agility, 0.5f, 2.0f);
    st.dodgeTime /= s;
    return st;
}

// ------------------------------------------------------------ Weapon

std::vector<std::string> ComboMove::clipNames() const {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= clip.size()) {
        const size_t bar = clip.find('|', at);
        const std::string one = clip.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        if (!one.empty()) out.push_back(one);
        if (bar == std::string::npos) break;
        at = bar + 1;
    }
    return out;
}

const ComboMove* Weapon::find(const std::string& id) const {
    for (const ComboMove& m : moves)
        if (m.id == id) return &m;
    return nullptr;
}

const ComboMove* Weapon::pick(const ComboMove* current, MoveInput in, SwingFrom dir) const {
    std::vector<const ComboMove*> cands;
    if (current)
        for (const std::string& id : current->next)
            if (const ComboMove* m = find(id); m && m->input == in) cands.push_back(m);
    if (cands.empty())
        for (const ComboMove& m : moves)
            if (m.opener && m.input == in) cands.push_back(&m);
    if (cands.empty()) return nullptr;
    if (dir != SwingFrom::Any)
        for (const ComboMove* m : cands)
            if (std::find(m->from.begin(), m->from.end(), dir) != m->from.end()) return m;
    return cands.front();
}

std::vector<std::string> Weapon::check() const {
    std::vector<std::string> out;
    bool lightOpener = false, heavyOpener = false;
    for (const ComboMove& m : moves) {
        if (m.id.empty()) out.push_back(name + ": a move without an id");
        if (m.opener) (m.input == MoveInput::Light ? lightOpener : heavyOpener) = true;
        for (const std::string& n : m.next)
            if (!find(n)) out.push_back(name + ": " + m.id + " chains into " + n + ", which isn't a move");
        if (!(m.chainFrom >= 0.0f && m.chainFrom <= 1.0f)) out.push_back(name + ": " + m.id + " chainFrom is outside 0..1");
        if (m.from.empty()) out.push_back(name + ": " + m.id + " swings from no side");
        if (!(m.attack.windup >= 0.0f && m.attack.active > 0.0f && m.attack.recovery >= 0.0f))
            out.push_back(name + ": " + m.id + " has a phase that isn't a positive length");
    }
    if (!lightOpener) out.push_back(name + ": no light move opens a combo");
    if (!heavyOpener) out.push_back(name + ": no heavy move opens a combo");
    return out;
}

namespace {

bool parseSide(const std::string& s, SwingFrom& out) {
    if (s == "left") out = SwingFrom::Left;
    else if (s == "right") out = SwingFrom::Right;
    else if (s == "top" || s == "overhead") out = SwingFrom::Top;
    else if (s == "thrust") out = SwingFrom::Thrust;
    else if (s == "any") out = SwingFrom::Any;
    else return false;
    return true;
}

float num(const nlohmann::json& j, const char* key, float fallback) {
    auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<float>() : fallback;
}

bool flag(const nlohmann::json& j, const char* key, bool fallback) {
    auto it = j.find(key);
    return it != j.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

std::string text(const nlohmann::json& j, const char* key, const std::string& fallback) {
    auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
}

// The attack fields a move (or the weapon's defaults) may set.
void readAttack(const nlohmann::json& j, AttackDesc& a) {
    a.windup = num(j, "windup", a.windup);
    a.active = num(j, "active", a.active);
    a.recovery = num(j, "recovery", a.recovery);
    a.damage = num(j, "damage", a.damage);
    a.staminaCost = num(j, "stamina", a.staminaCost);
    a.poiseDamage = num(j, "poise", a.poiseDamage);
    a.reach = num(j, "reach", a.reach);
    a.height = num(j, "height", a.height);
    a.radius = num(j, "radius", a.radius);
    a.knockback = num(j, "knockback", a.knockback);
    a.hitStun = num(j, "hitStun", a.hitStun);
    a.blockStun = num(j, "blockStun", a.blockStun);
    a.chip = num(j, "chip", a.chip);
    a.guardDamage = num(j, "guardDamage", a.guardDamage);
    a.hitStop = num(j, "hitStop", a.hitStop);
    a.feintUntil = num(j, "feintUntil", a.feintUntil);
    a.feintCost = num(j, "feintCost", a.feintCost);
    a.momentum = num(j, "momentum", a.momentum);
    a.bladeMass = num(j, "bladeMass", a.bladeMass);
    a.unblockable = flag(j, "unblockable", a.unblockable);
    a.sweep = flag(j, "sweep", a.sweep);
    a.wallRecoil = flag(j, "wallRecoil", a.wallRecoil);
    // Task 186: "blunt", "edge" or "point" (khy/Wounds.h); anything else keeps what it was.
    if (StrikeCut cut = a.cut; strikeCutNamed(text(j, "cut", ""), cut)) a.cut = cut;
    auto window = [&](const char* key, AttackWindowKind kind) {
        auto it = j.find(key);
        if (it != j.end() && it->is_array() && it->size() == 2 && (*it)[0].is_number() && (*it)[1].is_number())
            a.windows.push_back({ kind, (*it)[0].get<float>(), (*it)[1].get<float>() });
    };
    window("superArmor", AttackWindowKind::SuperArmor);
    window("invulnerable", AttackWindowKind::Invulnerable);
}

} // namespace

bool loadWeapon(const std::string& textIn, Weapon& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    nlohmann::json j;
    std::string perr;
    // JSON (with comments) first; YAML if it isn't JSON.
    if (!datafile::parse(textIn, datafile::Format::Json, j, &perr) && !datafile::parse(textIn, datafile::Format::Yaml, j, nullptr))
        return fail("not JSON or YAML: " + perr);
    if (!j.is_object()) return fail("a weapon file is an object with name and moves");
    Weapon w;
    w.name = text(j, "name", "");
    if (w.name.empty()) return fail("the weapon has no name");
    w.title = text(j, "title", w.name);
    w.grip = text(j, "grip", w.grip);
    w.shield = flag(j, "shield", w.shield);
    w.blunt = flag(j, "blunt", w.blunt);
    w.length = num(j, "length", w.length);
    w.mass = num(j, "mass", w.mass);
    w.radius = num(j, "radius", w.radius);
    w.parryWindow = num(j, "parryWindow", w.parryWindow);
    w.blockAngle = num(j, "blockAngle", w.blockAngle);
    w.guardScale = num(j, "guardScale", w.guardScale);
    w.moveSpeed = num(j, "moveSpeed", w.moveSpeed);
    w.model = text(j, "model", "");
    w.shieldModel = text(j, "shieldModel", "");
    w.form = text(j, "form", "");
    if (w.blunt) w.strike.kind = StrikeKind::Face;
    if (auto st = j.find("strike"); st != j.end()) {
        if (!st->is_object()) return fail(w.name + ": strike is an object {kind = edge|face|point, from, to, sides}");
        const std::string kind = text(*st, "kind", toString(w.strike.kind));
        if (kind == "edge") w.strike.kind = StrikeKind::Edge;
        else if (kind == "face") w.strike.kind = StrikeKind::Face;
        else if (kind == "point") w.strike.kind = StrikeKind::Point;
        else return fail(w.name + ": strike kind must be edge, face or point, not " + kind);
        w.strike.from = std::clamp(num(*st, "from", w.strike.from), 0.0f, 1.0f);
        w.strike.to = std::clamp(num(*st, "to", w.strike.to), w.strike.from, 1.0f);
        w.strike.bothSides = num(*st, "sides", w.strike.bothSides ? 2.0f : 1.0f) >= 2.0f;
        w.strike.flip = flag(*st, "flip", w.strike.flip);
        w.strike.wrongScale = std::clamp(num(*st, "wrongScale", w.strike.wrongScale), 0.0f, 1.0f);
        w.strike.aimDegrees = std::clamp(num(*st, "aimDegrees", w.strike.aimDegrees), 0.0f, 90.0f); // a forearm turns about 90 each way
        w.strike.thrustTilt = std::clamp(num(*st, "thrustTilt", w.strike.thrustTilt), 0.0f, 35.0f);
        w.strike.lead = std::clamp(num(*st, "lead", w.strike.lead), 0.0f, 1.0f);
    }
    AttackDesc defaults;
    if (auto d = j.find("defaults"); d != j.end() && d->is_object()) readAttack(*d, defaults);
    auto moves = j.find("moves");
    if (moves == j.end() || !moves->is_array() || moves->empty()) return fail(w.name + ": no moves");
    for (const nlohmann::json& mj : *moves) {
        if (!mj.is_object()) return fail(w.name + ": a move is an object");
        ComboMove m;
        m.id = text(mj, "id", "");
        m.clip = text(mj, "clip", "");
        const std::string in = text(mj, "input", "light");
        if (in != "light" && in != "heavy") return fail(w.name + ": " + m.id + " input must be light or heavy, not " + in);
        m.input = in == "heavy" ? MoveInput::Heavy : MoveInput::Light;
        if (auto f = mj.find("from"); f != mj.end()) {
            m.from.clear();
            const nlohmann::json list = f->is_array() ? *f : nlohmann::json::array({ *f });
            for (const nlohmann::json& s : list) {
                SwingFrom side = SwingFrom::Any;
                if (!s.is_string() || !parseSide(s.get<std::string>(), side))
                    return fail(w.name + ": " + m.id + " from must be left, right, top, thrust or any");
                m.from.push_back(side);
            }
        }
        m.opener = flag(mj, "opener", false);
        m.chainFrom = num(mj, "chainFrom", m.chainFrom);
        m.rate = num(mj, "rate", m.rate);
        m.shotSpeed = num(mj, "shotSpeed", 0.0f);
        if (auto n = mj.find("next"); n != mj.end() && n->is_array())
            for (const nlohmann::json& id : *n)
                if (id.is_string()) m.next.push_back(id.get<std::string>());
        m.attack = defaults;
        m.attack.windows.clear();
        readAttack(mj, m.attack);
        m.attack.name = m.id;
        m.attack.from = m.from.empty() ? SwingFrom::Any : m.from.front();
        // No momentum given: the weapon's mass times its tip's speed (about
        // a 1.5 rad arc of arm + blade over the active part).
        if (m.attack.momentum <= 0.0f)
            m.attack.momentum = w.mass * 1.5f * (w.length + 0.6f) / std::max(m.attack.active, 0.05f);
        // Task 177: the blade's mass for its cutting energy (only targets with cut resistance read it).
        if (m.attack.bladeMass <= 0.0f) m.attack.bladeMass = w.mass;
        w.moves.push_back(std::move(m));
    }
    const std::vector<std::string> problems = w.check();
    if (!problems.empty()) return fail(problems.front());
    out = std::move(w);
    return true;
}

bool loadWeaponFile(const std::filesystem::path& file, Weapon& out, std::string* error) {
    isolation::ifstream f(file, std::ios::binary);
    if (!f) {
        if (error) *error = "can't read " + file.string();
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string why;
    if (!loadWeapon(ss.str(), out, &why)) {
        if (error) *error = file.filename().string() + ": " + why;
        return false;
    }
    return true;
}

std::vector<Weapon> loadWeapons(const std::filesystem::path& folder, std::vector<std::string>* errors) {
    std::vector<Weapon> out;
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(folder, ec)) {
        const std::string n = e.path().filename().string();
        if (n.ends_with(".combo.json") || n.ends_with(".combo.yml") || n.ends_with(".combo.yaml")) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& p : files) {
        Weapon w;
        std::string why;
        if (loadWeaponFile(p, w, &why)) out.push_back(std::move(w));
        else if (errors) errors->push_back(why);
    }
    return out;
}

// ------------------------------------------------------------ ComboRunner

AttackDesc moveAttack(const ComboMove& m, const Build& build, SwingFrom from) {
    AttackDesc a = m.attack;
    a.name = m.id;
    a.from = from;
    const float total = a.windup + a.active + a.recovery;
    // The chain window: from chainFrom of the move to its end, the next move may start.
    if (m.chainFrom < 1.0f) a.windows.push_back({ AttackWindowKind::Cancel, std::max(m.chainFrom * total, a.windup + a.active), total + 1.0f });
    return build.apply(a);
}

ComboRunner::ComboRunner(const Weapon& weapon, const Build& build, Hand hand) : m_weapon(weapon), m_build(build), m_hand(hand) {}

void ComboRunner::setWeapon(const Weapon& weapon) {
    m_weapon = weapon;
    m_current = nullptr;
    m_step = 0;
    m_bufferLeft = 0.0f;
}

void ComboRunner::press(MoveInput in, SwingFrom dir) {
    m_in = in;
    m_dir = dir;
    m_bufferLeft = buffer;
}

bool ComboRunner::feint(Combatant& c) {
    if (!m_current || !c.feint()) return false;
    // Back to the move before: a feinted L2 can still become H2.
    m_current = m_previous;
    m_step = std::max(0, m_step - 1);
    m_idleFor = 0.0f;
    return true;
}

void ComboRunner::update(Combatant& c, float dt) {
    m_startedNow = false;
    using S = Combatant::State;
    const S st = c.state();
    // A bow's arrow leaves as the draw ends.
    m_shot = (m_current && m_current->shotSpeed > 0.0f && st == S::Active && m_prevState == S::Windup) ? m_current->shotSpeed : 0.0f;
    m_prevState = st;
    if (st == S::Stunned || st == S::Knockdown || st == S::Dead || st == S::Dodging) {
        // Hit, down or rolling: the combo is gone.
        m_current = nullptr;
        m_step = 0;
    } else if (st == S::Idle) {
        m_idleFor += dt;
        if (m_idleFor > grace) {
            m_current = nullptr;
            m_step = 0;
        }
    } else {
        m_idleFor = 0.0f;
    }
    if (m_bufferLeft <= 0.0f) return;
    // Hit stop holds the fight, the press waits with it.
    if (!c.held()) m_bufferLeft -= dt;
    if (!c.canAttack()) return;

    // The table is written for a right-handed fighter: a left-hander's
    // sides are read mirrored, then mirrored back.
    const bool left = m_hand == Hand::Left;
    const SwingFrom asked = left ? mirrored(m_dir) : m_dir;
    const ComboMove* mv = m_weapon.pick(m_current, m_in, asked);
    if (!mv) {
        m_bufferLeft = 0.0f;
        return;
    }
    SwingFrom side = mv->from.empty() ? SwingFrom::Any : mv->from.front();
    // Task 175b (Kees: arms flailing): a one-handed weapon's clip mirrored onto the other side swings
    // the empty hand while the weapon hand does the off hand's part, so it keeps the clip's own side
    // (mirrored only for a left-hander, below). Two hands, dual blades and the bow mirror freely.
    const bool oneHand = m_weapon.grip == "one_hand";
    if (!oneHand && asked != SwingFrom::Any && std::find(mv->from.begin(), mv->from.end(), asked) != mv->from.end()) side = asked;
    const SwingFrom authored = mv->from.empty() ? SwingFrom::Any : mv->from.front();
    bool mirror = side != authored && side == mirrored(authored);
    // A left-hander plays every clip mirrored (the weapon in the left
    // hand), so a clip the table mirrors plays as authored.
    if (left) {
        side = mirrored(side);
        mirror = !mirror;
    }
    const AttackDesc a = moveAttack(*mv, m_build, side);
    if (!c.attack(a)) return; // tired: the press waits out its buffer
    const bool chained = m_current != nullptr;
    m_previous = m_current;
    m_current = mv;
    m_step = chained ? m_step + 1 : 1;
    m_idleFor = 0.0f;
    m_bufferLeft = 0.0f;
    m_last.move = mv;
    m_last.clip = mv->clip;
    m_last.from = side;
    m_last.mirror = mirror;
    m_last.rate = mv->rate * m_build.speed();
    m_last.step = m_step;
    m_last.attack = a;
    m_startedNow = true;
}

} // namespace khy
