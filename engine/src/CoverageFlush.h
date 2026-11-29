#pragma once
namespace khy {
// In a coverage build (clang -fprofile-instr-generate) a program that is stopped from outside (SIGTERM, SIGINT, as a
// test runner does when a run takes too long) writes its counters first, so the work it did still counts. In any other
// build the profile runtime is not linked and this does nothing.
void installCoverageFlush();
} // namespace khy
