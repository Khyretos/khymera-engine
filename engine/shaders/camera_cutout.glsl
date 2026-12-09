#ifndef KHY_CAMERA_CUTOUT_GLSL
#define KHY_CAMERA_CUTOUT_GLSL
// The camera's see-through (Kees 2026-11-25 23:21: the camera never moves on its own, "make the wall invisible or
// draw a circle around the player"; 2026-11-26: "restore 80% of the visibility", and only what is between the
// camera and the player, never anything else). Off unless a game turns it on (khy::CameraRig::Settings::seeThrough,
// Lua player.seeThrough): lighting.cutout.w is then 0 and nothing is cut.
//
// Hidden: what is on one of the see-through's layers (khy::Lighting::seeThroughLayers; the draw says so:
// model_main.glsl, cube.frag, glow.frag) and nearer the camera than the player along the view, from the player's shins
// up. Inside a circle round the player on the screen that covers lighting.cutoutView.x of the screen (at least
// lighting.cutout.w m wide at the player) it is gone; outside it, it is lighting.cutoutView.y see-through (0.5: the
// wall in the way looks half see-through, Kees 2026-11-26 12:24). Every edge fades: the circle's rim, the depth (from
// 0.6 m to 0.2 m in front of the player's middle) and the shins (over 0.3 m). This is the usual third-person occluder fade
// (hide what lies between the camera and the character, in a screen circle round it: e.g. forums.unrealengine.com/t/
// properly-hide-parts-of-objects-between-camera-and-character/501612), written here from that idea. The wall left at
// the screen's edges says the camera is in a wall. Never cut: anything on no see-through layer, anything at or behind
// the player, the ground under the camera, and characters or what they hold.
//
// Smooth, not dithered (Kees 2026-11-26 13:01: "Don't use dithering or pixelation"; 14:11: no squares, a true alpha
// blend). Script bodies and breakable pieces (cube.frag, glow.frag): the opaque pass leaves out every pixel with cover
// under kCutoutOpaque, and see_through_fade.frag draws those again after everything opaque, alpha-blended at their
// cover (DynamicMeshRenderer::drawSeeThroughFade, from ScriptModule::renderTranslucent): real transparency, with or
// without MSAA or an upscaler. Model copies (model_main.glsl, the depth prepass) still use a share of each pixel's
// samples (cameraCutoutSamples: smooth with MSAA, the screen-door pattern of Mulder, Groen and van Wijk, "Pixel masks
// for screen-door transparency", IEEE Visualization 1998, https://ir.cwi.nl/pub/4637, without).
//
// The camera fade (lighting.cutoutView.w = 1, Lighting::seeThroughBlend; Kees 2026-12-06 "no ... little square
// thingy"): model copies are never cut here at all; ModelModule blends a copy in the way whole (model_fade.frag).
bool cameraFadeOn() { return lighting.cutoutView.w > 0.5; }
//
// Opaque pass:  if (mayHide && cameraCutoutCover(fragPosWorld) < kCutoutOpaque) discard;
// Model copies: int keep = cameraCutoutSamples(cameraCutoutCover(p), kSamples, gl_SampleMaskIn[0]); (0: discard)
// A surface with less cover than this is left out of the opaque pass and blended in see_through_fade.frag instead.
const float kCutoutOpaque = 0.999;

float cutoutDither() {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    ivec2 p = ivec2(gl_FragCoord.xy);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

// How much of a surface the see-through may hide stays at `worldPos`: 1 all of it, 0 none. `whole`: past the player and
// under the shins too (a storey above the player that the game fades as a whole: player.cameraFadeGroups).
float cameraCutoutCoverAt(vec3 worldPos, bool whole) {
    vec4 c = lighting.cutout;
    if (c.w <= 0.0) return 1.0;
    float shins = whole ? 1.0 : smoothstep(c.y - 0.85, c.y - 0.55, worldPos.y); // 0 under the shins (the ground under the camera stays)
    if (shins <= 0.0) return 1.0;
    vec4 here = lighting.viewProj * vec4(worldPos, 1.0);
    vec4 player = lighting.viewProj * vec4(c.xyz, 1.0);
    // clip w is the depth along the view: only what is between the camera and the player
    if (player.w <= 0.5 || here.w <= 1e-4) return 1.0;
    float between = whole ? 1.0 : 1.0 - smoothstep(player.w - 0.6, player.w - 0.2, here.w); // all of it from 0.6 m in front of you
    if (between <= 0.0) return 1.0;
    // The projection's x and y scales (1 / the tangent of half the view each way) are the lengths of viewProj's
    // first two rows (the view is a rotation). In those tangents the screen is 4 / (sx * sy) in area.
    float sx = max(length(vec3(lighting.viewProj[0][0], lighting.viewProj[1][0], lighting.viewProj[2][0])), 1e-4);
    float sy = max(length(vec3(lighting.viewProj[0][1], lighting.viewProj[1][1], lighting.viewProj[2][1])), 1e-4);
    vec2 d = (here.xy / here.w - player.xy / player.w) / vec2(sx, sy);
    float r = max(sqrt(max(lighting.cutoutView.x, 0.0) * 4.0 / (sx * sy) / 3.14159265), c.w / player.w);
    float u = length(d) / max(r, 1e-4); // 1 at the circle's rim; it fades from 0.85 to 1.15
    // inside: Lighting::CameraCutout::inner (1 = gone; the camera fade leaves a little of it, Kees 2026-12-06)
    // The camera fade's rim (cutoutView.w = 1 + it; Lighting::CameraCutout::edge): the middle's amount eased to it.
    float middle = clamp(lighting.cutoutView.z, 0.0, 1.0);
    float rim = lighting.cutoutView.w > 0.5 ? clamp(lighting.cutoutView.w - 1.0, 0.0, 1.0) : middle;
    float inside = mix(middle, rim, smoothstep(0.0, 0.85, u));
    float gone = mix(inside, clamp(lighting.cutoutView.y, 0.0, 1.0), smoothstep(0.85, 1.15, u)); // how see-through
    return 1.0 - gone * between * shins;
}
float cameraCutoutCover(vec3 worldPos) { return cameraCutoutCoverAt(worldPos, false); }

// A script body's shares of the camera fade (G433c, khy::ScriptModule Body::fade and fadeWhole; khy::camera_fade::shareUv):
// its vertices carry uv.y = -(1000 + share + 2 k) while it eases in or out. share (0: drawn solid .. 1: as faded as
// cameraCutoutCover says) is what lies between the camera and the player; k / kFadeWholeSteps the same for all of it
// (cameraCutoutCoverAt whole: PC n134, a storey above the walker stood solid past the walker's depth, a hard dark band
// across the screen). Any other uv: all of the usual fade, none whole.
const float kFadeWholeSteps = 64.0;
// Far below any texture's uv (khy/CameraFadeEase.h kShareUvBase): at -1 a textured wall's own uv read as a share.
const float kFadeUvBase = 1000.0;
float cameraFadeShare(vec2 uv) {
    if (uv.y >= 0.5 - kFadeUvBase) return 1.0;
    float t = -uv.y - kFadeUvBase;
    return clamp(t - 2.0 * floor(t * 0.5), 0.0, 1.0);
}
float cameraFadeWhole(vec2 uv) { return uv.y < 0.5 - kFadeUvBase ? clamp(floor((-uv.y - kFadeUvBase) * 0.5) / kFadeWholeSteps, 0.0, 1.0) : 0.0; }
// A script body's cover with both shares (cube.frag, glow.frag, see_through_fade.frag): the less of the two.
float cameraFadeCover(vec3 worldPos, vec2 uv) {
    float cover = mix(1.0, cameraCutoutCover(worldPos), cameraFadeShare(uv));
    float whole = cameraFadeWhole(uv);
    return whole > 0.0 ? min(cover, mix(1.0, cameraCutoutCoverAt(worldPos, true), whole)) : cover;
}

// The samples of this pixel a surface `cover` there keeps (0: none, discard it): `cover` of them, turned by pixel so
// two such walls one behind the other do not take the same ones. With one sample: the screen-door pattern.
int cameraCutoutSamples(float cover, int samples, int maskIn) {
    if (cover >= 1.0) return maskIn;
    samples = clamp(samples, 1, 16);
    if (samples == 1) return cutoutDither() < cover ? maskIn : 0;
    int covered = int(floor(cover * float(samples) + 0.5));
    if (covered <= 0) return 0;
    uint fullMask = (1u << uint(samples)) - 1u;
    uint mask = (1u << uint(covered)) - 1u;
    uint turn = uint((int(gl_FragCoord.x) + int(gl_FragCoord.y) * 3) & (samples - 1));
    mask = ((mask << turn) | (mask >> (uint(samples) - turn))) & fullMask;
    return int(mask) & maskIn;
}

// Without sample masks (the GL tier): true where the surface is left out, in the screen-door pattern.
bool cameraCutout(vec3 worldPos) { return cutoutDither() >= cameraCutoutCover(worldPos); }
#endif
