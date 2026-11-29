#pragma once
// fastener.* for scripts (kke/Fasteners.h): nails, screws, bolts, straps and glue holding breakable pieces.
//
//   local nail = fastener.add({ kind = "nail", pos = plankFace, axis = -plankNormal })
//   for _, id in ipairs(fastener.near(hand, 0.1)) do fastener.pull(id, 0.25) end   -- a claw hammer's tug
//   function FastenerLetGo(id, f) audio.play("clink", f.pos) end
namespace kke {

class ScriptVM;
class Fasteners;

// Registers fastener.add, near, get, pull, release and remove on `fasteners`.
void bindFasteners(ScriptVM& vm, Fasteners& fasteners);

} // namespace kke
