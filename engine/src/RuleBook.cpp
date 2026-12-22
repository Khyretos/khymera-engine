// Credit: see khy/RuleBook.h.

// Rule books for generated places (khy/RuleBook.h, docs/RULE_BOOKS.md, task 195).

#include "khy/RuleBook.h"

#include "khy/Random.h"
#include "khy/Index.h"

#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <mutex>
#include <unordered_map>

namespace khy::rulebook {

namespace {

bool has(const std::vector<std::string>& list, const std::string& v) { return std::find(list.begin(), list.end(), v) != list.end(); }

// ---------------------------------------------------------------- the state search

struct Key {
    int place;
    uint64_t opened, picked;
    uint8_t count;
    bool operator==(const Key& o) const { return place == o.place && opened == o.opened && picked == o.picked && count == o.count; }
};
struct KeyHash {
    size_t operator()(const Key& k) const {
        uint64_t h = splitmix64(static_cast<uint64_t>(k.place) * 0x9e3779b97f4a7c15ull ^ k.count);
        h = splitmix64(h ^ k.opened);
        return static_cast<size_t>(splitmix64(h ^ k.picked));
    }
};

struct Searcher {
    const Map& map;
    const Book& book;
    const std::vector<std::string>& loadout;
    std::string usedUp;
    std::vector<int> usedUpBit; // way -> bit (-1 not a used-up way)
    bool dig = false;

    Searcher(const Map& m, const Book& b, const std::vector<std::string>& l) : map(m), book(b), loadout(l) {
        usedUpBit.assign(map.ways.size(), -1);
        int bit = 0;
        for (size_t i = 0; i < map.ways.size(); ++i) {
            const Way& w = map.ways[i];
            if (!w.usesUp || w.needs.empty()) continue;
            if (usedUp.empty()) usedUp = w.needs;
            if (w.needs != usedUp || bit >= 64) continue; // one used-up item a map; extra ways stay shut
            usedUpBit[i] = bit++;
        }
        dig = book.dig || has(loadout, "dig");
    }

    bool hasKey(uint64_t picked, int level) const {
        for (size_t t = 0; t < map.things.size() && t < 64; ++t)
            if ((picked >> t & 1u) && map.things[t].kind == ThingKind::Key && map.things[t].level == level) return true;
        return false;
    }
    bool hasItem(uint64_t picked, const std::string& item) const {
        if (has(loadout, item)) return true;
        for (size_t t = 0; t < map.things.size() && t < 64; ++t)
            if ((picked >> t & 1u) && map.things[t].kind == ThingKind::Pickup && map.things[t].item == item) return true;
        return false;
    }
    bool passable(const Way& w, size_t index, const Analysis::State& s) const {
        if (usedUpBit[index] >= 0) return (s.opened >> usedUpBit[index]) & 1u;
        if (w.usesUp) return false; // a second used-up item kind: not modelled, kept shut
        if (w.lock > 0 && !hasKey(s.picked, w.lock)) return false;
        if (!w.needs.empty() && !(w.needs == "dig" ? dig : hasItem(s.picked, w.needs))) return false;
        return true;
    }
    // Arriving at a place: what lies there is picked up; a refill tops up. Returns what changed.
    uint64_t arrive(Analysis::State& s) const {
        uint64_t got = 0;
        for (size_t t = 0; t < map.things.size() && t < 64; ++t) {
            const Thing& th = map.things[t];
            if (th.place != s.place) continue;
            if (th.kind == ThingKind::Refill) {
                if (th.item == usedUp && s.count < book.refill) {
                    s.count = static_cast<uint8_t>(std::min(book.refill, book.carry));
                    got |= 1ull << t;
                }
                continue;
            }
            if (s.picked >> t & 1u) continue;
            s.picked |= 1ull << t;
            got |= 1ull << t;
            if (th.kind == ThingKind::Pickup && th.item == usedUp) s.count = static_cast<uint8_t>(std::min(book.carry, s.count + th.count));
        }
        return got;
    }
};

std::string stateText(const Map& map, const Analysis& a, const Analysis::State& s) {
    int keys = 0;
    for (size_t t = 0; t < map.things.size() && t < 64; ++t)
        if ((s.picked >> t & 1u) && map.things[t].kind == ThingKind::Key) ++keys;
    std::string text = "in " + map.placeName(s.place) + " with " + std::to_string(keys) + " key" + (keys == 1 ? "" : "s");
    if (!a.usedUpItem.empty()) {
        int opened = 0;
        for (uint64_t o = s.opened; o; o &= o - 1) ++opened;
        text += ", " + std::to_string(s.count) + " " + a.usedUpItem + (s.count == 1 ? "" : "s") + ", " + std::to_string(opened) + " used on walls";
    }
    return text;
}

std::mutex& registryMutex() {
    static std::mutex m;
    return m;
}
std::map<std::string, Rule>& ruleRegistry();
std::map<std::string, Book>& bookRegistry();

void finding(Finding& f, bool ok, std::string why) {
    f.ok = ok;
    if (!ok) f.why = std::move(why);
}

void builtinRules(std::map<std::string, Rule>& r) {
    r["start-and-end"] = { "start-and-end", "there is a start and an end (everything that starts must end)",
        [](const Map& m, const Book&, const Analysis&, const Analysis&, Finding& f) {
            const bool ok = m.start >= 0 && m.start < m.places && m.end >= 0 && m.end < m.places;
            finding(f, ok, m.start < 0 ? "no start (or it is in rock)" : "no end (or it is in rock)");
        } };
    r["end-reachable"] = { "end-reachable", "a traced way leads from the start to the end",
        [](const Map& m, const Book&, const Analysis& full, const Analysis&, Finding& f) {
            if (m.start < 0 || m.end < 0) return finding(f, false, "needs a start and an end");
            if (!full.complete) return finding(f, false, "too many states to prove it");
            finding(f, !full.canFinish.empty() && full.canFinish[0], "no way from " + m.placeName(m.start) + " to " + m.placeName(m.end));
        } };
    r["never-stuck"] = { "never-stuck", "whatever you do (a bomb on the wrong wall, a one-way drop), you can still finish",
        [](const Map& m, const Book& book, const Analysis& full, const Analysis&, Finding& f) {
            if (!full.complete) return finding(f, false, "too many states to prove it");
            for (size_t i = 0; i < full.states.size(); ++i)
                if (!full.canFinish[i]) {
                    std::string why = "stuck " + stateText(m, full, full.states[i]);
                    const std::vector<SoftLock> locks = softLocks(m, book, full, 1);
                    if (!locks.empty()) why += ".\n" + locks[0].text();
                    return finding(f, false, why);
                }
            finding(f, true, "");
        } };
    r["can-leave"] = { "can-leave", "you can always walk back out the entrance, or finish (with or without outside items)",
        [](const Map& m, const Book&, const Analysis& full, const Analysis& alone, Finding& f) {
            for (const Analysis* a : { &alone, &full }) {
                if (!a->complete) return finding(f, false, "too many states to prove it");
                for (size_t i = 0; i < a->states.size(); ++i)
                    if (!a->canLeave[i] && !a->canFinish[i]) return finding(f, false, "can't get out " + stateText(m, *a, a->states[i]));
            }
            finding(f, true, "");
        } };
    r["keys-before-locks"] = { "keys-before-locks", "every locked door's key lies in the dungeon and can be reached before that door",
        [](const Map& m, const Book&, const Analysis& full, const Analysis&, Finding& f) {
            for (const Way& w : m.ways) {
                if (w.lock <= 0) continue;
                int found = -1;
                for (size_t t = 0; t < m.things.size(); ++t)
                    if (m.things[t].kind == ThingKind::Key && m.things[t].level == w.lock) found = static_cast<int>(t);
                if (found < 0) return finding(f, false, "no key for the level " + std::to_string(w.lock) + " door");
                bool reached = false;
                for (const Analysis::State& s : full.states)
                    if (found < 64 && (s.picked >> found & 1u)) reached = true;
                if (!reached) return finding(f, false, "the level " + std::to_string(w.lock) + " key can't be reached");
            }
            finding(f, true, "");
        } };
    r["gates-look-different"] = { "gates-look-different", "a door or wall that needs a key or an item looks different, so you can tell",
        [](const Map& m, const Book&, const Analysis&, const Analysis&, Finding& f) {
            for (const Way& w : m.ways)
                if ((w.lock > 0 || (!w.needs.empty() && w.needs != "dig")) && !w.looksDifferent)
                    return finding(f, false, "a " + (w.kind.empty() ? std::string("gate") : w.kind) + " between " + m.placeName(w.a) + " and " + m.placeName(w.b) + " looks like the rest");
            finding(f, true, "");
        } };
}

void builtinBooks(std::map<std::string, Book>& b) {
    Book s;
    s.name = "static";
    s.title = "Static dungeon";
    s.tip = "walls stay put: strictly solvable, never stuck, always a way out";
    s.rules = { "start-and-end", "end-reachable", "never-stuck", "can-leave", "keys-before-locks", "gates-look-different" };
    b[s.name] = s;
    Book z = s;
    z.name = "zelda";
    z.title = "Zelda-like dungeon";
    z.tip = "the last gate may need an item from outside (a hookshot); you can always walk back out";
    z.outside = { "hookshot" };
    b[z.name] = z;
    Book d;
    d.name = "diggable";
    d.title = "Diggable world";
    d.tip = "the player digs (Deep Rock Galactic, Valheim): digging is the fallback, dead ends are fine";
    d.rules = { "start-and-end", "end-reachable", "can-leave" };
    d.dig = true;
    d.keys = 0;
    d.cracked = 0;
    d.shortcuts = 2;
    b[d.name] = d;
    Book n;
    n.name = "none";
    n.title = "No rule book";
    n.tip = "nothing checked, nothing added (the generator's result as it comes)";
    n.keys = n.cracked = n.shortcuts = 0;
    b[n.name] = n;
}

std::map<std::string, Rule>& ruleRegistry() {
    static std::map<std::string, Rule> r = [] {
        std::map<std::string, Rule> m;
        builtinRules(m);
        return m;
    }();
    return r;
}
std::map<std::string, Book>& bookRegistry() {
    static std::map<std::string, Book> b = [] {
        std::map<std::string, Book> m;
        builtinBooks(m);
        return m;
    }();
    return b;
}

} // namespace

std::string Map::placeName(int place) const {
    if (place >= 0 && static_cast<size_t>(place) < names.size() && !names[static_cast<size_t>(place)].empty()) return names[static_cast<size_t>(place)];
    return "area " + std::to_string(place);
}

namespace {
// analyse(), from the start or (`from`) from any state: the walk that finds every state that follows.
Analysis search(const Map& map, const Book& book, const std::vector<std::string>& loadout, size_t maxStates, const Analysis::State* from) {
    Analysis a;
    a.loadout = loadout;
    if (map.start < 0 || map.start >= map.places) return a;
    Searcher s(map, book, loadout);
    a.usedUpItem = s.usedUp;
    std::unordered_map<Key, int, KeyHash> index;
    std::vector<int> parent;
    std::vector<Analysis::Step> via;
    std::vector<std::vector<int>> back; // reverse edges
    auto add = [&](const Analysis::State& st, int fromHere, const Analysis::Step& step) {
        const Key k{ st.place, st.opened, st.picked, st.count };
        auto [it, fresh] = index.try_emplace(k, static_cast<int>(a.states.size()));
        if (fresh) {
            a.states.push_back(st);
            parent.push_back(fromHere);
            via.push_back(step);
            back.emplace_back();
        }
        if (fromHere >= 0) back[static_cast<size_t>(it->second)].push_back(fromHere);
        return it->second;
    };
    Analysis::State first;
    first.place = map.start;
    Analysis::Step none;
    none.place = map.start;
    if (from) {
        first = *from;
        none.place = first.place;
    } else {
        none.picked = s.arrive(first);
    }
    add(first, -1, none);
    for (size_t i = 0; i < a.states.size(); ++i) {
        if (a.states.size() > maxStates) {
            a.complete = false;
            break;
        }
        const Analysis::State cur = a.states[i];
        auto walkTo = [&](int q, int way) {
            Analysis::State n = cur;
            n.place = q;
            Analysis::Step st;
            st.kind = Analysis::StepKind::Walk;
            st.way = way;
            st.place = q;
            st.picked = s.arrive(n);
            add(n, static_cast<int>(i), st);
        };
        for (size_t w = 0; w < map.ways.size(); ++w) {
            const Way& way = map.ways[w];
            int q = -1;
            if (way.a == cur.place) q = way.b;
            else if (way.b == cur.place && !way.oneWay) q = way.a;
            if (q < 0 || q == cur.place) continue;
            if (s.passable(way, w, cur)) {
                walkTo(q, static_cast<int>(w));
            } else if (s.usedUpBit[w] >= 0 && cur.count > 0) {
                Analysis::State n = cur;
                n.opened |= 1ull << s.usedUpBit[w];
                n.count = static_cast<uint8_t>(cur.count - 1);
                Analysis::Step st;
                st.kind = Analysis::StepKind::Open;
                st.way = static_cast<int>(w);
                st.place = cur.place;
                add(n, static_cast<int>(i), st);
            }
        }
        if (s.dig)
            for (int q = 0; q < map.places; ++q)
                if (q != cur.place) walkTo(q, -1);
    }
    const size_t n = a.states.size();
    auto propagate = [&](int goal, std::vector<uint8_t>& out) {
        out.assign(n, 0);
        std::deque<int> queue;
        for (size_t i = 0; i < n; ++i)
            if (a.states[i].place == goal) {
                out[i] = 1;
                queue.push_back(static_cast<int>(i));
            }
        while (!queue.empty()) {
            const int u = queue.front();
            queue.pop_front();
            for (int v : back[static_cast<size_t>(u)])
                if (!out[static_cast<size_t>(v)]) {
                    out[static_cast<size_t>(v)] = 1;
                    queue.push_back(v);
                }
        }
    };
    propagate(map.end, a.canFinish);
    propagate(map.exit >= 0 ? map.exit : map.start, a.canLeave);
    // The first state found at the end is the fewest steps from the start (breadth first).
    for (size_t i = 0; i < n; ++i) {
        if (a.states[i].place != map.end) continue;
        std::vector<Analysis::Step> steps;
        for (int k = static_cast<int>(i); k >= 0; k = parent[static_cast<size_t>(k)]) steps.push_back(via[static_cast<size_t>(k)]);
        std::reverse(steps.begin(), steps.end());
        a.solution = std::move(steps);
        break;
    }
    a.parent = std::move(parent);
    a.via = std::move(via);
    return a;
}
} // namespace

Analysis analyse(const Map& map, const Book& book, const std::vector<std::string>& loadout, size_t maxStates) {
    return search(map, book, loadout, maxStates, nullptr);
}

// ---------------------------------------------------------------- the shortest ways to get stuck (task 212)

namespace {

std::string wayText(const Map& m, const Way& w) {
    std::string what = w.kind.empty() ? "way" : w.kind;
    if (w.lock > 0) what = "level " + std::to_string(w.lock) + " " + what;
    return "the " + what + " between " + m.placeName(w.a) + " and " + m.placeName(w.b);
}

std::string countText(int n, const std::string& item) { return std::to_string(n) + " " + item + (n == 1 ? "" : "s"); }

// "the level 2 key and 2 bombs", for what a step picked up.
std::string thingsText(const Map& m, uint64_t picked) {
    std::vector<std::string> parts;
    for (size_t t = 0; t < m.things.size() && t < 64; ++t) {
        if (!(picked >> t & 1u)) continue;
        const Thing& th = m.things[t];
        if (th.kind == ThingKind::Key) parts.push_back("the level " + std::to_string(th.level) + " key");
        else if (th.kind == ThingKind::Pickup) parts.push_back(countText(th.count, th.item));
        else parts.push_back("a " + th.item + " refill");
    }
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? (i + 1 == parts.size() ? " and " : ", ") : "") + parts[i];
    return out;
}

std::string listText(const std::vector<std::string>& names, size_t most = 3) {
    std::string out;
    for (size_t i = 0; i < names.size() && i < most; ++i) out += (i ? (i + 1 == std::min(names.size(), most) && names.size() <= most ? " and " : ", ") : "") + names[i];
    if (names.size() > most) out += " and " + std::to_string(names.size() - most) + " more";
    return out;
}

// True when the end can be walked to from `from` through the map's ways, whatever they need (a plain picture of the map).
bool leadsToEnd(const Map& m, int from) {
    std::vector<uint8_t> seen(static_cast<size_t>(std::max(m.places, 0)), 0);
    std::deque<int> queue{ from };
    seen[static_cast<size_t>(from)] = 1;
    while (!queue.empty()) {
        const int u = queue.front();
        queue.pop_front();
        if (u == m.end) return true;
        for (const Way& w : m.ways) {
            int q = -1;
            if (w.a == u) q = w.b;
            else if (w.b == u && !w.oneWay) q = w.a;
            if (q >= 0 && q < m.places && !seen[static_cast<size_t>(q)]) {
                seen[static_cast<size_t>(q)] = 1;
                queue.push_back(q);
            }
        }
    }
    return false;
}

} // namespace

std::string SoftLock::text() const {
    std::string out = "The shortest way to get stuck:\n" + trace + cause + "\n";
    if (!fixes.empty()) {
        out += "To fix it:\n";
        for (const std::string& f : fixes) out += "  - " + f + "\n";
    }
    return out;
}

std::vector<SoftLock> softLocks(const Map& map, const Book& book, const Analysis& a, size_t most) {
    std::vector<SoftLock> out;
    if (!a.complete || a.canFinish.size() != a.states.size() || a.parent.size() != a.states.size() || map.end < 0) return out;
    Searcher searcher(map, book, a.loadout);
    std::vector<std::pair<int, int>> seenMoves; // (kind, way) of the last move: one trace for each
    for (size_t i = 0; i < a.states.size() && out.size() < most; ++i) {
        if (a.canFinish[i]) continue;
        const int parentIndex = a.parent[i];
        if (parentIndex < 0 || !a.canFinish[static_cast<size_t>(parentIndex)]) continue; // the move that did it, not the ones after
        const Analysis::Step& last = a.via[i];
        const std::pair<int, int> move{ static_cast<int>(last.kind), last.way };
        if (std::find(seenMoves.begin(), seenMoves.end(), move) != seenMoves.end()) continue;
        seenMoves.push_back(move);

        SoftLock lock;
        lock.state = static_cast<int>(i);
        std::vector<int> chain;
        for (int k = static_cast<int>(i); a.parent[static_cast<size_t>(k)] >= 0; k = a.parent[static_cast<size_t>(k)]) chain.push_back(k);
        std::reverse(chain.begin(), chain.end());
        int number = 0;
        for (int k : chain) {
            const Analysis::Step& st = a.via[static_cast<size_t>(k)];
            const int from = a.states[static_cast<size_t>(a.parent[static_cast<size_t>(k)])].place;
            lock.steps.push_back(st);
            std::string line;
            if (st.kind == Analysis::StepKind::Open) {
                const Way& w = map.ways[static_cast<size_t>(st.way)];
                line = "Use " + (a.usedUpItem.empty() ? std::string("an item") : "a " + a.usedUpItem) + " on " + wayText(map, w);
            } else if (st.way < 0) {
                line = "Dig from " + map.placeName(from) + " to " + map.placeName(st.place);
            } else {
                const Way& w = map.ways[static_cast<size_t>(st.way)];
                line = "Walk from " + map.placeName(from) + " to " + map.placeName(st.place);
                if (w.lock > 0 || !w.needs.empty()) line += " through " + wayText(map, w);
                if (w.oneWay) line += " (a one-way way: you can't come back through it)";
            }
            if (st.picked) line += ", and pick up " + thingsText(map, st.picked);
            lock.trace += "  " + std::to_string(++number) + ". " + line + ".\n";
        }

        // Where you can still get to from there, and what keeps you from the end.
        const Analysis region = search(map, book, a.loadout, 200000, &a.states[i]);
        std::vector<uint8_t> inRegion(static_cast<size_t>(map.places), 0);
        int bombsLeft = 0;
        for (const Analysis::State& s : region.states) {
            if (s.place >= 0 && s.place < map.places) inRegion[static_cast<size_t>(s.place)] = 1;
            bombsLeft = std::max(bombsLeft, static_cast<int>(s.count));
        }
        std::vector<std::string> names;
        for (int p = 0; p < map.places; ++p)
            if (inRegion[static_cast<size_t>(p)]) names.push_back(map.placeName(p));
        const std::string where = listText(names);
        for (int p = 0; p < map.places; ++p)
            if (inRegion[static_cast<size_t>(p)]) lock.region.push_back(p);
        const std::string item = a.usedUpItem.empty() ? "item" : a.usedUpItem;

        std::vector<std::string> blocked, fixKey, fixItem, fixBomb, fixBack;
        for (size_t wi = 0; wi < map.ways.size(); ++wi) {
            const Way& w = map.ways[wi];
            const bool aIn = w.a >= 0 && w.a < map.places && inRegion[static_cast<size_t>(w.a)];
            const bool bIn = w.b >= 0 && w.b < map.places && inRegion[static_cast<size_t>(w.b)];
            if (aIn == bIn) continue;
            if (w.oneWay && bIn) { // a way that led in and does not lead back
                const bool thisOne = last.way == static_cast<int>(wi);
                const std::string back = "Make " + wayText(map, w) + " work both ways, or add a way from " + where + " back to " + map.placeName(w.a) + ".";
                if (thisOne) fixBack.insert(fixBack.begin(), back);
                else fixBack.push_back(back);
                continue;
            }
            const int outside = aIn ? w.b : w.a;
            if (!leadsToEnd(map, outside)) continue;
            std::string needs;
            if (searcher.usedUpBit[wi] >= 0 || w.usesUp) {
                needs = "a " + item;
                lock.remedies.push_back({ "items", 0 });
                fixBomb.push_back("Put more " + item + "s where you can still get them, in " + where + " (a pickup, or a refill that gives them again each visit), so " +
                                  wayText(map, w) + " can still be opened, or give the way on a second route.");
            } else if (w.lock > 0) {
                needs = "a level " + std::to_string(w.lock) + " key";
                lock.remedies.push_back({ "key", w.lock });
                fixKey.push_back("Put a level " + std::to_string(w.lock) + " key in " + where + ", or take the lock off " + wayText(map, w) + ".");
            } else if (!w.needs.empty()) {
                needs = "the " + w.needs;
                fixItem.push_back("Put the " + w.needs + " in " + where + ", or let " + wayText(map, w) + " open without it.");
            } else {
                continue;
            }
            blocked.push_back(wayText(map, w) + " needs " + needs);
        }
        lock.cause = "From " + where + " (" + std::to_string(names.size()) + (names.size() == 1 ? " area" : " areas") + ") the way on to " + map.placeName(map.end) + " is shut";
        if (!blocked.empty()) {
            lock.cause += ": " + listText(blocked, 2);
            if (!a.usedUpItem.empty() && bombsLeft == 0 && !fixBomb.empty()) lock.cause += ", and you have no " + item + "s left and none lie here";
            else if (!fixKey.empty()) lock.cause += ", and that key is not in reach";
        } else if (!fixBack.empty()) {
            lock.cause += ": you can't get back the way you came";
        }
        lock.cause += '.';
        const bool bombMove = last.kind == Analysis::StepKind::Open;
        for (auto* group : bombMove ? std::vector<std::vector<std::string>*>{ &fixBomb, &fixBack, &fixKey, &fixItem }
                                    : std::vector<std::vector<std::string>*>{ &fixBack, &fixKey, &fixItem, &fixBomb })
            for (const std::string& f : *group) lock.fixes.push_back(f);
        out.push_back(std::move(lock));
    }
    return out;
}

std::string Report::text() const {
    std::string s = "rule book '" + book + "': " + (ok ? "ok" : "FAILED") + " (" + std::to_string(states) + " states)\n";
    for (const Finding& f : findings) s += std::string("  ") + (f.ok ? "ok    " : "FAIL  ") + f.rule + (f.ok ? "" : ": " + f.why) + "\n";
    return s;
}

std::string Report::firstFailure() const {
    for (const Finding& f : findings)
        if (!f.ok) return f.rule + ": " + f.why;
    return "";
}

void addRule(Rule rule) {
    std::lock_guard lock(registryMutex());
    std::string name = rule.name;
    ruleRegistry()[name] = std::move(rule);
}
const Rule* findRule(const std::string& name) {
    std::lock_guard lock(registryMutex());
    auto& r = ruleRegistry();
    auto it = r.find(name);
    return it == r.end() ? nullptr : &it->second;
}
std::vector<std::string> ruleNames() {
    std::lock_guard lock(registryMutex());
    std::vector<std::string> out;
    for (const auto& [name, rule] : ruleRegistry()) out.push_back(name);
    return out;
}
void addBook(Book book) {
    std::lock_guard lock(registryMutex());
    std::string name = book.name;
    bookRegistry()[name] = std::move(book);
}
const Book* findBook(const std::string& name) {
    std::lock_guard lock(registryMutex());
    auto& b = bookRegistry();
    auto it = b.find(name);
    return it == b.end() ? nullptr : &it->second;
}
std::vector<const Book*> books() {
    std::lock_guard lock(registryMutex());
    std::vector<const Book*> out;
    for (const auto& [name, book] : bookRegistry()) out.push_back(&book);
    return out;
}

Report check(const Map& map, const Book& book) {
    Report r;
    r.book = book.name;
    std::vector<std::string> full = book.outside;
    if (book.dig) full.push_back("dig");
    std::vector<std::string> alone;
    if (book.dig) alone.push_back("dig");
    r.full = analyse(map, book, full);
    Analysis aloneA = book.outside.empty() ? r.full : analyse(map, book, alone);
    r.states = r.full.states.size() + (book.outside.empty() ? 0 : aloneA.states.size());
    for (const std::string& name : book.rules) {
        Finding f;
        f.rule = name;
        const Rule* rule = findRule(name);
        if (!rule) {
            f.ok = false;
            f.why = "no rule called '" + name + "'";
        } else {
            rule->check(map, book, r.full, aloneA, f);
        }
        if (!f.ok) r.ok = false;
        r.findings.push_back(std::move(f));
    }
    return r;
}

// ---------------------------------------------------------------- glyph grids

namespace {

constexpr std::array<glm::ivec2, 4> kDirs{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };

struct Cells {
    int w = 0, h = 0;
    bool in(glm::ivec2 c) const { return c.x >= 0 && c.y >= 0 && c.x < w && c.y < h; }
    size_t id(glm::ivec2 c) const { return static_cast<size_t>(c.y) * static_cast<size_t>(w) + static_cast<size_t>(c.x); }
    glm::ivec2 cell(size_t i) const { return { static_cast<int>(i % static_cast<size_t>(w)), static_cast<int>(i / static_cast<size_t>(w)) }; }
};

// Breadth-first distances from `from` over cells `ok` lets through (-1 not reached).
template <class Ok>
std::vector<int> distances(const Cells& g, const std::vector<glm::ivec2>& from, Ok ok, std::vector<int>* parent = nullptr) {
    std::vector<int> d(static_cast<size_t>(g.w * g.h), -1);
    if (parent) parent->assign(d.size(), -1);
    std::deque<glm::ivec2> q;
    for (glm::ivec2 c : from)
        if (g.in(c) && d[g.id(c)] < 0) {
            d[g.id(c)] = 0;
            q.push_back(c);
        }
    while (!q.empty()) {
        const glm::ivec2 c = q.front();
        q.pop_front();
        for (glm::ivec2 dir : kDirs) {
            const glm::ivec2 n = c + dir;
            if (!g.in(n) || d[g.id(n)] >= 0 || !ok(n)) continue;
            d[g.id(n)] = d[g.id(c)] + 1;
            if (parent) (*parent)[g.id(n)] = static_cast<int>(g.id(c));
            q.push_back(n);
        }
    }
    return d;
}

bool isDoor(char g) { return g >= '1' && g <= '9'; }

} // namespace

char Grid::at(glm::ivec2 c) const {
    if (c.y < 0 || c.y >= height() || c.x < 0 || c.x >= static_cast<int>(rows[static_cast<size_t>(c.y)].size())) return glyphs.rock;
    return rows[static_cast<size_t>(c.y)][static_cast<size_t>(c.x)];
}
void Grid::set(glm::ivec2 c, char g) {
    if (c.y < 0 || c.y >= height() || c.x < 0 || c.x >= static_cast<int>(rows[static_cast<size_t>(c.y)].size())) return;
    rows[static_cast<size_t>(c.y)][static_cast<size_t>(c.x)] = g;
}
bool Grid::isGate(char g) const { return isDoor(g) || g == glyphs.cracked || g == glyphs.outside; }
bool Grid::walkable(char g) const { return g != glyphs.rock && !isGate(g); }

Map mapOf(const Grid& grid, const Book& /*book*/, std::vector<int>* cellPlace) {
    Map m;
    const Cells g{ grid.width(), grid.height() };
    std::vector<int> place(static_cast<size_t>(g.w * g.h), -1);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) {
            const glm::ivec2 c{ x, y };
            if (place[g.id(c)] >= 0 || !grid.walkable(grid.at(c))) continue;
            const int p = m.places++;
            m.names.push_back("area " + std::to_string(p) + " (cell " + std::to_string(x) + "," + std::to_string(y) + ")");
            std::deque<glm::ivec2> q{ c };
            place[g.id(c)] = p;
            while (!q.empty()) {
                const glm::ivec2 u = q.front();
                q.pop_front();
                for (glm::ivec2 d : kDirs) {
                    const glm::ivec2 v = u + d;
                    if (!g.in(v) || place[g.id(v)] >= 0 || !grid.walkable(grid.at(v))) continue;
                    place[g.id(v)] = p;
                    q.push_back(v);
                }
            }
        }
    int outsideIndex = 0;
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) {
            const glm::ivec2 c{ x, y };
            const char ch = grid.at(c);
            if (grid.isGate(ch)) {
                std::vector<int> sides;
                for (glm::ivec2 d : kDirs) {
                    const glm::ivec2 n = c + d;
                    if (g.in(n) && place[g.id(n)] >= 0 && std::find(sides.begin(), sides.end(), place[g.id(n)]) == sides.end()) sides.push_back(place[g.id(n)]);
                }
                std::sort(sides.begin(), sides.end());
                Way base;
                base.cell = static_cast<int>(g.id(c));
                if (isDoor(ch)) {
                    base.lock = ch - '0';
                    base.kind = "door";
                } else if (ch == grid.glyphs.cracked) {
                    base.needs = "bomb";
                    base.usesUp = true;
                    base.kind = "cracked-wall";
                } else {
                    base.needs = outsideIndex < static_cast<int>(grid.outsideItems.size()) ? grid.outsideItems[static_cast<size_t>(outsideIndex)] : "hookshot";
                    base.kind = "outside";
                    ++outsideIndex;
                }
                for (size_t i = 0; i < sides.size(); ++i)
                    for (size_t j = i + 1; j < sides.size(); ++j) {
                        Way w = base;
                        w.a = sides[i];
                        w.b = sides[j];
                        m.ways.push_back(w);
                    }
                continue;
            }
            const int p = place[g.id(c)];
            if (p < 0) continue;
            Thing t;
            t.place = p;
            t.cell = static_cast<int>(g.id(c));
            if (ch == grid.glyphs.key) {
                t.kind = ThingKind::Key;
                t.level = 1;
                for (const GridKey& k : grid.keys)
                    if (k.cell == c) t.level = k.level;
            } else if (ch == grid.glyphs.bomb) {
                t.kind = ThingKind::Pickup;
                t.item = "bomb";
                t.count = grid.bombsAPickup;
            } else if (ch == grid.glyphs.flower) {
                t.kind = ThingKind::Refill;
                t.item = "bomb";
            } else {
                continue;
            }
            m.things.push_back(t);
        }
    if (g.in(grid.start)) m.start = place[g.id(grid.start)];
    if (g.in(grid.end)) m.end = place[g.id(grid.end)];
    m.exit = m.start;
    if (m.start >= 0) m.names[static_cast<size_t>(m.start)] += " the entrance";
    if (m.end >= 0 && m.end != m.start) m.names[static_cast<size_t>(m.end)] += " the end";
    if (cellPlace) *cellPlace = std::move(place);
    return m;
}

std::vector<glm::ivec2> route(const Grid& grid, const Map& map, const Analysis& analysis) {
    std::vector<glm::ivec2> out;
    if (analysis.solution.empty() || grid.start.x < 0) return out;
    const Cells g{ grid.width(), grid.height() };
    std::vector<int> keys;
    std::vector<uint8_t> opened(static_cast<size_t>(g.w * g.h), 0);
    const bool dig = has(analysis.loadout, "dig");
    int outsideIndex = 0;
    std::vector<int> outsideOrder(static_cast<size_t>(g.w * g.h), -1);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x)
            if (grid.at({ x, y }) == grid.glyphs.outside) outsideOrder[g.id({ x, y })] = outsideIndex++;
    auto ok = [&](glm::ivec2 c) {
        const char ch = grid.at(c);
        if (grid.walkable(ch)) return true;
        if (isDoor(ch)) return std::find(keys.begin(), keys.end(), ch - '0') != keys.end();
        if (ch == grid.glyphs.cracked) return opened[g.id(c)] != 0;
        if (ch == grid.glyphs.outside) {
            const int i = outsideOrder[g.id(c)];
            const std::string item = i >= 0 && i < static_cast<int>(grid.outsideItems.size()) ? grid.outsideItems[static_cast<size_t>(i)] : "hookshot";
            return has(analysis.loadout, item);
        }
        return dig;
    };
    glm::ivec2 at = grid.start;
    out.push_back(at);
    auto walk = [&](glm::ivec2 target, bool stopBeside) {
        std::vector<int> parent;
        const std::vector<int> d = distances(g, { at }, [&](glm::ivec2 c) { return ok(c) || (stopBeside && c == target); }, &parent);
        if (d[g.id(target)] < 0) return;
        std::vector<glm::ivec2> path;
        for (int k = static_cast<int>(g.id(target)); k >= 0 && g.cell(static_cast<size_t>(k)) != at; k = parent[static_cast<size_t>(k)]) path.push_back(g.cell(static_cast<size_t>(k)));
        std::reverse(path.begin(), path.end());
        if (stopBeside && !path.empty()) path.pop_back();
        for (glm::ivec2 c : path) out.push_back(c);
        if (!path.empty()) at = path.back();
    };
    for (const Analysis::Step& step : analysis.solution) {
        if (step.kind == Analysis::StepKind::Open) {
            const Way& w = map.ways[static_cast<size_t>(step.way)];
            if (w.cell >= 0) {
                walk(g.cell(static_cast<size_t>(w.cell)), true);
                opened[static_cast<size_t>(w.cell)] = 1;
            }
            continue;
        }
        for (size_t t = 0; t < map.things.size() && t < 64; ++t) {
            if (!(step.picked >> t & 1u)) continue;
            const Thing& th = map.things[t];
            if (th.cell >= 0) walk(g.cell(static_cast<size_t>(th.cell)), false);
            if (th.kind == ThingKind::Key) keys.push_back(th.level);
        }
    }
    walk(grid.end, false);
    return out;
}

PlanResult checkGrid(const Grid& grid, const Book& book) {
    PlanResult r;
    r.map = mapOf(grid, book);
    r.report = check(r.map, book);
    r.route = route(grid, r.map, r.report.full);
    r.ok = r.report.ok;
    if (!r.ok) r.why = r.report.firstFailure();
    for (int y = 0; y < grid.height(); ++y)
        for (int x = 0; x < grid.width(); ++x) {
            const char c = grid.at({ x, y });
            if (isDoor(c)) ++r.keys;
            else if (c == grid.glyphs.cracked) ++r.cracked;
            else if (c == grid.glyphs.bomb) ++r.pickups;
            else if (c == grid.glyphs.flower) ++r.flowers;
            else if (c == grid.glyphs.crawl) ++r.crawls;
            else if (c == grid.glyphs.outside) ++r.outside;
        }
    return r;
}

void applyGridFix(Grid& grid, const GridFix& fix) {
    grid.set(fix.cell, fix.glyph);
    if (fix.glyph == grid.glyphs.key) grid.keys.push_back({ fix.cell, fix.level });
}

std::vector<GridFix> gridFixes(const Grid& grid, const Book& book, size_t most) {
    std::vector<GridFix> out;
    std::vector<int> cellPlace;
    const Map map = mapOf(grid, book, &cellPlace);
    const Report report = check(map, book);
    const std::vector<SoftLock> locks = softLocks(map, book, report.full, most);
    const GridGlyphs& gl = grid.glyphs;
    auto plain = [&](glm::ivec2 c) {
        const char ch = grid.at(c);
        return ch != gl.rock && ch != gl.key && ch != gl.bomb && ch != gl.flower && ch != gl.cracked && ch != gl.crawl &&
               ch != gl.outside && !isDoor(ch) && c != grid.start && c != grid.end && grid.walkable(ch);
    };
    for (const SoftLock& lock : locks) {
        for (const SoftLock::Remedy& rem : lock.remedies) {
            const bool key = rem.kind == "key";
            int tried = 0;
            bool done = false;
            for (int y = 0; y < grid.height() && !done && tried < 8; ++y)
                for (int x = 0; x < grid.width() && !done && tried < 8; ++x) {
                    const glm::ivec2 c{ x, y };
                    const size_t id = khy::toIndex(y * grid.width() + x);
                    if (id >= cellPlace.size() || cellPlace[id] < 0 || !plain(c)) continue;
                    if (std::find(lock.region.begin(), lock.region.end(), cellPlace[id]) == lock.region.end()) continue;
                    ++tried;
                    GridFix f;
                    f.cell = c;
                    f.glyph = key ? gl.key : gl.flower;
                    f.level = rem.level;
                    Grid copy = grid;
                    applyGridFix(copy, f);
                    if (!checkGrid(copy, book).ok) continue;
                    const std::string at = "(" + std::to_string(x) + ", " + std::to_string(y) + ")";
                    f.title = key ? "Put a level " + std::to_string(rem.level) + " key at " + at : "Put a bomb flower at " + at;
                    f.why = lock.cause;
                    out.push_back(std::move(f));
                    done = true;
                }
        }
    }
    return out;
}

namespace {
std::mutex& problemMutex() {
    static std::mutex m;
    return m;
}
std::vector<SoftLockProblem>& problemList() {
    static std::vector<SoftLockProblem> list;
    return list;
}
} // namespace

void reportSoftLocks(const std::string& source, const Grid& grid, const Book& book) {
    const Map map = mapOf(grid, book);
    const Report report = check(map, book);
    const std::vector<SoftLock> locks = softLocks(map, book, report.full, 1);
    const std::vector<GridFix> safe = gridFixes(grid, book, 3);
    std::lock_guard lock(problemMutex());
    static int nextId = 1;
    auto& list = problemList();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const SoftLockProblem& p) { return p.source == source; }), list.end());
    if (locks.empty()) return;
    SoftLockProblem p;
    p.id = nextId++;
    p.source = source;
    p.cause = locks[0].cause;
    p.trace = locks[0].trace;
    p.fixes = locks[0].fixes;
    p.safe = safe;
    p.grid = grid;
    p.book = book.name;
    list.push_back(std::move(p));
}

std::vector<SoftLockProblem> softLockProblems() {
    std::lock_guard lock(problemMutex());
    return problemList();
}

bool applySoftLockFix(int id, std::string* title) {
    std::lock_guard lock(problemMutex());
    for (SoftLockProblem& p : problemList()) {
        if (p.id != id || p.safe.empty() || p.fixed) continue;
        applyGridFix(p.grid, p.safe[0]);
        if (title) *title = p.safe[0].title;
        p.fixed = true;
        return true;
    }
    return false;
}

void clearSoftLockProblems() {
    std::lock_guard lock(problemMutex());
    problemList().clear();
}

namespace {

// One go at a plan; skip leaves out that many of the narrow places nearest the start (when a
// stage before a gate was too small for its key or flower).
PlanResult planOnce(Grid& grid, const Book& book, const PlanOptions& options, int skip) {
    PlanResult r;
    const Cells g{ grid.width(), grid.height() };
    auto fail = [&](std::string why) {
        r.ok = false;
        r.why = std::move(why);
        return r;
    };
    if (g.w == 0 || g.h == 0) return fail("an empty grid");
    if (!g.in(grid.start) || !grid.walkable(grid.at(grid.start))) return fail("the start is in rock (or off the grid)");
    if (!g.in(grid.end) || !grid.walkable(grid.at(grid.end))) return fail("the end is in rock (or off the grid)");
    auto open = [&](glm::ivec2 c) { return grid.walkable(grid.at(c)); };
    std::vector<int> parent;
    const std::vector<int> dist = distances(g, { grid.start }, open, &parent);
    if (dist[g.id(grid.end)] < 0) return fail("no way from the start to the end (it is sealed off)");

    int wantKeys = options.keys >= 0 ? options.keys : book.keys;
    int wantCracked = options.cracked >= 0 ? options.cracked : book.cracked;
    const int wantShortcuts = options.shortcuts >= 0 ? options.shortcuts : book.shortcuts;
    std::string fallback = options.fallback.empty() ? book.fallback : options.fallback;
    const bool outsideGate = !book.outside.empty();
    wantKeys = std::clamp(wantKeys, 0, 9);
    wantCracked = std::clamp(wantCracked, 0, 8);
    Rng rng(splitmix64(options.seed ^ 0x52554c45424f4f4bull), 195);
    auto isFree = [&](glm::ivec2 c) {
        return options.freeGlyphs.find(grid.at(c)) != std::string::npos && c != grid.start && c != grid.end;
    };

    // The shortest way from the start to the end, and the narrow places on it: a cell in a
    // corridor (open on two opposite sides only) without which the end can't be reached.
    std::vector<glm::ivec2> path;
    for (int k = static_cast<int>(g.id(grid.end)); k >= 0; k = parent[static_cast<size_t>(k)]) path.push_back(g.cell(static_cast<size_t>(k)));
    std::reverse(path.begin(), path.end());
    const int len = static_cast<int>(path.size());
    std::vector<int> candidates; // path indices
    for (int i = 2; i < len - 2; ++i) {
        const glm::ivec2 c = path[static_cast<size_t>(i)];
        if (!isFree(c)) continue;
        const bool ew = open(c + glm::ivec2(1, 0)) && open(c - glm::ivec2(1, 0)) && !open(c + glm::ivec2(0, 1)) && !open(c - glm::ivec2(0, 1));
        const bool ns = open(c + glm::ivec2(0, 1)) && open(c - glm::ivec2(0, 1)) && !open(c + glm::ivec2(1, 0)) && !open(c - glm::ivec2(1, 0));
        if (!ew && !ns) continue;
        const std::vector<int> d = distances(g, { grid.start }, [&](glm::ivec2 n) { return n != c && open(n); });
        if (d[g.id(grid.end)] >= 0) continue; // a way round it
        candidates.push_back(i);
    }
    int gates = wantKeys + wantCracked + (outsideGate ? 1 : 0);
    // Too few: a pair of corridor cells that only together cut the start from the end (a loop
    // round a lock) takes two doors of the same level. Only for keys: one bomb opens one wall.
    std::map<int, glm::ivec2> partner; // path index -> the second door's cell
    if (static_cast<int>(candidates.size()) - skip < gates && wantKeys > 0) {
        auto doorlike = [&](glm::ivec2 c) {
            if (!isFree(c)) return false;
            const bool ew = open(c + glm::ivec2(1, 0)) && open(c - glm::ivec2(1, 0)) && !open(c + glm::ivec2(0, 1)) && !open(c - glm::ivec2(0, 1));
            const bool ns = open(c + glm::ivec2(0, 1)) && open(c - glm::ivec2(0, 1)) && !open(c + glm::ivec2(1, 0)) && !open(c - glm::ivec2(1, 0));
            return ew || ns;
        };
        std::vector<glm::ivec2> others;
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x)
                if (doorlike({ x, y }) && dist[g.id({ x, y })] >= 0) others.push_back({ x, y });
        std::vector<uint8_t> onWay(static_cast<size_t>(g.w * g.h), 0);
        for (glm::ivec2 c : path) onWay[g.id(c)] = 1;
        for (int i = 2; i < len - 2; ++i) {
            const glm::ivec2 c = path[static_cast<size_t>(i)];
            if (!doorlike(c) || std::find(candidates.begin(), candidates.end(), i) != candidates.end()) continue;
            for (glm::ivec2 v : others) {
                if (onWay[g.id(v)] || std::abs(v.x - c.x) + std::abs(v.y - c.y) < 3) continue;
                if (std::any_of(partner.begin(), partner.end(), [&](const auto& kv) { return kv.second == v; })) continue;
                const std::vector<int> d = distances(g, { grid.start }, [&](glm::ivec2 n) { return n != c && n != v && open(n); });
                if (d[g.id(grid.end)] >= 0) continue;
                partner[i] = v;
                candidates.push_back(i);
                break;
            }
        }
        std::sort(candidates.begin(), candidates.end());
    }
    candidates.erase(candidates.begin(), candidates.begin() + std::min<std::ptrdiff_t>(skip, static_cast<std::ptrdiff_t>(candidates.size())));
    if (static_cast<int>(candidates.size()) < gates) {
        const int had = gates;
        // Fewer keys first (down to one), then the cracked walls, then the last key: a dungeon
        // keeps its bomb puzzle while it has room for a key as well.
        while (gates > static_cast<int>(candidates.size()) && wantKeys > 1) { --wantKeys; --gates; }
        while (gates > static_cast<int>(candidates.size()) && wantCracked > 0) { --wantCracked; --gates; }
        while (gates > static_cast<int>(candidates.size()) && wantKeys > 0) { --wantKeys; --gates; }
        if (gates > static_cast<int>(candidates.size())) gates = static_cast<int>(candidates.size());
        r.notes.push_back(std::to_string(candidates.size()) + " narrow places on the way for " + std::to_string(had) + " gates: " + std::to_string(wantKeys) + " keys, " + std::to_string(wantCracked) + " cracked walls");
    }
    if (outsideGate && gates == 0) return fail("no narrow place on the way for the outside item's gate");
    // Spread the gates along the way, at least 3 cells apart.
    std::vector<int> chosen;
    if (outsideGate) {
        // The outside item's gate takes the single narrow place nearest the end.
        for (auto it = candidates.rbegin(); it != candidates.rend(); ++it)
            if (partner.find(*it) == partner.end()) {
                chosen.push_back(*it);
                break;
            }
        if (chosen.empty()) return fail("no narrow place on the way for the outside item's gate");
    }
    for (int j = 1; j <= gates && static_cast<int>(chosen.size()) < gates; ++j) {
        const int target = j * len / (gates + 1);
        int best = -1;
        for (int c : candidates) {
            if (std::any_of(chosen.begin(), chosen.end(), [&](int o) { return std::abs(o - c) < 3; })) continue;
            if (best < 0 || std::abs(c - target) < std::abs(best - target)) best = c;
        }
        if (best >= 0) chosen.push_back(best);
    }
    std::sort(chosen.begin(), chosen.end());
    gates = static_cast<int>(chosen.size());
    // Which is which: the outside item's gate last (before the end), a cracked wall in the
    // middle of the run, locked doors in order (level 1 first) for the rest.
    std::vector<char> kind(static_cast<size_t>(gates), 'L');
    auto single = [&](int k) { return partner.find(chosen[static_cast<size_t>(k)]) == partner.end(); };
    if (outsideGate && gates > 0) {
        for (int k = gates - 1; k >= 0; --k)
            if (single(k)) {
                kind[static_cast<size_t>(k)] = 'O';
                break;
            }
    }
    int crackedLeft = std::min(wantCracked, gates - (outsideGate ? 1 : 0));
    for (int k = (gates - 1) / 2; crackedLeft > 0 && k < gates; ++k)
        if (kind[static_cast<size_t>(k)] == 'L' && single(k)) { kind[static_cast<size_t>(k)] = 'C'; --crackedLeft; }
    for (int k = (gates - 1) / 2 - 1; crackedLeft > 0 && k >= 0; --k)
        if (kind[static_cast<size_t>(k)] == 'L' && single(k)) { kind[static_cast<size_t>(k)] = 'C'; --crackedLeft; }
    int level = 0;
    std::vector<int> levelAt(static_cast<size_t>(gates), 0);
    for (int k = 0; k < gates; ++k) {
        const glm::ivec2 c = path[static_cast<size_t>(chosen[static_cast<size_t>(k)])];
        if (kind[static_cast<size_t>(k)] == 'L' && level < 9) {
            levelAt[static_cast<size_t>(k)] = ++level;
            grid.set(c, static_cast<char>('0' + level));
            if (auto it = partner.find(chosen[static_cast<size_t>(k)]); it != partner.end()) grid.set(it->second, static_cast<char>('0' + level));
            ++r.keys;
        } else if (kind[static_cast<size_t>(k)] == 'C') {
            grid.set(c, grid.glyphs.cracked);
            ++r.cracked;
        } else {
            grid.set(c, grid.glyphs.outside);
            ++r.outside;
        }
    }
    // Stages: how many gates stand between the start and each cell (0-1 breadth first).
    std::vector<int> stage(static_cast<size_t>(g.w * g.h), -1);
    {
        std::deque<glm::ivec2> q{ grid.start };
        stage[g.id(grid.start)] = 0;
        while (!q.empty()) {
            const glm::ivec2 u = q.front();
            q.pop_front();
            for (glm::ivec2 d : kDirs) {
                const glm::ivec2 v = u + d;
                if (!g.in(v)) continue;
                const char ch = grid.at(v);
                if (ch == grid.glyphs.rock) continue;
                const int cost = stage[g.id(u)] + (grid.isGate(ch) ? 1 : 0);
                if (stage[g.id(v)] >= 0 && stage[g.id(v)] <= cost) continue;
                stage[g.id(v)] = cost;
                if (grid.isGate(ch)) q.push_back(v);
                else q.push_front(v);
            }
        }
    }
    auto stageOf = [&](glm::ivec2 c) { return stage[g.id(c)]; };
    auto nearGate = [&](glm::ivec2 c) {
        for (glm::ivec2 d : kDirs)
            if (grid.isGate(grid.at(c + d))) return true;
        return false;
    };
    // How far each cell is from the main way (keys reward a walk off it).
    std::vector<glm::ivec2> onPath(path.begin(), path.end());
    const std::vector<int> offPath = distances(g, onPath, [&](glm::ivec2 c) { return grid.walkable(grid.at(c)); });
    auto pickCell = [&](int inStage, bool far, glm::ivec2 near) -> glm::ivec2 {
        glm::ivec2 best{ -1 };
        double bestScore = -1e9;
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const glm::ivec2 c{ x, y };
                if (!isFree(c) || stageOf(c) != inStage || nearGate(c) || offPath[g.id(c)] < 0) continue;
                const double jitter = double(rng.unit()) * 0.5;
                const double score = far ? offPath[g.id(c)] + jitter : -static_cast<double>(std::abs(c.x - near.x) + std::abs(c.y - near.y)) + (offPath[g.id(c)] > 0 ? 0.5 : 0.0) + jitter;
                if (score > bestScore) {
                    bestScore = score;
                    best = c;
                }
            }
        return best;
    };

    // Shortcut walls: a single rock cell between two open cells of the same stage that are a long
    // walk apart. Bombing one saves the walk; it is never needed (a place to waste a bomb).
    if (wantShortcuts > 0) {
        struct Cand {
            glm::ivec2 c;
            double score;
        };
        std::vector<Cand> cands;
        for (int y = 1; y + 1 < g.h; ++y)
            for (int x = 1; x + 1 < g.w; ++x) {
                const glm::ivec2 c{ x, y };
                if (grid.at(c) != grid.glyphs.rock) continue;
                for (int axis = 0; axis < 2; ++axis) {
                    const glm::ivec2 d = axis == 0 ? glm::ivec2(1, 0) : glm::ivec2(0, 1), side{ d.y, d.x };
                    const glm::ivec2 a = c - d, b = c + d;
                    if (!grid.walkable(grid.at(a)) || !grid.walkable(grid.at(b))) continue;
                    if (grid.at(c + side) != grid.glyphs.rock || grid.at(c - side) != grid.glyphs.rock) continue;
                    if (stageOf(a) < 0 || stageOf(a) != stageOf(b)) continue;
                    const int saved = std::abs(dist[g.id(a)] - dist[g.id(b)]);
                    if (dist[g.id(a)] < 0 || dist[g.id(b)] < 0 || saved < options.minShortcutWalk) continue;
                    cands.push_back({ c, saved + double(rng.unit()) * 4.0 });
                }
            }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
        for (const Cand& cand : cands) {
            if (r.shortcuts >= wantShortcuts) break;
            bool clear = true;
            for (int dy = -2; dy <= 2 && clear; ++dy)
                for (int dx = -2; dx <= 2 && clear; ++dx)
                    if (grid.isGate(grid.at(cand.c + glm::ivec2(dx, dy)))) clear = false;
            if (!clear) continue;
            grid.set(cand.c, grid.glyphs.cracked);
            stage[g.id(cand.c)] = stageOf(cand.c + glm::ivec2(1, 0)) >= 0 ? stageOf(cand.c + glm::ivec2(1, 0)) : stageOf(cand.c + glm::ivec2(0, 1));
            ++r.shortcuts;
        }
    }

    // Keys: the key of each door lies in the stage before it, as far off the main way as it gets.
    for (int k = 0; k < gates; ++k) {
        if (levelAt[static_cast<size_t>(k)] == 0) continue;
        // The stage right before its door; when that has no free cell, an earlier one (reached
        // before the door all the same).
        glm::ivec2 c{ -1 };
        for (int st = k; st >= 0 && c.x < 0; --st) c = pickCell(st, true, {});
        if (c.x < 0) return fail("no free cell for the level " + std::to_string(levelAt[static_cast<size_t>(k)]) + " key");
        grid.set(c, grid.glyphs.key);
        grid.keys.push_back({ c, levelAt[static_cast<size_t>(k)] });
    }
    // Bombs for the cracked walls on the way, with the book's fallback, so a bomb thrown at the
    // wrong wall never strands the player.
    bool anyBombs = false;
    for (int k = 0; k < gates; ++k) {
        if (kind[static_cast<size_t>(k)] != 'C') continue;
        const glm::ivec2 wall = path[static_cast<size_t>(chosen[static_cast<size_t>(k)])];
        bool done = false;
        if (fallback == "crawl") {
            // A rock cell between this stage and the next: a crawl hole round the wall.
            for (int y = 1; y + 1 < g.h && !done; ++y)
                for (int x = 1; x + 1 < g.w && !done; ++x) {
                    const glm::ivec2 c{ x, y };
                    if (grid.at(c) != grid.glyphs.rock) continue;
                    for (int axis = 0; axis < 2 && !done; ++axis) {
                        const glm::ivec2 d = axis == 0 ? glm::ivec2(1, 0) : glm::ivec2(0, 1);
                        const glm::ivec2 a = c - d, b = c + d;
                        if (!grid.walkable(grid.at(a)) || !grid.walkable(grid.at(b))) continue;
                        const int sa = stageOf(a), sb = stageOf(b);
                        if (std::min(sa, sb) != k || std::max(sa, sb) != k + 1) continue;
                        grid.set(c, grid.glyphs.crawl);
                        ++r.crawls;
                        done = true;
                    }
                }
            if (!done) r.notes.push_back("no thin wall for a crawl hole round the cracked wall: a bomb flower instead");
        }
        if (!done && fallback == "spares") {
            // Enough bombs for every cracked wall you can reach before this one, and one more.
            int walls = 0;
            for (int y = 0; y < g.h; ++y)
                for (int x = 0; x < g.w; ++x)
                    if (grid.at({ x, y }) == grid.glyphs.cracked && stageOf({ x, y }) <= k + 1) ++walls;
            const int need = walls + 1;
            int placed = 0;
            for (int s = k; s >= 0 && placed * grid.bombsAPickup < need; --s) {
                while (placed * grid.bombsAPickup < need) {
                    const glm::ivec2 c = pickCell(s, true, {});
                    if (c.x < 0) break;
                    grid.set(c, grid.glyphs.bomb);
                    ++placed;
                    ++r.pickups;
                }
            }
            done = placed * grid.bombsAPickup >= need;
            if (!done) r.notes.push_back("no room for spare bombs: a bomb flower instead");
        }
        if (!done) {
            glm::ivec2 c{ -1 };
            for (int st = k; st >= 0 && c.x < 0; --st) c = pickCell(st, false, wall);
            if (c.x < 0) return fail("no free cell for the bomb flower before the cracked wall");
            grid.set(c, grid.glyphs.flower);
            ++r.flowers;
        }
        // The first bombs lie a little off the way, so you find them before the wall.
        const glm::ivec2 first = pickCell(k, true, {});
        if (first.x >= 0) {
            grid.set(first, grid.glyphs.bomb);
            ++r.pickups;
        }
        anyBombs = true;
    }
    if (r.shortcuts > 0 && !anyBombs) {
        // Shortcut walls with no bombs anywhere would be scenery: a few bombs near the start.
        const glm::ivec2 c = pickCell(0, true, {});
        if (c.x >= 0) {
            grid.set(c, grid.glyphs.bomb);
            ++r.pickups;
        }
    }
    PlanResult checked = checkGrid(grid, book);
    checked.notes = std::move(r.notes);
    checked.keys = r.keys;
    checked.cracked = r.cracked;
    checked.shortcuts = r.shortcuts;
    checked.pickups = r.pickups;
    checked.flowers = r.flowers;
    checked.crawls = r.crawls;
    checked.outside = r.outside;
    return checked;
}

} // namespace

PlanResult plan(Grid& grid, const Book& book, const PlanOptions& options) {
    const Grid original = grid;
    PlanResult r;
    for (int skip = 0; skip < 12; ++skip) {
        grid = original;
        r = planOnce(grid, book, options, skip);
        if (r.ok || r.why.rfind("no free cell", 0) != 0) break;
        r.notes.push_back("the stage before the first gate had no room: gates moved further in");
    }
    return r;
}

} // namespace khy::rulebook
