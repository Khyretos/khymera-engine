#version 450
#extension GL_GOOGLE_include_directive : require
// G895 hair cards (khy::HairRenderer, khy/HairCards.h): far from the camera, one textured ribbon along each simulated
// guide stands in for its hundreds of drawn hairs, so the cards still move as the hair does. Each card lies along
// the scalp (across = the guide's way x out of the head, as bakeHairCards laid the hairs into it), kept off the head,
// and reads the texture baked from the groom (hair_card.frag). No vertex buffer: the guides' points are the frame
// buffer the strands use (hair_common.glsl).
#include "lighting_ubo.glsl"
#define HAIR_SET 2
#include "hair_common.glsl"

// HairRenderer's CardPush.
layout(push_constant) uniform CardPush {
    vec4 card;  // x = width (m), y = segments per card, z = variants in the atlas, w = mip levels
    vec4 mixes; // x = cards (0 none .. 1 all their coverage), y = shell (0 cards .. 1 solid), z = coverage cut, w = guides
} cardPush;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragTangent;
layout(location = 2) out vec3 fragPosWorld;
layout(location = 3) out vec4 fragPosLightSpace;
layout(location = 4) out vec2 fragUv;      // in the atlas
layout(location = 5) out vec3 fragAcross;  // across the card, world
layout(location = 6) out float fragS;      // root 0 .. tip 1

void main() {
    int segs = max(int(cardPush.card.y + 0.5), 1);
    int perCard = segs * 6;
    int g = gl_VertexIndex / perCard;
    int r = gl_VertexIndex - g * perCard;
    int seg = r / 6;
    int c = r - seg * 6;
    // corners 0 1 2 / 1 3 2 of the quad (point, point + 1) x (left, right), as hairCorner
    int corner = c < 3 ? c : (c == 3 ? 1 : (c == 4 ? 3 : 2));
    int point = seg + (corner >> 1);
    float side = (corner & 1) == 0 ? -1.0 : 1.0;
    float s = float(point) / float(segs);
    float guideSegs = frame.counts.y - 2.0;
    float f = s * guideSegs;
    vec3 p = guidePoint(uint(g), f);
    vec3 d = guidePoint(uint(g), min(f + 0.25, guideSegs)) - guidePoint(uint(g), max(f - 0.25, 0.0));
    vec3 t = dot(d, d) > 1e-18 ? normalize(d) : vec3(0.0, -1.0, 0.0);
    bool onHead = frame.headSphere.w > 0.0;
    vec3 out_ = onHead ? p - frame.headSphere.xyz : lighting.cameraPos.xyz - p;
    vec3 a = across(t, out_);
    // The shell is the cards a little wider, so no gap shows between them far away.
    float halfWidth = 0.5 * cardPush.card.x * mix(1.0, 1.5, cardPush.mixes.y);
    vec3 world = p + a * (side * halfWidth);
    // Off the head: a card's edge on a curved scalp would dip into it.
    if (onHead) {
        float keep = frame.headSphere.w + max(frame.lift.x, 0.002) * smoothstep(0.0, 0.2, s);
        vec3 fromHead = world - frame.headSphere.xyz;
        float l = length(fromHead);
        if (l < keep && l > 1e-9) world = frame.headSphere.xyz + fromHead * (keep / l);
    }
    gl_Position = lighting.viewProj * vec4(world, 1.0);
    // Which baked card it shows: the guides spread over the variants.
    float variants = max(cardPush.card.z, 1.0);
    float v = mod(float(g) * 7.0 + 3.0, variants);
    fragUv = vec2((v + 0.5 + 0.5 * side) / variants, s);
    fragColor = mix(frame.rootColor.rgb, frame.tipColor.rgb, s);
    fragTangent = t;
    fragAcross = a;
    fragPosWorld = world;
    fragPosLightSpace = lighting.lightViewProj * vec4(world, 1.0);
    fragS = s;
}
