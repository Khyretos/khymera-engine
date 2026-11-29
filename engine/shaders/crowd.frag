#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (khy::BigCrowdModule): model.frag with the person's colour
// variant taken from a layer of one albedo array (fragLayer, crowd.vert).
#define KHY_CROWD 1
#include "model_main.glsl"
