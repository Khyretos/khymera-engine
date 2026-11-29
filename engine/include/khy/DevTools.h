#pragma once

// Developer tools and shipping builds (docs/ANTI_CHEAT.md "Shipping builds").
//
// A game built with -DKHY_SHIPPING=ON compiles out what a player must not
// reach: the ImGui developer panels (F1), the Lua console, script hot
// reload, and the debug environment switches (virtual input devices,
// intro skipping, test scenes). Everything else behaves the same.
//
// Why compiled out rather than hidden behind a setting: a setting is a
// byte in a file or in memory, and flipping it is the first thing a cheat
// tool tries. Code that isn't in the binary can't be switched back on.
//
// Engine and game code ask `khy::dev::kEnabled` (a constant, so the
// compiler drops the disabled branch) and read debug switches through
// `khy::dev::env`, never std::getenv directly.

#ifndef KHY_DEV_TOOLS
#define KHY_DEV_TOOLS 1
#endif

namespace khy::dev {

inline constexpr bool kEnabled = KHY_DEV_TOOLS != 0;

// std::getenv for developer switches (KHY_SKIP_INTRO, KHY_VIRTUAL_INPUT,
// ...): the variable's value in developer builds, always nullptr in
// shipping builds. Settings a player may legitimately change (VRAM budget,
// thread counts) keep using std::getenv.
const char* env(const char* name);

// True when env(name) is set to something other than "" or "0".
bool flag(const char* name);

} // namespace khy::dev
