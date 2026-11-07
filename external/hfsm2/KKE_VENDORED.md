# HFSM2, vendored

`include/hfsm2/machine.hpp` and `LICENSE` are copied unchanged from
<https://github.com/andrew-gresyk/HFSM2> (version 2.12.1, commit
d286577be5771f740c67a8061d0b7f4ee302e4b7, 2026-06-27), MIT licence.

It is one header, so it lives here instead of being fetched (the same
reason as cgltf: one more Forgejo pull mirror for one file wasn't worth it).

What it is for: the compile-time hierarchical state machine for C++ code
whose machine never changes shape (docs/STATE_MACHINES.md "HFSM2"). The
engine's own `kke::fsm` (kke/StateMachine.h) is the main state machine:
it is built from data, so Lua, the node graph and the editor can make and
change machines while the game runs, which HFSM2 can't (its states are C++
types). `tests/test_state_machine_hfsm2.cpp` runs one machine through both
and checks they agree, and is the example of using it.

It is on the engine's public include path as `<hfsm2/machine.hpp>`, marked
SYSTEM, so its own code doesn't count against the zero-warnings rule; code
that uses it does.

To update: copy both files from a newer release, change the version and
commit above, and run `kke_tests --gtest_filter='*Hfsm2*'`.
