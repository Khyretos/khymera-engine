// Vital points and wounds (khy/Wounds.h, task 186).
#include "khy/Wounds.h"

#include <algorithm>
#include <cctype>

namespace khy {

namespace {

std::string lower(const std::string& s) {
    std::string l = s;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return l;
}

bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

bool endsWith(const std::string& s, const char* tail) {
    const std::string t(tail);
    return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
}

// -1 left, 1 right, 0 neither: "left ...", "..._l", "....l", "l_..." and the same for right.
int sideOf(const std::string& l) {
    if (has(l, "left") || endsWith(l, "_l") || endsWith(l, ".l") || l.rfind("l_", 0) == 0) return -1;
    if (has(l, "right") || endsWith(l, "_r") || endsWith(l, ".r") || l.rfind("r_", 0) == 0) return 1;
    return 0;
}

} // namespace

const char* toString(StrikeCut c) {
    switch (c) {
    case StrikeCut::Blunt: return "blunt";
    case StrikeCut::Edge: return "edge";
    case StrikeCut::Point: return "point";
    }
    return "?";
}

bool strikeCutNamed(const std::string& name, StrikeCut& out) {
    if (name == "blunt") out = StrikeCut::Blunt;
    else if (name == "edge") out = StrikeCut::Edge;
    else if (name == "point") out = StrikeCut::Point;
    else return false;
    return true;
}

const char* toString(Limb l) {
    switch (l) {
    case Limb::None: return "";
    case Limb::Head: return "head";
    case Limb::ArmLeft: return "left arm";
    case Limb::ArmRight: return "right arm";
    case Limb::LegLeft: return "left leg";
    case Limb::LegRight: return "right leg";
    }
    return "?";
}

Limb limbOf(const std::string& name, int* depth) {
    const std::string l = lower(name);
    int d = 0;
    Limb limb = Limb::None;
    if (has(l, "neck")) {
        limb = Limb::Head;
        d = 0;
    } else if (has(l, "head")) {
        limb = Limb::Head;
        d = 1;
    } else if (has(l, "hand") || has(l, "arm")) {
        const int side = sideOf(l);
        if (side != 0) {
            limb = side < 0 ? Limb::ArmLeft : Limb::ArmRight;
            d = has(l, "hand") ? 2 : (has(l, "fore") || has(l, "lower")) ? 1 : 0;
        }
    } else if (has(l, "thigh") || has(l, "calf") || has(l, "leg") || has(l, "foot") || has(l, "shin")) {
        const int side = sideOf(l);
        if (side != 0) {
            limb = side < 0 ? Limb::LegLeft : Limb::LegRight;
            d = has(l, "foot") ? 2 : (has(l, "calf") || has(l, "shin") || has(l, "lower")) ? 1 : 0;
        }
    }
    if (depth) *depth = limb == Limb::None ? 0 : d;
    return limb;
}

void applyWoundDefaults(HitboxSet& set, const WoundDefaults& d) {
    for (BoneCapsule& c : set.capsules) {
        int depth = 0;
        const Limb limb = limbOf(c.name, &depth);
        switch (limb) {
        case Limb::Head:
            if (depth == 0) {
                c.severHealth = d.neck;
                c.vital = d.vitalNeck;
                c.cutResistance = d.neckResist;
            } else {
                c.vital = d.vitalHead; // the skull is not cut through: the head comes off at the neck
                c.cutResistance = d.headResist;
            }
            break;
        case Limb::ArmLeft:
        case Limb::ArmRight:
            c.severHealth = depth == 0 ? d.upperArm : depth == 1 ? d.forearm : d.hand;
            c.cutResistance = depth == 0 ? d.upperArmResist : depth == 1 ? d.forearmResist : d.handResist;
            break;
        case Limb::LegLeft:
        case Limb::LegRight:
            c.severHealth = depth == 0 ? d.thigh : depth == 1 ? d.calf : d.foot;
            c.cutResistance = depth == 0 ? d.thighResist : depth == 1 ? d.calfResist : d.footResist;
            break;
        case Limb::None:
            if (c.zone != BodyZone::Tail) c.cutResistance = d.bodyResist; // ribs, spine, hips: a blade stops in them
            break;
        }
    }
}

void Wounds::setParts(const HitboxSet& set) {
    m_parts.assign(set.capsules.size(), Part{});
    for (size_t i = 0; i < set.capsules.size(); ++i) {
        const BoneCapsule& c = set.capsules[i];
        Part& p = m_parts[i];
        p.limb = limbOf(c.name, &p.depth);
        p.vital = c.vital;
        p.severMax = p.severLeft = std::max(0.0f, c.severHealth);
        p.resist = std::max(0.0f, c.cutResistance);
    }
    m_weaponLost = false;
}

void Wounds::clear() {
    for (Part& p : m_parts) {
        p.severLeft = p.severMax;
        p.taken = 0.0f;
        p.off = false;
    }
    m_weaponLost = false;
}

const Wounds::Part* Wounds::at(int part) const {
    return part >= 0 && static_cast<size_t>(part) < m_parts.size() ? &m_parts[static_cast<size_t>(part)] : nullptr;
}

WoundResult Wounds::take(int part, float damage, StrikeCut cut, bool leftHanded, float energy) {
    WoundResult r;
    if (!at(part) || !(damage > 0.0f)) return r;
    Part& p = m_parts[static_cast<size_t>(part)];
    if (p.off) return r;
    p.taken += damage;
    // A point into a vital part: dead at once, however much health is left.
    if (cut == StrikeCut::Point && p.vital) {
        r.kills = r.vital = true;
        return r;
    }
    if (cut != StrikeCut::Edge) return r;
    // Task 177: the part takes energy out of the blade. Enough left: it cuts all the way through; not: it stops in it.
    if (energy >= 0.0f && p.resist > 0.0f) {
        r.through = energy >= p.resist;
        r.stuck = !r.through;
        r.absorbed = r.through ? p.resist : energy;
        r.energyLeft = energy - r.absorbed;
    }
    if (p.severMax <= 0.0f) return r;
    p.severLeft = r.through ? 0.0f : std::max(0.0f, p.severLeft - damage);
    if (p.severLeft > 0.0f) return r;

    // Cut through: this part comes off, and every part further out on the same limb with it.
    const bool wasCrawling = crawling();
    r.severed = true;
    r.limb = p.limb;
    const int depth = p.depth;
    const Limb limb = p.limb;
    for (size_t i = 0; i < m_parts.size(); ++i) {
        Part& q = m_parts[i];
        const bool goes = static_cast<int>(i) == part || (limb != Limb::None && q.limb == limb && q.depth >= depth);
        if (!goes || q.off) continue;
        q.off = true;
        r.partsOff.push_back(static_cast<int>(i));
        if (q.vital) r.kills = r.vital = true; // the neck cut through takes the head
    }
    if (limb == Limb::Head) r.kills = r.vital = true;
    if (limb == Limb::ArmLeft || limb == Limb::ArmRight) {
        r.pain = true;
        const Limb weaponArm = leftHanded ? Limb::ArmLeft : Limb::ArmRight;
        if (limb == weaponArm && !m_weaponLost) {
            m_weaponLost = true;
            r.dropsWeapon = true;
        }
    }
    if ((limb == Limb::LegLeft || limb == Limb::LegRight) && !wasCrawling) r.crawls = true;
    return r;
}

bool Wounds::off(int part) const {
    const Part* p = at(part);
    return p && p->off;
}

bool Wounds::limbOff(Limb limb) const {
    if (limb == Limb::None) return false;
    for (const Part& p : m_parts)
        if (p.limb == limb && p.off) return true;
    return false;
}

int Wounds::limbsOff() const {
    int n = 0;
    for (Limb l : { Limb::Head, Limb::ArmLeft, Limb::ArmRight, Limb::LegLeft, Limb::LegRight })
        if (limbOff(l)) ++n;
    return n;
}

Limb Wounds::limbOfPart(int part) const {
    const Part* p = at(part);
    return p ? p->limb : Limb::None;
}

float Wounds::damageTo(int part) const {
    const Part* p = at(part);
    return p ? p->taken : 0.0f;
}

float Wounds::cutResistance(int part) const {
    const Part* p = at(part);
    return p ? p->resist : 0.0f;
}

float Wounds::severLeft(int part) const {
    const Part* p = at(part);
    return p ? p->severLeft : 0.0f;
}

bool Wounds::vital(int part) const {
    const Part* p = at(part);
    return p && p->vital;
}

int Wounds::worstPart() const {
    int best = -1;
    float most = 0.0f;
    for (size_t i = 0; i < m_parts.size(); ++i) {
        const Part& p = m_parts[i];
        if (!p.off && p.taken > most) {
            most = p.taken;
            best = static_cast<int>(i);
        }
    }
    return best;
}

} // namespace khy
