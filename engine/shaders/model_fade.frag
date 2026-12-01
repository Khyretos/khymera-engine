#version 450
#extension GL_GOOGLE_include_directive : require
// A see-through model copy (ModelModule::setOpacity, models.opacity): the model shader with its colour blended over
// what is behind at the copy's opacity instead of a share of pixels or samples (G131, Kees: no dither pattern).
// ModelModule::renderTranslucent draws it after everything opaque: the copy's depth first, then this over it.
#define KHY_MODEL_FADE 1
#include "model_main.glsl"
