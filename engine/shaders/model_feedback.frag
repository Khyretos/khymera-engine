#version 450
#extension GL_GOOGLE_include_directive : require
// model.frag with texture streaming's feedback (ENG-F61, khy::TextureStreamer): used
// when the GPU's fragment shaders can write buffers and streaming is on.
#define KHY_TEXTURE_FEEDBACK 1
#include "model_main.glsl"
