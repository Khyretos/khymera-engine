#pragma once

// KD's own C++ (CarryModule, CartModule) is built twice: into the game, and, in a hot-reload build, into the hot
// library kd_gameplay (src/hot/KdGameplay.cpp, docs/HOT_RELOAD.md) that a running game swaps in when it is rebuilt.
// In the library these classes live in starter::hot (KHY_KD_HOT_COPY): names the game's own copy does not have, so
// the library always runs its own, newer code instead of binding to the game's. The source says starter:: either way.
#if defined(KHY_KD_HOT_COPY)
#define KD_CODE_BEGIN inline namespace hot {
#define KD_CODE_END }
#else
#define KD_CODE_BEGIN
#define KD_CODE_END
#endif
