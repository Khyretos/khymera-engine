// lod_keep.glsl: the keep range a model fragment tests its LOD dither against, with khy::lodKeepNoCutout's mark taken
// off (khy/LodChain.h). Shared by model_main.glsl and tests/test_lod_chain.cpp (compiled there as C++ over glm), so the
// test checks the very lines the shader runs. Plain GLSL that is also C++: float(3) for a float number (no suffixes), no swizzles but .x/.y.
//
// keep.y over 3 and under 7 carries the +4 of a copy the see-through never cuts (not on a see-through layer, a
// character, what one holds); 8 + opacity is a faded copy (model_main.glsl takes that apart itself); anything under 3
// is a copy on a see-through layer, its keep range as it is.
// The mark comes off by its value alone, cut or not: it once came off every copy the see-through did not cut, so with
// the camera fade on (nothing is cut) a copy on the layer went to (0, -2) and was never drawn (CB n115 PC).
vec2 lodKeepMarkOff(vec2 fragKeep) {
    return fragKeep.y > float(3) && fragKeep.y < float(7) ? vec2(fragKeep.x, fragKeep.y - float(4)) : fragKeep;
}
