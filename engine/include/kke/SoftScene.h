#pragma once

// Soft-body physics handles. The finite-element library (AMD FEMFX, src/backends/femfx/) is the only code that knows what
// is behind them: everything else passes them around. (Games use PhysicsModule's own calls; these two types only show up
// where the soft-body lab and the tools read the solver's pieces.)
namespace kke {

struct SoftScene; // one solver world
struct SoftMesh;  // one deformable piece in it
struct SoftBody;  // one rigid body in it (ragdoll parts, proxies)

} // namespace kke
