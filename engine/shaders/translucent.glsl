// Learned from, written anew (nothing copied): Schlick 1994, "An Inexpensive BRDF Model for Physically-based Rendering"
// (Computer Graphics Forum 13(3), Eurographics 1994): the Fresnel approximation.
// Shared by translucent_absorb.frag and translucent_light.frag (see
// khy::DynamicMeshRenderer::drawTranslucent). #include after
// pbr_common.glsl. Per vertex: color = tint (sRGB), uv.x = density,
// uv.y = milkiness.
//
// A cheap stand-in for a volume: the light path through the body is
// taken as `thickness / cos(view angle)` (thin face-on, thick at the
// silhouette, which is why real jelly looks darker and richer at its
// edges), and Beer-Lambert absorption turns the tint into how much of
// each colour gets through: transmittance = tint ^ (density * path).

const float kThickness = 1.0;

float translucentNdotV(vec3 N, vec3 V) { return clamp(dot(N, V), 0.12, 1.0); }

float translucentFresnel(float NdotV) {
    // Schlick, F0 = 0.04 (water, gelatin: n ~ 1.34)
    float m = 1.0 - NdotV;
    return 0.04 + 0.96 * m * m * m * m * m;
}

// Fraction of what's behind that reaches the eye, per colour.
vec3 translucentTransmittance(vec3 tintLinear, float density, float milkiness, float NdotV) {
    float path = kThickness / NdotV;
    vec3 t = pow(clamp(tintLinear, vec3(0.002), vec3(1.0)), vec3(max(density, 0.0) * path));
    return t * (1.0 - translucentFresnel(NdotV)) * (1.0 - 0.85 * clamp(milkiness, 0.0, 1.0));
}

// Thin panes (window glass, khy::DynamicMeshRenderer::drawGlass, task 156k):
// the push's metallic is negative. A pane is two faces a few millimetres
// apart, not a body: the path through it grows only as far as the ray
// refracted inside allows (1 / cos of the refracted angle, at most 1.34 for
// n = 1.5), nothing is scattered, and each face loses its Fresnel share.
// The volume above took 1 m / cos(view angle), so a pane seen at a glancing
// angle up close absorbed and scattered like an 8 m jelly: frosted, milky.
// The CPU copy is khy::thinPaneTransmittance (Refraction.h).
bool translucentThin(float metallic) { return metallic < 0.0; }

vec3 thinPaneTransmittance(vec3 tintLinear, float density, float NdotV) {
    float sin2 = 1.0 - NdotV * NdotV;
    float cosInside = sqrt(max(1.0 - sin2 / 2.25, 0.05));
    vec3 t = pow(clamp(tintLinear, vec3(0.002), vec3(1.0)), vec3(max(density, 0.0) / cosInside));
    float F = translucentFresnel(NdotV);
    return t * (1.0 - F) * (1.0 - F);
}
