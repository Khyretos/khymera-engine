#include "khy/Combat.h"

#include "khy/LimbHits.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace khy {

namespace {

// G1013: where a strike capsule meets a target's skin. The pieces tested are those of the touched hurt box's bone (all
// of them when that bone gave its faces to another). S is the strike's point nearest the box's bone line, C the skin
// point nearest S: the strike reaches the skin when C is within its radius, or when S is already past C toward the
// bone (inside the limb).
struct SkinReach {
    bool hit = false;
    int piece = -1;
    glm::vec3 point{0.0f}, rest{0.0f};
};

SkinReach reachSkin(const Combatant& t, const HurtBox& box, const Capsule& strike) {
    SkinReach out;
    const std::vector<BonePiece>& pieces = *t.skinPieces();
    glm::vec3 s, b;
    closestSegmentPoints(strike.a, strike.b, box.shape.a, box.shape.b, s, b);
    bool any = false;
    for (const BonePiece& p : pieces) any = any || (box.bone >= 0 && p.bone == box.bone);
    float best = 1e30f;
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (any && pieces[i].bone != box.bone) continue;
        const LimbSkinPoint c = nearestOnLimb(pieces[i], t.skinModel(), t.skinMatrices(), s);
        if (!c.found || c.distance >= best) continue;
        best = c.distance;
        const bool inside = glm::dot(s - c.world, b - c.world) > 0.0f;
        out.hit = inside || c.distance <= strike.radius;
        out.piece = static_cast<int>(i);
        out.point = c.world;
        out.rest = c.rest;
    }
    return out;
}

Capsule lerpCapsule(const Capsule& x, const Capsule& y, float w) {
    return { glm::mix(x.a, y.a, w), glm::mix(x.b, y.b, w), x.radius + (y.radius - x.radius) * w };
}

} // namespace

AttackDesc AttackDesc::light() {
    AttackDesc a;
    a.name = "light";
    return a;
}

AttackDesc AttackDesc::heavy() {
    AttackDesc a;
    a.name = "heavy";
    a.windup = 0.55f;
    a.active = 0.16f;
    a.recovery = 0.5f;
    a.damage = 24.0f;
    a.staminaCost = 26.0f;
    a.poiseDamage = 40.0f;
    a.reach = 1.15f;
    a.radius = 0.5f;
    a.knockback = 4.0f;
    a.hitStun = 0.6f;
    a.blockStun = 0.35f;
    a.guardDamage = 30.0f;
    a.sweep = true;
    return a;
}

AttackDesc AttackDesc::kick() {
    AttackDesc a;
    a.name = "kick";
    a.windup = 0.32f;
    a.active = 0.12f;
    a.recovery = 0.4f;
    a.damage = 6.0f;
    a.staminaCost = 14.0f;
    a.poiseDamage = 26.0f;
    a.reach = 1.05f;
    a.height = 0.9f;
    a.knockback = 3.0f;
    a.hitStun = 0.45f;
    a.blockStun = 0.4f;
    a.chip = 0.0f;
    a.guardDamage = 45.0f;
    return a;
}

CombatStats CombatStats::fighter() { return CombatStats{}; }

CombatStats CombatStats::grunt() {
    CombatStats s;
    s.maxHealth = 30.0f;
    s.maxStamina = 60.0f;
    s.maxPoise = 12.0f;
    s.knockdownTime = 1.8f;
    s.radius = 0.3f;
    s.height = 1.3f; // goblins are short
    return s;
}

const char* toString(HitOutcome o) {
    switch (o) {
    case HitOutcome::Hit: return "hit";
    case HitOutcome::Blocked: return "blocked";
    case HitOutcome::GuardBroke: return "guard broken";
    case HitOutcome::Parried: return "parried";
    case HitOutcome::Knockdown: return "knockdown";
    case HitOutcome::Killed: return "killed";
    }
    return "?";
}

const char* toString(SwingFrom s) {
    switch (s) {
    case SwingFrom::Any: return "any";
    case SwingFrom::Left: return "left";
    case SwingFrom::Right: return "right";
    case SwingFrom::Top: return "top";
    case SwingFrom::Thrust: return "thrust";
    }
    return "?";
}

const char* toString(GuardSide s) {
    switch (s) {
    case GuardSide::Left: return "left";
    case GuardSide::Right: return "right";
    case GuardSide::Top: return "top";
    }
    return "?";
}

SwingFrom mirrored(SwingFrom from) {
    if (from == SwingFrom::Left) return SwingFrom::Right;
    if (from == SwingFrom::Right) return SwingFrom::Left;
    return from;
}

// Face to face, the attacker's right is the target's left.
SwingFrom arrivesOn(SwingFrom from) { return mirrored(from); }

AttackDesc timeAttack(AttackDesc a, float activeFrom, float activeTo, float total) {
    if (!(total > 0.0f)) return a;
    const float oldTotal = a.windup + a.active + a.recovery;
    const float from = std::clamp(activeFrom, 0.0f, 1.0f), to = std::clamp(activeTo, from, 1.0f);
    constexpr float kStep = 1.0f / 60.0f;
    a.active = std::min(total, std::max(kStep, (to - from) * total));
    a.windup = std::clamp(from * total, 0.0f, total - a.active);
    a.recovery = std::max(0.0f, total - a.windup - a.active);
    if (oldTotal > 0.0f && std::abs(oldTotal - total) > 1e-6f)
        for (AttackWindow& w : a.windows) {
            w.from *= total / oldTotal;
            w.to *= total / oldTotal;
        }
    return a;
}

float distanceToCapsule(const glm::vec3& p, const glm::vec3& feet, float radius, float height, float* heightFraction) {
    // The capsule's core segment runs from feet + r up to feet + h - r.
    const float lo = feet.y + radius, hi = feet.y + std::max(radius, height - radius);
    const float y = std::clamp(p.y, lo, hi);
    if (heightFraction) *heightFraction = height > 0.0f ? std::clamp((p.y - feet.y) / height, 0.0f, 1.0f) : 0.5f;
    return glm::length(p - glm::vec3(feet.x, y, feet.z)) - radius;
}

// ------------------------------------------------------------ Combatant

Combatant::Combatant(CombatantId id, int team, const CombatStats& stats)
    : m_id(id), m_team(team), m_stats(stats), m_health(stats.maxHealth), m_stamina(stats.maxStamina), m_poise(stats.maxPoise) {}

void Combatant::place(const glm::vec3& feet, const glm::vec3& facing) {
    m_feet = feet;
    glm::vec3 f(facing.x, 0.0f, facing.z);
    if (glm::dot(f, f) > 1e-8f) m_facing = glm::normalize(f);
}

void Combatant::enter(State s) {
    m_state = s;
    m_stateTime = 0.0f;
}

void Combatant::spend(float stamina) {
    m_stamina = std::max(0.0f, m_stamina - stamina);
    m_sinceSpend = 0.0f;
}

float Combatant::stateLength() const {
    switch (m_state) {
    case State::Windup: return m_attack.windup;
    case State::Active: return m_attack.active;
    case State::Recovery: return m_attack.recovery;
    case State::Stunned: return m_stunLength;
    case State::Dodging: return m_stats.dodgeTime;
    case State::Knockdown: return m_stats.knockdownTime;
    default: return 0.0f;
    }
}

bool Combatant::inWindow(AttackWindowKind kind) const {
    if (m_state != State::Windup && m_state != State::Active && m_state != State::Recovery) return false;
    for (const AttackWindow& w : m_attack.windows)
        if (w.kind == kind && m_attackTime >= w.from && m_attackTime < w.to) return true;
    return false;
}

bool Combatant::dodgeChains() const {
    return m_state == State::Dodging && m_stateTime >= m_stats.dodgeTime * std::clamp(m_stats.dodgeChainAt, 0.0f, 1.0f);
}

bool Combatant::attack(const AttackDesc& a) {
    // Idle, or in the current attack's cancel window (a combo goes on).
    // A dodge that is mostly over also goes into a swing (dodge-cancel, task 184).
    if ((m_state != State::Idle && !inWindow(AttackWindowKind::Cancel) && !dodgeChains()) || m_blockHold > 0.0f) return false;
    // A tired fighter can still swing with some stamina left, not with none.
    if (m_stamina <= 0.0f || m_stamina < a.staminaCost * 0.5f) return false;
    // Its weapon arm was cut off (task 186): the weapon is on the floor and it is in no state to fight.
    if (!m_wounds.armed()) return false;
    m_attack = a;
    m_blocking = false;
    m_hitThisSwing.clear();
    m_attackTime = 0.0f;
    spend(a.staminaCost);
    enter(State::Windup);
    return true;
}

void Combatant::setBlocking(bool on) {
    if (on && !m_blocking) m_blockTime = 0.0f;
    m_blocking = on;
}

bool Combatant::canFeint() const {
    return m_state == State::Windup && m_hold <= 0.0f && m_attack.feintUntil > 0.0f && m_stateTime <= m_attack.windup * m_attack.feintUntil &&
           m_stamina >= m_attack.feintCost * 0.5f;
}

bool Combatant::feint() {
    if (!canFeint()) return false;
    spend(m_attack.feintCost);
    m_attackTime = 0.0f;
    enter(State::Idle);
    return true;
}

bool Combatant::dodge() {
    // Idle, or in the recovery of a swing (dodge-cancel, task 184): the dodge takes the rest of it.
    const bool fromRecovery = m_stats.dodgeCancel && m_state == State::Recovery;
    if ((m_state != State::Idle && !fromRecovery) || m_blockHold > 0.0f || m_stamina < m_stats.dodgeCost * 0.5f) return false;
    m_blocking = false;
    spend(m_stats.dodgeCost);
    enter(State::Dodging);
    return true;
}

void Combatant::getUp() {
    if (m_state == State::Knockdown) {
        m_poise = m_stats.maxPoise;
        // Without a leg it does not stand up again: it crawls (task 186).
        enter(m_wounds.crawling() ? State::Crawling : State::Idle);
    }
}

bool Combatant::holdsWound() const {
    if (m_state == State::Dead || m_state == State::Knockdown || m_state == State::Crawling) return false;
    return healthFraction() < m_stats.holdWoundBelow;
}

void Combatant::heal(float amount) {
    if (m_state == State::Dead || !(amount > 0.0f)) return;
    m_health = std::min(m_stats.maxHealth, m_health + amount);
}

void Combatant::reset() {
    m_health = m_stats.maxHealth;
    m_stamina = m_stats.maxStamina;
    m_poise = m_stats.maxPoise;
    m_blocking = false;
    m_blockHold = 0.0f;
    m_sinceSpend = m_sinceHit = 10.0f;
    m_hold = 0.0f;
    m_hitThisSwing.clear();
    m_partHealth = m_partMax; // the horns grow back for the next round
    m_wounds.clear();         // and the limbs
    m_bledOut = false;
    m_lastCutBy = 0;
    enter(State::Idle);
}

void Combatant::setHurtBoxes(const std::vector<HurtBox>& boxes) {
    m_hurt = boxes;
    // A part that was cut off is no longer there to hit (task 186).
    if (m_wounds.limbsOff() > 0) std::erase_if(m_hurt, [&](const HurtBox& h) { return m_wounds.off(h.part); });
    if (m_hurt.empty()) return;
    glm::vec3 lo = m_hurt[0].shape.a, hi = lo;
    for (const HurtBox& h : m_hurt) {
        const glm::vec3 r(h.shape.radius);
        lo = glm::min(lo, glm::min(h.shape.a, h.shape.b) - r);
        hi = glm::max(hi, glm::max(h.shape.a, h.shape.b) + r);
    }
    m_hurtCenter = (lo + hi) * 0.5f;
    m_hurtRadius = glm::length(hi - lo) * 0.5f;
}

void Combatant::setSkin(const std::vector<BonePiece>* pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin) {
    m_skinPieces = pieces && !pieces->empty() ? pieces : nullptr;
    m_skinModel = modelToWorld;
    m_skinMatrices = skin;
}

bool CombatWorld::skinHits() const {
    static const bool kEnv = [] { const char* e = std::getenv("KHY_SKIN_HITS"); return !(e && e[0] == '0'); }();
    return m_skinHits && kEnv;
}

void Combatant::hurtBound(glm::vec3& center, float& radius) const {
    if (!m_hurt.empty()) {
        center = m_hurtCenter;
        radius = m_hurtRadius;
        return;
    }
    center = m_feet + glm::vec3(0.0f, m_stats.height * 0.5f, 0.0f);
    radius = std::max(m_stats.radius, m_stats.height * 0.5f);
}

void Combatant::setParts(const HitboxSet& set) {
    m_partMax.assign(set.capsules.size(), 0.0f);
    for (size_t i = 0; i < set.capsules.size(); ++i) m_partMax[i] = std::max(0.0f, set.capsules[i].breakHealth);
    m_partHealth = m_partMax;
    m_wounds.setParts(set);
}

float Combatant::partHealth(int part) const {
    return part >= 0 && static_cast<size_t>(part) < m_partHealth.size() ? m_partHealth[static_cast<size_t>(part)] : 0.0f;
}

bool Combatant::partBroken(int part) const {
    return part >= 0 && static_cast<size_t>(part) < m_partMax.size() && m_partMax[static_cast<size_t>(part)] > 0.0f &&
           m_partHealth[static_cast<size_t>(part)] <= 0.0f;
}

void Combatant::stun(float seconds) {
    if (m_state == State::Dead || m_state == State::Knockdown || m_state == State::Crawling) return;
    m_stunLength = seconds;
    enter(State::Stunned);
}

bool Combatant::hitThisSwing(CombatantId target) const {
    return std::find(m_hitThisSwing.begin(), m_hitThisSwing.end(), target) != m_hitThisSwing.end();
}

void Combatant::update(float dt) {
    if (m_hold > 0.0f) {
        // Hit stop: the held part of the step doesn't count; the rest does.
        const float held = std::min(m_hold, dt);
        m_hold -= held;
        dt -= held;
        if (dt <= 0.0f) return;
    }
    m_stateTime += dt;
    if (m_state == State::Windup || m_state == State::Active || m_state == State::Recovery) m_attackTime += dt;
    m_sinceSpend += dt;
    m_sinceHit += dt;
    m_blockTime += dt;
    m_blockHold = std::max(0.0f, m_blockHold - dt);
    if (m_state == State::Dead) return;
    // Task 177: a cut-off limb bleeds.
    if (m_stats.bleed > 0.0f && m_wounds.limbsOff() > 0) {
        m_health = std::max(0.0f, m_health - m_stats.bleed * static_cast<float>(m_wounds.limbsOff()) * dt);
        if (m_health <= 0.0f) {
            m_bledOut = true;
            m_blocking = false;
            enter(State::Dead);
            return;
        }
    }
    if (m_sinceSpend >= m_stats.regenDelay && m_state != State::Knockdown) {
        const float rate = m_stats.staminaRegen * (blocking() ? m_stats.blockRegenScale : 1.0f);
        m_stamina = std::min(m_stats.maxStamina, m_stamina + rate * dt);
    }
    if (m_sinceHit >= m_stats.poiseDelay) m_poise = std::min(m_stats.maxPoise, m_poise + m_stats.poiseRegen * dt);

    const float len = stateLength();
    switch (m_state) {
    case State::Windup:
        if (m_stateTime >= len) enter(State::Active);
        break;
    case State::Active:
        if (m_stateTime >= len) enter(State::Recovery);
        break;
    case State::Recovery:
    case State::Stunned:
    case State::Dodging:
        if (m_stateTime >= len) enter(State::Idle);
        break;
    case State::Knockdown:
        if (m_stateTime >= len) getUp();
        break;
    default: break;
    }
}

void Combatant::setStrikeVolumes(const std::vector<Capsule>& now) {
    if (now.size() == m_volumes.size()) m_volumesBefore = m_volumes;
    else m_volumesBefore = now; // a new set: no motion yet
    m_volumes = now;
}

glm::vec3 Combatant::strikeCenter() const {
    if (m_hasStrike) return m_strike;
    return m_feet + m_facing * m_attack.reach + glm::vec3(0.0f, m_attack.height, 0.0f);
}

HitEvent Combatant::receive(const Combatant& attacker, const AttackDesc& a, const glm::vec3& point, const HurtBox* box) {
    HitEvent e;
    e.attacker = attacker.id();
    e.target = m_id;
    e.point = point;
    e.attack = a.name;
    if (box) {
        e.zone = box->zone;
        e.part = box->part;
    }
    distanceToCapsule(point, m_feet, m_stats.radius, m_stats.height, &e.heightFraction);
    glm::vec3 away = m_feet - attacker.feet();
    away.y = 0.0f;
    away = glm::dot(away, away) > 1e-8f ? glm::normalize(away) : -m_facing;

    e.from = a.from;
    // A heavier body is moved less by the same blow.
    const float pushScale = m_stats.mass > 1.0f ? 75.0f / m_stats.mass : 1.0f;
    // Is the hit in front of the block? The attacker is where it comes from.
    const bool facingIt = glm::dot(m_facing, -away) >= std::cos(glm::radians(m_stats.blockAngle));
    // A directional guard holds only the side it is held to (a thrust: any).
    bool sideOk = true;
    if (m_stats.directionalGuard && a.from != SwingFrom::Any && a.from != SwingFrom::Thrust) {
        const SwingFrom on = arrivesOn(a.from);
        const GuardSide need = on == SwingFrom::Left ? GuardSide::Left : (on == SwingFrom::Right ? GuardSide::Right : GuardSide::Top);
        sideOk = m_guard == need;
    }
    if (blocking() && facingIt && !sideOk && !a.unblockable) e.wrongGuard = true;
    if (blocking() && facingIt && sideOk && !a.unblockable) {
        if (m_blockTime <= m_stats.parryWindow) {
            e.outcome = HitOutcome::Parried;
            // The swing's own momentum, parryReturn times, back at the attacker.
            e.returned = -away * (a.momentum * m_stats.parryReturn);
            return e; // the world stuns the attacker
        }
        e.damage = a.damage * a.chip;
        m_health = std::max(0.0f, m_health - e.damage);
        spend(a.guardDamage);
        e.push = away * a.knockback * 0.5f * pushScale;
        if (m_health <= 0.0f) {
            e.outcome = HitOutcome::Killed;
            m_blocking = false;
            enter(State::Dead);
        } else if (m_stamina <= 0.0f) {
            e.outcome = HitOutcome::GuardBroke;
            m_blocking = false;
            stun(m_stats.guardBreakStun);
        } else {
            e.outcome = HitOutcome::Blocked;
            m_blockHold = a.blockStun; // held in the block: still blocking, can't strike back yet
            m_blockTime = m_stats.parryWindow + 1.0f;
        }
        return e;
    }

    // A clean hit: the zone scales it, and a breakable part takes it too.
    // ... and how the weapon met it (task 196: a blade's flat hits softer than its edge).
    e.strikeScale = attacker.strikeScale();
    const float damage = a.damage * (box ? box->damageScale : 1.0f) * e.strikeScale;
    e.damage = damage;
    m_health = std::max(0.0f, m_health - damage);
    m_poise -= a.poiseDamage * (box ? box->poiseScale : 1.0f) * e.strikeScale;
    // Task 186, wounds: a point into a vital part kills, an edge that has cut deep enough takes the part off.
    e.cut = attacker.strikeCut();
    // Task 177: what an edged blade carries into the part (its mass and momentum), when the attack says.
    float energy = -1.0f;
    if (e.cut == StrikeCut::Edge && a.bladeMass > 0.0f && a.momentum > 0.0f) energy = a.momentum * a.momentum / (2.0f * a.bladeMass) * e.strikeScale;
    WoundResult wound;
    if (box) wound = m_wounds.take(box->part, damage, e.cut, m_stats.leftHanded, energy);
    if (energy >= 0.0f) {
        e.energy = energy;
        e.absorbed = wound.absorbed;
        e.cutThrough = wound.through;
        e.stuck = wound.stuck;
        // The momentum it lost (it goes as the square root of the energy), back toward the attacker.
        const float kept = energy > 0.0f ? std::sqrt(std::max(0.0f, wound.energyLeft) / energy) : 1.0f;
        e.bladeBack = -away * (a.momentum * (1.0f - kept));
    }
    if (wound.severed) m_lastCutBy = attacker.id();
    e.vital = wound.vital;
    e.severed = wound.severed;
    e.limb = wound.limb;
    e.dropsWeapon = wound.dropsWeapon;
    e.pain = wound.pain;
    e.crawls = wound.crawls;
    if (wound.kills) m_health = 0.0f;
    if (box && box->part >= 0 && static_cast<size_t>(box->part) < m_partHealth.size()) {
        float& part = m_partHealth[static_cast<size_t>(box->part)];
        if (m_partMax[static_cast<size_t>(box->part)] > 0.0f && part > 0.0f) {
            part = std::max(0.0f, part - damage);
            e.partBroken = part <= 0.0f;
        }
    }
    m_sinceHit = 0.0f;
    e.push = (away * a.knockback + glm::vec3(0.0f, a.knockback * 0.25f, 0.0f)) * pushScale;
    m_blocking = false;
    if (m_health <= 0.0f) {
        e.outcome = HitOutcome::Killed;
        enter(State::Dead);
    } else if (m_state == State::Crawling) {
        // Already crawling: hurt, nothing more (it can't fall further).
        e.outcome = HitOutcome::Hit;
        m_poise = std::max(m_poise, 0.0f);
    } else if (wound.crawls) {
        // A leg off: down, and it stays down (getUp() then crawls).
        e.outcome = HitOutcome::Knockdown;
        m_poise = 0.0f;
        enter(State::Knockdown);
    } else if (wound.pain) {
        // An arm off: held in pain (it screams, holds the stump), through super armour too.
        e.outcome = HitOutcome::Hit;
        m_blockHold = 0.0f;
        m_stunLength = std::max(m_stats.painTime, a.hitStun);
        enter(State::Stunned);
    } else if (superArmor()) {
        // Takes it without flinching: the move goes on, nothing pushes it.
        e.outcome = HitOutcome::Hit;
        e.armored = true;
        e.push = glm::vec3(0.0f);
        m_poise = std::max(m_poise, 0.0f);
    } else if (m_poise <= 0.0f) {
        e.outcome = HitOutcome::Knockdown;
        m_poise = 0.0f;
        enter(State::Knockdown);
    } else {
        e.outcome = HitOutcome::Hit;
        stun(a.hitStun * (box ? box->stunScale : 1.0f));
    }
    return e;
}

// ------------------------------------------------------------ CombatWorld

CombatantId CombatWorld::add(int team, const CombatStats& stats) {
    const CombatantId id = static_cast<CombatantId>(m_all.size() + 1);
    m_all.push_back(std::make_unique<Combatant>(id, team, stats));
    return id;
}

void CombatWorld::remove(CombatantId id) {
    if (id >= 1 && id <= m_all.size()) m_all[id - 1].reset();
}

Combatant* CombatWorld::find(CombatantId id) {
    return id >= 1 && id <= m_all.size() ? m_all[id - 1].get() : nullptr;
}

const Combatant* CombatWorld::find(CombatantId id) const {
    return id >= 1 && id <= m_all.size() ? m_all[id - 1].get() : nullptr;
}

Combatant& CombatWorld::get(CombatantId id) {
    Combatant* c = find(id);
    if (!c) throw std::out_of_range("CombatWorld: no combatant " + std::to_string(id));
    return *c;
}

const Combatant& CombatWorld::get(CombatantId id) const { return const_cast<CombatWorld*>(this)->get(id); }

size_t CombatWorld::size() const {
    return static_cast<size_t>(std::count_if(m_all.begin(), m_all.end(), [](const auto& c) { return c != nullptr; }));
}

void CombatWorld::rebuildGrid() {
    m_grid.clear();
    for (const auto& c : m_all) {
        if (!c || !c->alive()) continue;
        const glm::vec3 f = c->feet();
        m_grid.push_back({ cellKey(static_cast<int>(std::floor(f.x / m_cell)), static_cast<int>(std::floor(f.z / m_cell))), c->id() });
    }
    std::sort(m_grid.begin(), m_grid.end(), [](const Cell& a, const Cell& b) { return a.key < b.key; });
}

void CombatWorld::query(const glm::vec3& p, float radius, std::vector<CombatantId>& out) const {
    out.clear();
    const int x0 = static_cast<int>(std::floor((p.x - radius) / m_cell)), x1 = static_cast<int>(std::floor((p.x + radius) / m_cell));
    const int z0 = static_cast<int>(std::floor((p.z - radius) / m_cell)), z1 = static_cast<int>(std::floor((p.z + radius) / m_cell));
    for (int x = x0; x <= x1; ++x)
        for (int z = z0; z <= z1; ++z) {
            const long long key = cellKey(x, z);
            auto it = std::lower_bound(m_grid.begin(), m_grid.end(), key, [](const Cell& c, long long k) { return c.key < k; });
            for (; it != m_grid.end() && it->key == key; ++it) {
                const Combatant& c = *m_all[it->id - 1];
                glm::vec3 d = c.feet() - p;
                d.y = 0.0f;
                if (glm::length(d) <= radius) out.push_back(it->id);
            }
        }
}

const std::vector<HitEvent>& CombatWorld::step(float dt) {
    m_events.clear();
    m_sweeps.clear();
    m_recoils.clear();
    m_tests = 0;
    m_capsuleTests = 0;
    m_fightersCulled = m_boxesCulled = 0;
    m_skinLanded = m_skinMissed = 0;
    const bool skins = skinHits();
    for (auto& c : m_all)
        if (c) c->update(dt);
    // Task 177: who bled to death this step, as a Killed event of its own.
    for (auto& c : m_all) {
        if (!c || !c->takeBledOut()) continue;
        HitEvent e;
        e.attacker = c->lastCutBy();
        e.target = c->id();
        e.outcome = HitOutcome::Killed;
        e.attack = "bleeding";
        e.bled = true;
        e.point = c->feet();
        m_events.push_back(std::move(e));
    }
    rebuildGrid();
    // How far any body reaches out from its feet (arms out, a long tail),
    // so the grid search below can't miss one.
    float bodyReach = 0.0f;
    for (auto& c : m_all) {
        if (!c) continue;
        glm::vec3 hc;
        float hr;
        c->hurtBound(hc, hr);
        const glm::vec2 off(hc.x - c->feet().x, hc.z - c->feet().z);
        bodyReach = std::max(bodyReach, glm::length(off) + hr);
    }

    std::vector<CombatantId> near;
    std::vector<HurtBox> upright(1);
    for (auto& ap : m_all) {
        if (!ap || ap->state() != Combatant::State::Active) continue;
        Combatant& a = *ap;
        const AttackDesc& atk = a.currentAttack();
        if (!atk.sweep && a.hitThisSwing(0)) continue; // single-target swing already landed
        const bool swept = a.hasStrikeVolumes();
        const std::vector<Capsule>& now = a.strikeVolumes();
        const std::vector<Capsule>& before = a.strikeVolumesBefore();
        // What can reach: the strike sphere, or every volume's place before and now.
        glm::vec3 reachCenter = a.strikeCenter();
        float reach = atk.radius;
        if (swept) {
            std::vector<Capsule> all(before);
            all.insert(all.end(), now.begin(), now.end());
            boundCapsules(all.data(), all.size(), reachCenter, reach);
            for (size_t v = 0; v < now.size(); ++v) m_sweeps.push_back({ a.id(), v < before.size() ? before[v] : now[v], now[v], 1 });
        }
        // A blade that can bounce: where it first meets the level this step.
        WallTouch wall;
        wall.when = 2.0f;
        if (swept && atk.wallRecoil && m_worldCheck)
            for (size_t v = 0; v < now.size(); ++v) {
                const WallTouch w = m_worldCheck(v < before.size() ? before[v] : now[v], now[v]);
                if (w.hit && w.when < wall.when) wall = w;
            }
        // Fighters whose body could touch it (+ the widest body: arms out, a tail).
        query(reachCenter, reach + bodyReach, near);
        // Each volume's sweep as a sphere, for turning away single boxes.
        m_volumeBounds.clear();
        for (size_t v = 0; v < now.size(); ++v) {
            const Capsule pair[2] = { v < before.size() ? before[v] : now[v], now[v] };
            glm::vec3 c;
            float r;
            boundCapsules(pair, 2, c, r);
            m_volumeBounds.push_back({ c, c, r });
        }
        m_candidates.clear();
        for (CombatantId tid : near) {
            if (tid == a.id() || a.hitThisSwing(tid)) continue;
            Combatant& t = get(tid);
            if (!t.alive() || t.state() == Combatant::State::Knockdown || t.state() == Combatant::State::Dodging || t.invulnerable()) continue;
            if (t.team() == a.team() && !m_friendlyFire) continue;
            // Layer 1: the whole body's bound against the whole swing's.
            glm::vec3 hc;
            float hr;
            t.hurtBound(hc, hr);
            if (glm::length(hc - reachCenter) > hr + reach) {
                ++m_fightersCulled;
                continue;
            }
            ++m_tests;
            const std::vector<HurtBox>* boxes = &t.hurtBoxes();
            if (boxes->empty()) {
                // The upright capsule, feet + r to feet + h - r.
                const CombatStats& st = t.stats();
                upright[0].shape = { t.feet() + glm::vec3(0.0f, st.radius, 0.0f), t.feet() + glm::vec3(0.0f, std::max(st.radius, st.height - st.radius), 0.0f),
                                     st.radius };
                boxes = &upright;
            }
            Candidate best;
            best.when = 2.0f;
            const bool onSkin = skins && t.hasSkin() && boxes != &upright;
            for (const HurtBox& h : *boxes) {
                if (!(atk.zones & zoneBit(h.zone))) continue; // a low sweep passes over the head
                if (swept) {
                    for (size_t v = 0; v < now.size(); ++v) {
                        // Layer 2: this box against this volume's sweep bound.
                        if (capsuleGap(m_volumeBounds[v], h.shape) > 0.0f) {
                            ++m_boxesCulled;
                            continue;
                        }
                        const Capsule& from = v < before.size() ? before[v] : now[v];
                        const SweepHit hit = sweepCapsule(from, now[v], h.shape);
                        const int steps = sweepSteps(from, now[v], h.shape.radius);
                        m_capsuleTests += static_cast<size_t>(steps);
                        if (!hit.hit || hit.when >= best.when) continue;
                        if (!onSkin) {
                            best = { tid, hit.when, 0.0f, hit.point, h };
                            continue;
                        }
                        // G1013: on through the rest of the sweep until the strike reaches the skin inside the box
                        const int samples = std::max(2, 2 * steps);
                        bool landed = false;
                        for (int k = 0; k <= samples && !landed; ++k) {
                            const float w = hit.when + (1.0f - hit.when) * static_cast<float>(k) / static_cast<float>(samples);
                            if (w >= best.when) break;
                            const SkinReach r = reachSkin(t, h, lerpCapsule(from, now[v], w));
                            if (!r.hit) continue;
                            landed = true;
                            best = { tid, w, 0.0f, r.point, h, r.piece, r.rest };
                        }
                        ++(landed ? m_skinLanded : m_skinMissed);
                    }
                } else {
                    ++m_capsuleTests;
                    glm::vec3 p;
                    if (capsuleGap({ reachCenter, reachCenter, atk.radius }, h.shape, &p) <= 0.0f && best.when > 1.0f) {
                        if (!onSkin) {
                            best = { tid, 1.0f, 0.0f, reachCenter, h };
                            continue;
                        }
                        const SkinReach r = reachSkin(t, h, { reachCenter, reachCenter, atk.radius });
                        ++(r.hit ? m_skinLanded : m_skinMissed);
                        if (r.hit) best = { tid, 1.0f, 0.0f, r.point, h, r.piece, r.rest };
                    }
                }
            }
            if (best.when > 1.0f || best.when > wall.when) continue; // behind the wall: the blade stops first
            best.distance = glm::length(t.feet() - a.feet());
            m_candidates.push_back(best);
        }
        // First touched first; at the same moment the nearest, so a single-target swing hits whoever is in front.
        std::sort(m_candidates.begin(), m_candidates.end(), [](const Candidate& x, const Candidate& y) {
            return x.when != y.when ? x.when < y.when : x.distance < y.distance;
        });
        for (const Candidate& c : m_candidates) {
            Combatant& t = get(c.target);
            a.markHit(c.target);
            // The upright fallback has no part and no zone scale.
            HitEvent e = t.receive(a, atk, c.point, c.box.part >= 0 ? &c.box : nullptr);
            e.onSkin = c.piece >= 0;
            e.piece = c.piece;
            e.rest = c.rest;
            if (e.outcome == HitOutcome::Parried) a.stun(t.stats().parryStun);
            const bool blocked = e.outcome == HitOutcome::Blocked || e.outcome == HitOutcome::GuardBroke;
            e.hitStop = atk.hitStop * (blocked ? 0.5f : 1.0f);
            if (e.hitStop > 0.0f) {
                a.hold(e.hitStop);
                t.hold(e.hitStop);
            }
            const bool stuck = e.stuck;
            m_events.push_back(std::move(e));
            if (stuck) {
                // Task 177: the blade stopped in the body: the swing ends there, and pulling it out holds the attacker.
                a.markHit(0);
                a.stun(atk.recoilStun);
                break;
            }
            if (!atk.sweep) {
                a.markHit(0); // "landed": no second target this swing
                break;
            }
        }
        if (wall.hit && !a.hitThisSwing(0) && a.state() == Combatant::State::Active) {
            // It hit the wall: the swing ends there and the arm jars back.
            a.markHit(0);
            m_recoils.push_back({ a.id(), atk.name, wall.point, wall.normal });
            a.stun(atk.recoilStun);
            if (atk.hitStop > 0.0f) a.hold(atk.hitStop);
        }
    }
    return m_events;
}

} // namespace khy
