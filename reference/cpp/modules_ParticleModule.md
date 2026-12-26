# khy/modules/ParticleModule.h

A GPU compute-driven particle system: particle state (position, velocity, life) lives entirely in a storage buffer on the GPU. Every frame, a compute shader integrates and respawns particles in place; a graphics pipeline then reads that same buffer to draw them as point sprites. The CPU never touches per-particle data — it only issues the dispatch, a barrier, and a draw call.

- `class ParticleModule : public Module`: This is the most complex module in the demo on purpose: it's the reference for "how do I get a compute shader talking to a graphics pipeline through a shared buffer" in this engine, which is the same pattern most non-trivial GPU-driven systems need (skinning, culling, destruction fragments, cloth, etc).
