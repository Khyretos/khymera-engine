// Credit: see khy/EnemyBrain.h.
#include "khy/EnemyBrain.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace khy::enemy {

namespace {

glm::vec3 flat(const glm::vec3& v) { return glm::vec3(v.x, 0.0f, v.z); }

glm::vec3 unit(const glm::vec3& v, const glm::vec3& fallback = glm::vec3(0.0f, 0.0f, 1.0f)) {
    const glm::vec3 f = flat(v);
    const float len = glm::length(f);
    return len > 1e-4f ? f / len : fallback;
}

glm::vec3 perp(const glm::vec3& d) { return glm::vec3(-d.z, 0.0f, d.x); }

} // namespace

const char* modeName(Mode m) {
    switch (m) {
    case Mode::Patrol: return "patrol";
    case Mode::Alert: return "alert";
    case Mode::Approach: return "approach";
    case Mode::Circle: return "circle";
    case Mode::Attack: return "attack";
    case Mode::Guard: return "guard";
    case Mode::Dodge: return "dodge";
    case Mode::Retreat: return "retreat";
    case Mode::Wounded: return "wounded";
    case Mode::Flee: return "flee";
    case Mode::Cower: return "cower";
    case Mode::Dead: return "dead";
    case Mode::Crawl: return "crawl";
    }
    return "?";
}

bool AttackTokens::holds(CombatantId id) const { return std::find(m_holders.begin(), m_holders.end(), id) != m_holders.end(); }

bool AttackTokens::request(CombatantId id) {
    if (holds(id)) return true;
    if (static_cast<int>(m_holders.size()) >= m_max) return false;
    m_holders.push_back(id);
    return true;
}

void AttackTokens::release(CombatantId id) { std::erase(m_holders, id); }

Brain::Brain(const Personality& p, uint32_t seed) : m_p(p), m_rng(seed ? seed : 1u), m_morale(p.courage) {}

float Brain::random() {
    // xorshift32: the same seed gives the same choices on every machine.
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return static_cast<float>(m_rng & 0xFFFFFFu) / 16777216.0f;
}

void Brain::enter(Mode m) {
    m_mode = m;
    m_time = 0.0f;
    m_swung = false;
    m_dodgePicked = false;
    m_guardRaised = false;
}

Decision Brain::think(const Senses& s, float dt, AttackTokens* tokens, CombatantId self) {
    Decision d;
    d.face = unit(s.facing);
    m_clock += dt;
    m_time += dt;
    auto release = [&] {
        if (tokens && self) tokens->release(self);
    };
    if (!s.alive) {
        release();
        if (m_mode != Mode::Dead) enter(Mode::Dead);
        d.mode = Mode::Dead;
        return d;
    }

    // Heart: hurt and a fallen friend take it, time gives it back (up to its courage).
    if (s.healthFraction < m_lastHealth) m_morale -= (m_lastHealth - s.healthFraction) * m_p.woundMorale;
    m_lastHealth = s.healthFraction;
    if (s.alliesDeadNearby > m_alliesDead) m_morale -= static_cast<float>(s.alliesDeadNearby - m_alliesDead) * m_p.allyDeathMorale;
    m_alliesDead = s.alliesDeadNearby;
    // A limb cut off (task 186) takes its heart too, and it screams.
    const bool maimed = s.limbsOff > m_limbsOff;
    if (maimed) m_morale -= static_cast<float>(s.limbsOff - m_limbsOff) * m_p.maimMorale;
    m_limbsOff = s.limbsOff;
    m_morale = std::clamp(m_morale + m_p.moraleRecovery * dt, 0.0f, std::max(m_p.courage, 0.0f));
    if (m_morale < 0.0f) m_morale = 0.0f;

    const glm::vec3 to = s.hasTarget ? flat(s.targetFeet - s.feet) : glm::vec3(0.0f);
    const float dist = glm::length(to);
    const glm::vec3 toward = s.hasTarget ? unit(to, d.face) : d.face;
    const bool inFront = glm::dot(d.face, toward) > std::cos(glm::radians(m_p.sightCone * 0.5f));
    const bool noticed = s.hasTarget && (dist <= m_p.hearRange || (dist <= m_p.sightRange && inFront));

    // Without a leg it drags itself away from its target, whatever else it wanted (task 186).
    if (s.crawling) {
        release();
        if (m_mode != Mode::Crawl) enter(Mode::Crawl);
        d.mode = Mode::Crawl;
        d.wounded = maimed;
        if (s.hasTarget) {
            d.face = -toward;
            d.velocity = -toward * m_p.crawlSpeed;
        }
        return d;
    }

    // What it does when it is hurt or has lost heart comes before everything but dying. Without its weapon (its
    // weapon arm cut off) it has no heart for a fight at all.
    const bool lostHeart = m_morale < m_p.fleeMorale || !s.armed;
    const bool fighting = m_mode != Mode::Patrol && m_mode != Mode::Alert && m_mode != Mode::Flee && m_mode != Mode::Cower && m_mode != Mode::Wounded;
    if (maimed) {
        // A limb came off: it holds the stump and screams first, then flees or backs off (Wounded below).
        release();
        m_woundedDone = true;
        enter(Mode::Wounded);
        d.wounded = true;
    } else if (s.hasTarget && m_mode != Mode::Flee && m_mode != Mode::Cower && lostHeart && m_mode != Mode::Wounded) {
        release();
        enter(Mode::Flee);
    } else if (fighting && !m_woundedDone && s.healthFraction < m_p.woundedHealth && !s.busy) {
        release();
        m_woundedDone = true;
        enter(Mode::Wounded);
        d.wounded = true;
    }

    // Its target swings at it: when it has read the swing it guards or dodges (a mind that reads slowly or wrongly gets hit).
    const bool swinging = s.hasTarget && (s.targetState == Combatant::State::Windup || s.targetState == Combatant::State::Active) && dist <= 4.5f &&
                          glm::dot(unit(s.targetFacing), -toward) > 0.3f;
    const bool canReact = m_mode == Mode::Approach || m_mode == Mode::Circle || m_mode == Mode::Retreat || (m_mode == Mode::Attack && !m_swung);
    if (swinging && canReact) {
        if (m_swingSeenAt < 0.0f) {
            m_swingSeenAt = m_clock;
            m_reacted = false;
        }
        if (!m_reacted && m_clock - m_swingSeenAt >= m_p.reaction) {
            m_reacted = true;
            release();
            if (random() < m_p.dodgeChance) {
                enter(Mode::Dodge);
                d.action = Decision::Action::Dodge;
                d.mode = Mode::Dodge;
                d.velocity = perp(toward) * (random() < 0.5f ? 1.0f : -1.0f) * m_p.runSpeed * 1.3f;
                d.face = toward;
                return d;
            }
            // The guard goes to the side the swing comes from; a misread guards the wrong side.
            SwingFrom from = s.targetSwingFrom;
            if (from == SwingFrom::Any || from == SwingFrom::Thrust) from = SwingFrom::Right;
            m_guardSide = from;
            if (random() >= m_p.accuracy) {
                const SwingFrom all[3] = { SwingFrom::Left, SwingFrom::Right, SwingFrom::Top };
                SwingFrom pick = all[static_cast<size_t>(random() * 3.0f) % 3];
                if (pick == from) pick = all[(static_cast<size_t>(pick == SwingFrom::Left ? 0 : pick == SwingFrom::Right ? 1 : 2) + 1) % 3];
                m_guardSide = pick;
            }
            m_guardParry = random() < m_p.parryChance;
            // A parry waits for the last moment: the guard goes up just before the blow lands.
            m_guardDelay = m_guardParry ? std::max(0.0f, s.targetWindupLeft - 0.1f) : 0.0f;
            enter(Mode::Guard);
        }
    } else if (!swinging) {
        m_swingSeenAt = -1.0f;
        m_reacted = false;
    }

    d.face = toward;
    switch (m_mode) {
    case Mode::Patrol: {
        if (noticed) {
            enter(Mode::Alert);
            break;
        }
        if (!m_patrol.empty()) {
            const glm::vec3 p = m_patrol[m_patrolAt % m_patrol.size()];
            const glm::vec3 g = flat(p - s.feet);
            if (glm::length(g) < 0.6f) m_patrolAt = (m_patrolAt + 1) % m_patrol.size();
            else {
                d.face = unit(g);
                d.velocity = d.face * m_p.patrolSpeed;
            }
        } else {
            d.face = unit(s.facing);
        }
        break;
    }
    case Mode::Alert:
        if (!s.hasTarget || dist > m_p.sightRange * 1.5f) {
            enter(Mode::Patrol);
        } else if (m_time >= m_p.alertTime) {
            enter(Mode::Approach);
        }
        break;
    case Mode::Approach:
        if (!s.hasTarget || dist > m_p.sightRange * 1.5f) {
            enter(Mode::Patrol);
            break;
        }
        d.velocity = toward * (m_p.aggression > 0.7f ? m_p.runSpeed : m_p.walkSpeed);
        if (dist <= m_p.circleRadius) {
            enter(Mode::Circle);
            m_waitFor = (2.2f - 1.8f * m_p.aggression) * (0.6f + 0.8f * random());
            m_circleFor = 0.0f;
        }
        break;
    case Mode::Circle: {
        if (!s.hasTarget || dist > m_p.sightRange * 1.5f) {
            enter(Mode::Patrol);
            break;
        }
        if (dist > m_p.circleRadius * 1.5f) {
            enter(Mode::Approach);
            break;
        }
        m_circleFor -= dt;
        if (m_circleFor <= 0.0f) {
            m_circleDir = random() < 0.5f ? 1.0f : -1.0f;
            m_circleFor = 1.5f + 1.5f * random();
        }
        // Sideways round the target, and in or out to keep its distance.
        const float radial = glm::clamp((dist - m_p.circleRadius) * 1.5f, -1.0f, 1.0f);
        d.velocity = (perp(toward) * m_circleDir * 0.8f + toward * radial * 0.6f) * m_p.walkSpeed;
        m_waitFor -= dt;
        if (m_waitFor <= 0.0f && !s.busy) {
            if (!tokens || (self && tokens->request(self))) {
                enter(Mode::Attack);
            } else {
                m_waitFor = 0.3f; // no token free: stay in the ring and ask again soon
            }
        }
        break;
    }
    case Mode::Attack: {
        if (!s.hasTarget) {
            release();
            enter(Mode::Patrol);
            break;
        }
        if (!m_swung) {
            if (dist > m_p.attackRange) {
                d.velocity = toward * m_p.runSpeed; // step in
            } else if (!s.busy) {
                const bool heavy = random() < m_p.aggression * 0.5f;
                const SwingFrom sides[3] = { SwingFrom::Left, SwingFrom::Right, SwingFrom::Top };
                d.action = heavy ? Decision::Action::Heavy : Decision::Action::Light;
                d.side = sides[static_cast<size_t>(random() * 3.0f) % 3];
                m_swung = true;
                m_comboLeft = (!heavy && random() < m_p.aggression) ? 1 : 0;
                m_swingSeenAt = -1.0f;
            }
            if (m_time > 3.0f) { // it never got there (blocked): back to waiting
                release();
                enter(Mode::Circle);
                m_waitFor = 1.0f;
            }
        } else {
            // The swing is on: when it is over, a follow-up if it is still in reach, else back to circling.
            if (!s.busy && m_time > 0.15f) {
                if (m_comboLeft > 0 && dist <= m_p.attackRange * 1.3f) {
                    --m_comboLeft;
                    d.action = Decision::Action::Light;
                    d.side = random() < 0.5f ? SwingFrom::Left : SwingFrom::Right;
                    m_time = 0.0f;
                } else {
                    release();
                    enter(Mode::Circle);
                    m_waitFor = (2.2f - 1.8f * m_p.aggression) * (0.6f + 0.8f * random());
                }
            }
        }
        break;
    }
    case Mode::Guard: {
        // The guard goes up (late, for a parry) and stays while the swing lasts, then comes down.
        if (!m_guardRaised && m_time >= m_guardDelay) {
            d.action = Decision::Action::GuardUp;
            d.side = m_guardSide;
            d.parry = m_guardParry;
            m_guardRaised = true;
        }
        if (m_guardRaised && !swinging && m_time > m_guardDelay + 0.25f) {
            d.action = Decision::Action::GuardDown;
            enter(Mode::Circle);
            m_waitFor = (1.4f - 1.0f * m_p.aggression) * (0.6f + 0.8f * random());
        } else if (m_time > 2.5f) { // never stuck behind a guard
            d.action = Decision::Action::GuardDown;
            enter(Mode::Circle);
        }
        break;
    }
    case Mode::Dodge:
        d.velocity = perp(toward) * m_circleDir * m_p.runSpeed;
        if (m_time >= 0.35f) enter(Mode::Circle), m_waitFor = 0.3f;
        break;
    case Mode::Retreat:
        d.velocity = -toward * m_p.walkSpeed;
        if (m_time >= 1.0f) enter(Mode::Circle);
        break;
    case Mode::Wounded:
        // It holds the wound and stands still, hurt, facing what hurt it.
        if (m_time >= m_p.woundedTime) {
            if (lostHeart) enter(Mode::Flee);
            else enter(Mode::Retreat);
        }
        break;
    case Mode::Flee: {
        if (!s.hasTarget || dist > m_p.sightRange * 1.2f) {
            enter(Mode::Cower);
            break;
        }
        const glm::vec3 away = -toward;
        d.velocity = away * m_p.runSpeed;
        d.face = away;
        break;
    }
    case Mode::Cower:
        d.velocity = glm::vec3(0.0f);
        if (s.armed && m_time >= m_p.cowerTime && m_morale >= m_p.fleeMorale + 0.1f) enter(s.hasTarget && noticed ? Mode::Alert : Mode::Patrol);
        break;
    case Mode::Dead: break;
    case Mode::Crawl:
        // Crawling no more (a new round put the leg back): it starts over.
        enter(Mode::Patrol);
        break;
    }
    d.mode = m_mode;
    return d;
}

} // namespace khy::enemy
