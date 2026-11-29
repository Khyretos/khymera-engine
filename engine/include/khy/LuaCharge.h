#pragma once
// Lua for khy::ChargedStrike (khy/ChargedStrike.h): an item's "charge" block as settings, and the state as a table.
// A game's player module registers player.charge with these, so Chaos Buddies and Kreative Destruction read the same
// numbers the same way (data/items.json "charge": {max_s, wind_back, sweet = {from, to}, sweet_over_s, sweet_bonus,
// force = {min, max}, force_curve, radius = {min, max}, tap_s}).

#include "khy/ChargedStrike.h"

struct lua_State;

namespace khy {

// Reads the table at `index` over `s` (fields left out keep their value). False when it is not a table, or a number
// is out of range (with `why`).
bool readChargeSettings(lua_State* L, int index, ChargeSettings& s, const char** why = nullptr);
// Pushes {charging, held, charge, sweet, windBack, released, tap, force, radius, damage}.
void pushChargeState(lua_State* L, const ChargeState& st);

} // namespace khy
