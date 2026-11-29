// The deterministic fight simulation rollback saves, loads and re-runs: no floats, no clocks, no pointers
#include "Sim.h"

#include <algorithm>
#include <cstdlib>

namespace rbf {

namespace {

constexpr int32_t kGravity = 5;      // mm per frame per frame
constexpr int32_t kJumpUp = 92;      // apex ~850 mm after ~18 frames
constexpr int32_t kJumpSide = 38;
constexpr int32_t kWalkForward = 34, kWalkBack = 26;
constexpr int32_t kBodyHalf = 280;   // half the width of a body: two can't come closer than twice this
constexpr int32_t kStandHeight = 1750, kCrouchHeight = 1100;
constexpr int kIntroFrames = 90, kRoundOverFrames = 150, kMatchOverFrames = 300;

//                                    start act rec  dmg  reach  low  high  hit block push
constexpr AttackInfo kPunchMove     { 5,  3,  10,  60,   880, 1150, 1500, 15,  9,   10 };
constexpr AttackInfo kKickMove    { 9,  4,  16, 100,  1150,  500, 1100, 19, 11,   14 };
constexpr AttackInfo kSweepMove     { 8,  4,  20,  80,  1150,    0,  350, 22, 12,   10 }; // crouch + kick: block it crouching
constexpr AttackInfo kAirKickMove   { 6, 10,   6,  90,   950,  -400,  500, 17, 10,   12 }; // low/high relative to the attacker's feet; block it standing

void place(State& s) {
    for (int i = 0; i < 2; ++i) {
        Fighter& f = s.f[i];
        const uint8_t wins = f.wins;
        f = Fighter{};
        f.wins = wins;
        f.x = i == 0 ? -1500 : 1500;
        f.facing = i == 0 ? 1 : -1;
        f.health = kHealth;
    }
    s.clock = kRoundFrames;
}

bool airborne(const Fighter& f) { return f.y > 0 || f.action == Action::Jump || f.action == Action::AirKick; }
bool busy(const Fighter& f) {
    return f.action == Action::Punch || f.action == Action::Kick || f.action == Action::Sweep || f.action == Action::AirKick ||
           f.action == Action::Hitstun || f.action == Action::Blockstun || f.action == Action::Down;
}

void startAction(Fighter& f, Action a) {
    f.action = a;
    f.actionFrame = 0;
    f.hitDone = 0;
}

// What the player's buttons do this frame, before physics.
void control(Fighter& f, uint8_t in, uint8_t pressed) {
    if (f.action == Action::Hitstun || f.action == Action::Blockstun) {
        if (f.stun > 0) --f.stun;
        if (f.stun == 0) startAction(f, Action::Idle);
        return;
    }
    if (f.action == Action::Down) { // swept off their feet: up again once the stun is over (a knockout stays down)
        if (f.stun > 0) --f.stun;
        if (f.stun == 0 && f.health > 0) startAction(f, Action::Idle);
        return;
    }
    if (airborne(f)) {
        if ((pressed & kKick) && f.action == Action::Jump) startAction(f, Action::AirKick);
        return;
    }
    if (const AttackInfo* a = attackOf(f.action)) {
        if (f.actionFrame < a->startup + a->active + a->recovery) return;
        startAction(f, Action::Idle);
    }
    const bool down = (in & kDown) != 0;
    if (pressed & kPunch) {
        startAction(f, Action::Punch);
        f.vx = 0;
        return;
    }
    if (pressed & kKick) {
        startAction(f, down ? Action::Sweep : Action::Kick);
        f.vx = 0;
        return;
    }
    if (in & kBlock) {
        if (f.action != Action::Block) startAction(f, Action::Block);
        f.vx = 0;
        return;
    }
    if (pressed & kUp) {
        startAction(f, Action::Jump);
        f.vy = kJumpUp;
        const int dir = ((in & kRight) ? 1 : 0) - ((in & kLeft) ? 1 : 0);
        f.vx = dir * kJumpSide;
        return;
    }
    if (down) {
        if (f.action != Action::Crouch) startAction(f, Action::Crouch);
        f.vx = 0;
        return;
    }
    const int dir = ((in & kRight) ? 1 : 0) - ((in & kLeft) ? 1 : 0);
    if (dir != 0) {
        if (f.action != Action::Walk) startAction(f, Action::Walk);
        f.vx = dir * (dir == f.facing ? kWalkForward : kWalkBack);
    } else {
        if (f.action != Action::Idle) startAction(f, Action::Idle);
        f.vx = 0;
    }
}

void move(Fighter& f) {
    f.x += f.vx;
    if (airborne(f)) {
        f.y += f.vy;
        f.vy -= kGravity;
        if (f.y <= 0) {
            f.y = 0;
            f.vy = 0;
            f.vx = 0;
            if (f.action == Action::Jump || f.action == Action::AirKick) startAction(f, Action::Idle);
        }
    } else if (f.action == Action::Hitstun || f.action == Action::Blockstun) {
        // pushed back, slowing down
        f.vx = f.vx > 0 ? std::max(0, f.vx - 2) : std::min(0, f.vx + 2);
    }
    f.x = std::clamp(f.x, -kStageHalf + kBodyHalf, kStageHalf - kBodyHalf);
    ++f.actionFrame;
}

// Does `a`'s attack reach `d` this frame? The box runs from the attacker's front out to its reach,
// between low and high (from the floor, or from the attacker's feet in the air).
bool reaches(const Fighter& a, const AttackInfo& at, const Fighter& d) {
    const int32_t from = a.x + a.facing * 150, to = a.x + a.facing * at.reach;
    const int32_t lo = std::min(from, to), hi = std::max(from, to);
    if (d.x + kBodyHalf < lo || d.x - kBodyHalf > hi) return false;
    const int32_t base = a.action == Action::AirKick ? a.y : 0;
    const int32_t boxLow = base + at.low, boxHigh = base + at.high;
    const int32_t bodyLow = d.y, bodyHigh = d.y + (crouching(d) ? kCrouchHeight : kStandHeight);
    return boxHigh >= bodyLow && boxLow <= bodyHigh;
}

void hit(State& s, int attacker) {
    Fighter& a = s.f[attacker];
    Fighter& d = s.f[1 - attacker];
    const AttackInfo* at = attackOf(a.action);
    if (!at || a.hitDone || a.actionFrame < at->startup || a.actionFrame >= at->startup + at->active) return;
    if (!reaches(a, *at, d)) return;
    a.hitDone = 1;
    // A block works facing the attack: a sweep only crouching, a kick from the air only standing.
    const bool guarding = d.action == Action::Block || d.action == Action::Blockstun;
    const bool crouchGuard = guarding && crouching(d);
    bool blocked = guarding && !airborne(d);
    if (a.action == Action::Sweep && !crouchGuard) blocked = false;
    if (a.action == Action::AirKick && crouchGuard) blocked = false;
    ++s.hits;
    s.lastHitX = (a.x + d.x) / 2;
    s.lastHitY = a.action == Action::Sweep ? 250 : (a.action == Action::AirKick ? a.y + 300 : (at->low + at->high) / 2);
    s.lastHitBlocked = blocked ? 1 : 0;
    if (blocked) {
        d.health -= at->damage / 10; // chip
        startAction(d, Action::Blockstun);
        d.stun = static_cast<uint16_t>(at->blockstun);
        d.vx = a.facing * at->push;
        a.combo = 0;
    } else {
        ++a.combo;
        const int scale = std::max(40, 100 - (a.combo - 1) * 15); // combos lose punch
        d.health -= at->damage * scale / 100;
        startAction(d, a.action == Action::Sweep ? Action::Down : Action::Hitstun);
        d.stun = static_cast<uint16_t>(a.action == Action::Sweep ? 40 : at->hitstun);
        d.vx = a.facing * (at->push + 4);
        if (airborne(d)) d.vy = std::max(d.vy, 20);
    }
    d.health = std::max(d.health, 0);
}

void separate(State& s) {
    Fighter& a = s.f[0];
    Fighter& b = s.f[1];
    if (airborne(a) || airborne(b)) return;
    const int32_t gap = b.x - a.x, need = 2 * kBodyHalf;
    if (std::abs(gap) >= need) return;
    const int32_t push = need - std::abs(gap);
    const int dir = gap > 0 ? 1 : (gap < 0 ? -1 : 1);
    a.x -= dir * (push / 2);
    b.x += dir * (push - push / 2);
    for (Fighter* f : { &a, &b }) f->x = std::clamp(f->x, -kStageHalf + kBodyHalf, kStageHalf - kBodyHalf);
}

void face(State& s) {
    for (int i = 0; i < 2; ++i) {
        Fighter& f = s.f[i];
        const Fighter& o = s.f[1 - i];
        if (busy(f) || airborne(f) || f.action == Action::Block) continue;
        if (o.x != f.x) f.facing = o.x > f.x ? 1 : -1;
    }
}

} // namespace

const AttackInfo* attackOf(Action a) {
    switch (a) {
    case Action::Punch: return &kPunchMove;
    case Action::Kick: return &kKickMove;
    case Action::Sweep: return &kSweepMove;
    case Action::AirKick: return &kAirKickMove;
    default: return nullptr;
    }
}

bool crouching(const Fighter& f) {
    if (f.action == Action::Crouch || f.action == Action::Sweep) return true;
    return (f.action == Action::Block || f.action == Action::Blockstun) && (f.held & kDown);
}

void reset(State& s) {
    s = State{};
    s.f[0].wins = s.f[1].wins = 0;
    place(s);
}

void step(State& s, const uint8_t input[2]) {
    ++s.frame;
    ++s.phaseFrame;
    uint8_t pressed[2];
    for (int i = 0; i < 2; ++i) pressed[i] = static_cast<uint8_t>(input[i] & ~s.f[i].held);
    switch (s.phase) {
    case Phase::Intro:
        if (s.phaseFrame >= kIntroFrames) {
            s.phase = Phase::Fight;
            s.phaseFrame = 0;
        }
        break;
    case Phase::Fight: {
        for (int i = 0; i < 2; ++i) control(s.f[i], input[i], pressed[i]);
        for (int i = 0; i < 2; ++i) move(s.f[i]);
        // both attacks are checked against where everyone stands now: a trade hits both
        hit(s, 0);
        hit(s, 1);
        separate(s);
        face(s);
        if (s.clock > 0) --s.clock;
        const bool ko = s.f[0].health <= 0 || s.f[1].health <= 0;
        if (ko || s.clock == 0) {
            const int32_t h0 = s.f[0].health, h1 = s.f[1].health;
            s.lastWinner = h0 == h1 ? 2 : (h0 > h1 ? 0 : 1);
            if (s.lastWinner < 2) ++s.f[s.lastWinner].wins;
            for (int i = 0; i < 2; ++i)
                if (s.f[i].health <= 0) startAction(s.f[i], Action::Down);
            s.phase = (s.f[0].wins >= kWinsNeeded || s.f[1].wins >= kWinsNeeded) ? Phase::MatchOver : Phase::RoundOver;
            s.phaseFrame = 0;
        }
        break;
    }
    case Phase::RoundOver:
        for (int i = 0; i < 2; ++i) move(s.f[i]); // the loser slides to a stop
        if (s.phaseFrame >= kRoundOverFrames) {
            ++s.round;
            place(s);
            s.phase = Phase::Intro;
            s.phaseFrame = 0;
        }
        break;
    case Phase::MatchOver:
        if (s.phaseFrame >= kMatchOverFrames) {
            const int32_t frame = s.frame;
            const uint32_t hits = s.hits;
            reset(s);
            s.frame = frame;
            s.hits = hits;
        }
        break;
    }
    for (int i = 0; i < 2; ++i) s.f[i].held = input[i];
}

// ---- bytes: field by field, so padding never gets into a checksum

namespace {
struct Out {
    std::vector<uint8_t>& b;
    void i32(int32_t v) {
        const auto u = static_cast<uint32_t>(v);
        for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(u >> (8 * i)));
    }
    void u8(uint8_t v) { b.push_back(v); }
};
struct In {
    const std::vector<uint8_t>& b;
    size_t at = 0;
    bool ok = true;
    int32_t i32() {
        if (at + 4 > b.size()) {
            ok = false;
            return 0;
        }
        uint32_t u = 0;
        for (int i = 0; i < 4; ++i) u |= static_cast<uint32_t>(b[at++]) << (8 * i);
        return static_cast<int32_t>(u);
    }
    uint8_t u8() {
        if (at + 1 > b.size()) {
            ok = false;
            return 0;
        }
        return b[at++];
    }
};
} // namespace

std::vector<uint8_t> save(const State& s) {
    std::vector<uint8_t> b;
    b.reserve(128);
    Out o{ b };
    o.i32(s.frame);
    o.u8(static_cast<uint8_t>(s.phase));
    o.u8(s.round);
    o.u8(s.lastWinner);
    o.i32(s.phaseFrame);
    o.i32(s.clock);
    o.i32(static_cast<int32_t>(s.hits));
    o.i32(s.lastHitX);
    o.i32(s.lastHitY);
    o.u8(s.lastHitBlocked);
    for (const Fighter& f : s.f) {
        o.i32(f.x);
        o.i32(f.y);
        o.i32(f.vx);
        o.i32(f.vy);
        o.i32(f.health);
        o.u8(static_cast<uint8_t>(f.facing));
        o.u8(static_cast<uint8_t>(f.action));
        o.u8(f.held);
        o.u8(f.hitDone);
        o.i32(f.actionFrame);
        o.i32(f.stun);
        o.u8(f.wins);
        o.u8(f.combo);
    }
    return b;
}

bool load(State& s, const std::vector<uint8_t>& bytes) {
    In in{ bytes };
    State t;
    t.frame = in.i32();
    t.phase = static_cast<Phase>(in.u8());
    t.round = in.u8();
    t.lastWinner = in.u8();
    t.phaseFrame = in.i32();
    t.clock = in.i32();
    t.hits = static_cast<uint32_t>(in.i32());
    t.lastHitX = in.i32();
    t.lastHitY = in.i32();
    t.lastHitBlocked = in.u8();
    for (Fighter& f : t.f) {
        f.x = in.i32();
        f.y = in.i32();
        f.vx = in.i32();
        f.vy = in.i32();
        f.health = in.i32();
        f.facing = static_cast<int8_t>(in.u8());
        f.action = static_cast<Action>(in.u8());
        f.held = in.u8();
        f.hitDone = in.u8();
        f.actionFrame = static_cast<uint16_t>(in.i32());
        f.stun = static_cast<uint16_t>(in.i32());
        f.wins = in.u8();
        f.combo = in.u8();
    }
    if (!in.ok || in.at != bytes.size()) return false;
    s = t;
    return true;
}

// ---- the bot

uint8_t botInput(const State& s, int seat, uint32_t salt) {
    if (s.phase != Phase::Fight) return 0;
    const Fighter& me = s.f[seat];
    const Fighter& them = s.f[1 - seat];
    // a different "mood" every 20 frames, from the frame number alone
    uint32_t h = static_cast<uint32_t>(s.frame / 20) * 2654435761u ^ (salt + static_cast<uint32_t>(seat) * 40503u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    const uint32_t roll = h % 100;
    const int32_t dist = std::abs(them.x - me.x);
    const uint8_t toward = them.x > me.x ? kRight : kLeft;
    const uint8_t away = toward == kRight ? kLeft : kRight;
    uint8_t in = 0;
    const AttackInfo* their = attackOf(them.action);
    if (their && them.actionFrame < their->startup && dist < 1400 && roll < 55)
        return static_cast<uint8_t>(kBlock | (them.action == Action::Sweep ? kDown : 0)); // sees it coming
    if (dist > 1100) {
        in |= roll < 80 ? toward : away;
        if (roll > 92) in |= kUp;
    } else if (dist > 750) {
        if (roll < 35) in |= kKick;
        else if (roll < 50) in |= kDown | kKick;
        else if (roll < 75) in |= toward;
        else in |= away;
    } else {
        if (roll < 45) in |= kPunch;
        else if (roll < 60) in |= kKick;
        else if (roll < 75) in |= away;
        else if (roll < 85) in |= kBlock;
    }
    // a press needs a release in between: let go on odd frames so attacks repeat
    if ((s.frame & 1) == 0) in = static_cast<uint8_t>(in & ~(kPunch | kKick | kUp));
    return in;
}

} // namespace rbf
