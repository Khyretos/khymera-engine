// Learned from (textbook): Bayer 1973, "An optimum method for two-level rendition of continuous-tone pictures"
// (IEEE International Conference on Communications): the 4x4 ordered-dither matrix of the soft rim.
#ifndef KKE_CAMERA_CUTOUT_GLSL
#define KKE_CAMERA_CUTOUT_GLSL
// The see-through circle round the player (Kees 2026-11-25 23:21: the camera never moves on its own; "make the
// wall invisible or draw a circle around the player to mask that to show the player"): a surface nearer the
// camera than the player is not drawn above the player's shins, nor inside the cone from the camera to a circle `radius` m round the player's middle,
// is not drawn; its last quarter out is dithered (a 4x4 Bayer pattern) so the edge is soft. Fragment shaders
// only, after lighting_ubo.glsl: `if (cameraCutout(fragPosWorld)) discard;`. kke::Lighting::cutouts fills it.
// Learned from: Bayer 1973, "An optimum method for two-level rendition of continuous-tone pictures" (IEEE ICC): the 4x4 ordered-dither matrix.
bool cameraCutout(vec3 worldPos) {
    vec4 c = lighting.cutout;
    if (c.w <= 0.0) return false;
    vec3 toPlayer = c.xyz - lighting.cameraPos.xyz;
    float dp = length(toPlayer);
    vec3 toHere = worldPos - lighting.cameraPos.xyz;
    float dh = length(toHere);
    // only what is in front of the player (with a margin for their own body and what they hold)
    if (dp < 1e-3 || dh > dp - 0.45) return false;
    // A wall, roof or heap between the camera and the player is not drawn at all from the player's shins up, so a
    // camera behind a wall sees the player and the room they are in, not a screen of brick (cloud frame
    // 2026-11-26: spawning inside the house, the house wall filled the view round a small circle). The ground
    // under the camera stays, and so does everything within 1.8 m of the player (sideways): their own body, lying
    // down or swinging, and what they hold (cloud frame: a knocked-down player was sliced).
    vec2 aside = worldPos.xz - c.xz;
    if (dot(toHere, toPlayer) / dp < dp - 0.45 && worldPos.y > c.y - 0.85 && dot(aside, aside) > 3.24) return true;
    float cosHere = dot(toHere, toPlayer) / max(dh * dp, 1e-6);
    float angle = acos(clamp(cosHere, -1.0, 1.0));
    float edge = atan(c.w / dp);
    float t = angle / max(edge, 1e-4); // 0 at the middle, 1 at the circle's rim
    if (t >= 1.0) return false;
    if (t < 0.75) return true;
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    ivec2 p = ivec2(gl_FragCoord.xy);
    float threshold = (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
    return threshold < (1.0 - t) / 0.25;
}
#endif
