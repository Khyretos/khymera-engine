#pragma once

// The Kontact benchmark: the contact theory's claims as plain processor numbers, the same on every machine. One core,
// no window and no graphics card: a pile of dented things, balls into a cup, a cloth sheet over a cup, jelly on a
// ring, each the usual way and ours. `physics_theory --bench` prints the lines and writes kontact-bench.txt; the
// demo's panel has a button that runs it in the game (a phone).

#include <functional>
#include <string>
#include <vector>

namespace khy_theory {

// Runs every test (seconds on a desktop, a few minutes on a phone) and gives the lines back; `say` hears each line
// as soon as it is known.
std::vector<std::string> runTheoryBench(const std::function<void(const std::string&)>& say = {});

// The raid (TheoryRaid.cpp): eight players in shirts and hair against 64 enemies in a hall with props and rubble, the
// usual way and ours, as ms a physics step. `physics_theory --raid` prints the lines and writes kontact-raid.txt.
std::vector<std::string> runRaidBench(const std::function<void(const std::string&)>& say = {});

} // namespace khy_theory
