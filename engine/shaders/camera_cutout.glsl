#ifndef KKE_CAMERA_CUTOUT_GLSL
#define KKE_CAMERA_CUTOUT_GLSL
// The camera's see-through (Kees 2026-11-25 23:21: the camera never moves on its own, "make the wall invisible or
// draw a circle around the player"; 2026-11-26: "restore 80% of the visibility", and only what is between the
// camera and the player, never anything else). Off unless a game turns it on (kke::CameraRig::Settings::seeThrough,
// Lua player.seeThrough): lighting.cutout.w is then 0 and nothing is cut.
//
// Cut: what is on one of the see-through's layers (kke::Lighting::seeThroughLayers; the draw says so: model_main.glsl,
// cube.frag) and nearer the camera than the player, by more than 0.5 m along the
// view, from the player's shins up, inside a circle round the player on the screen that covers lighting.cutoutView.x
// of the screen (at least lighting.cutout.w m wide at the player); outside it, lighting.cutoutView.y of the rest of
// those pixels (0.5: the wall in the way looks half see-through). Its rim is dithered (a 4x4 Bayer pattern: screen-door
// transparency, Mulder, Groen and van Wijk, "Pixel masks for screen-door transparency", IEEE Visualization 1998,
// https://ir.cwi.nl/pub/4637). This is the usual third-person occluder fade (hide what lies between the camera and the
// character, in a screen circle round it: e.g. forums.unrealengine.com/t/properly-hide-parts-of-objects-between-camera-
// and-character/501612), written here from that idea. The wall left at the
// screen's edges says the camera is in a wall. Never cut: anything on no see-through layer, anything at or behind the
// player, the ground under the camera, and characters or what they hold.
//
// Fragment shaders only, after lighting_ubo.glsl: `if (cameraCutout(fragPosWorld)) discard;`.
float cutoutDither() {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    ivec2 p = ivec2(gl_FragCoord.xy);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

bool cameraCutout(vec3 worldPos) {
    vec4 c = lighting.cutout;
    if (c.w <= 0.0 || worldPos.y < c.y - 0.85) return false;
    vec4 here = lighting.viewProj * vec4(worldPos, 1.0);
    vec4 player = lighting.viewProj * vec4(c.xyz, 1.0);
    // clip w is the depth along the view: only what is between the camera and the player
    if (player.w <= 0.5 || here.w <= 1e-4 || here.w > player.w - 0.5) return false;
    // The projection's x and y scales (1 / the tangent of half the view each way) are the lengths of viewProj's
    // first two rows (the view is a rotation). In those tangents the screen is 4 / (sx * sy) in area.
    float sx = max(length(vec3(lighting.viewProj[0][0], lighting.viewProj[1][0], lighting.viewProj[2][0])), 1e-4);
    float sy = max(length(vec3(lighting.viewProj[0][1], lighting.viewProj[1][1], lighting.viewProj[2][1])), 1e-4);
    vec2 d = (here.xy / here.w - player.xy / player.w) / vec2(sx, sy);
    float r = max(sqrt(max(lighting.cutoutView.x, 0.0) * 4.0 / (sx * sy) / 3.14159265), c.w / player.w);
    float u = length(d) / max(r, 1e-4); // 1 at the circle's rim; dithered from 0.9 to 1.1 (the share on the whole)
    if (u < 0.9) return true;
    // Outside the circle the rest of the wall in the way is lighting.cutoutView.y see-through (Kees 2026-11-26 12:24:
    // "the rest that is still visible to be 50% transparent"): that share of its pixels, in the same dither pattern.
    float clear = mix(1.0, clamp(lighting.cutoutView.y, 0.0, 1.0), clamp((u - 0.9) / 0.2, 0.0, 1.0));
    return cutoutDither() < clear;
}
#endif
