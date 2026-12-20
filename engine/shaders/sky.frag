#version 450
#extension GL_GOOGLE_include_directive : require
// The sky behind the scene (khy::SkyRenderer): a gradient with a sun
// disc and halo, or an equirectangular HDR image. Over a gradient sky: the
// living night sky (twinkling stars, the Milky Way, meteors, the moon) and
// clouds that drift, change shape and take the sun's or the moon's light. Drawn at the far plane
// before anything else, then fogged like every lit surface (and tone
// mapped with them afterwards) so the horizon meets the ground's haze in
// the same colour.
layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform Sky { mat4 invViewProj; vec4 debug; } pc; // debug.x: KHY_SKY_DEBUG

#include "lighting_ubo.glsl"
#include "clouds_volume.glsl"

// This frame's volumetric clouds from the cloud pass (khy::CloudPass, engine/shaders/clouds.comp: marched at
// half resolution and blended over frames), when lighting.cloudImage.x = 1.
#ifndef KHY_GL_TIER // the GL tier has no cloud pass (KHY_CLOUDS_VOLUMETRIC is false there)
layout(set = 0, binding = 24) uniform sampler2D cloudImage;
#endif

layout(set = 1, binding = 0) uniform sampler2D skyImage;

// Lean sky (graphics.leanShading, kLite bit 4096, G533/G462): what is left out is the part of the sky a phone's player does not see
// at a glance: the Milky Way, shooting stars, and the cloud march inside this shader (the cloud pass' picture is used, or the flat layer).
const bool kLeanSky = (kLite & 4096) != 0;

vec3 imageSky(vec3 d) {
    // Turn the lookup by -yaw so the picture turns by +yaw (khy::Sky::yawDegrees,
    // khy::rotateYaw).
    float yaw = lighting.skyGround.a;
    float c = cos(yaw), s = -sin(yaw);
    vec3 r = vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
    // khy::equirectUv. One level, sampled at its own size: no mips, so
    // there's no seam where u wraps from 1 back to 0.
    vec2 uv = vec2(0.5 + atan(r.x, -r.z) / (2.0 * 3.14159265), acos(clamp(r.y, -1.0, 1.0)) / 3.14159265);
    return textureLod(skyImage, uv, 0.0).rgb * lighting.sunGlow.a;
}

// ENG-F82: the night sky, alive. A hash per cell of a grid over the sphere of
// directions puts at most one star in each; most cells stay empty. Three
// layers: a few bright stars, more middling ones, many faint ones. Each star
// has its own brightness (a long tail of faint ones, as magnitudes go), its own
// colour (hot blue-white to cool orange-red, by how common each kind is), and
// twinkles: the air bends its light, so it flickers a few times a second, more
// and with colour near the horizon, where the light crosses more air.
float starHash(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

// khy::starTwinkle (Sky.cpp mirrors it for tests): 1 = steady.
float starTwinkle(float twinkle, float t, float seed, float up) {
    if (twinkle <= 0.0) return 1.0;
    float air = 1.0 - clamp(up, 0.0, 1.0);
    float amount = twinkle * (0.18 + 0.55 * air * air);
    float f = (2.3 + 4.1 * seed) * 6.2831853;
    float w = sin(t * f + seed * 40.0) * 0.6 + sin(t * f * 1.73 + seed * 91.0) * 0.4;
    return max(0.0, 1.0 + amount * w);
}

// Star colours by spectral class, roughly as common as they look to the eye:
// B blue-white, A white, F yellow-white, G yellow (the sun), K orange, M red.
vec3 starTint(float t, float spread) {
    vec3 c = t < 0.08 ? vec3(0.62, 0.72, 1.0)
           : t < 0.28 ? vec3(0.80, 0.86, 1.0)
           : t < 0.53 ? vec3(1.0, 0.98, 0.94)
           : t < 0.73 ? vec3(1.0, 0.91, 0.76)
           : t < 0.90 ? vec3(1.0, 0.78, 0.55)
                      : vec3(1.0, 0.64, 0.45);
    return max(mix(vec3(1.0, 0.97, 0.93), c, spread * 0.9), vec3(0.0));
}

// The Milky Way: a soft band across the turned sky, brighter towards its core,
// with dark lanes of dust down the middle. `d` is in the stars' own frame.
const vec3 kGalaxyPole = vec3(0.36, 0.48, 0.80);
const vec3 kGalaxyCore = vec3(0.80, -0.06, -0.33);
float milkyWayBand(vec3 d) {
    float lat = dot(d, normalize(kGalaxyPole));
    return exp(-lat * lat / (2.0 * 0.13 * 0.13));
}
vec3 milkyWay(vec3 d) {
    float band = milkyWayBand(d);
    if (band < 0.01) return vec3(0.0);
    float lat = dot(d, normalize(kGalaxyPole));
    float core = pow(max(dot(d, normalize(kGalaxyCore)), 0.0), 3.0);
    float clumps = valueNoise3(d * 9.0) * 0.6 + valueNoise3(d * 23.0) * 0.4;
    float lanes = smoothstep(0.45, 0.8, valueNoise3(d * 6.0 + 4.0) * 0.7 + valueNoise3(d * 17.0) * 0.3) * exp(-lat * lat / (2.0 * 0.045 * 0.045));
    float glow = band * (0.35 + 0.65 * clumps) * (0.55 + 1.6 * core) * (1.0 - 0.75 * lanes);
    return mix(vec3(0.62, 0.70, 1.0), vec3(1.0, 0.88, 0.72), core) * glow * 0.07;
}

vec3 starfield(vec3 dir) {
    // Turn with the hour about a tilted pole (as the real sky turns about the pole star).
    float r = lighting.night.y;
    vec3 axis = normalize(vec3(0.0, 0.8, -0.6));
    vec3 d = dir * cos(r) + cross(axis, dir) * sin(r) + axis * dot(axis, dir) * (1.0 - cos(r));
    float t = lighting.cloudLife.w;
    float twinkle = lighting.skyLife.x, spread = clamp(lighting.skyLife.y, 0.0, 2.0), galaxy = lighting.skyLife.z;
    float air = 1.0 - clamp(dir.y, 0.0, 1.0);
    // Inside the Milky Way there are many more faint stars.
    float crowd = galaxy > 0.0 && !kLeanSky ? 1.0 + 2.5 * min(galaxy, 1.0) * milkyWayBand(d) : 1.0;
    // A star is a point: drawn as a soft dot about a pixel and a half across whatever the
    // screen and the field of view (so it neither vanishes nor turns into a blob), its
    // brightness alone telling bright from faint.
    float px = max(length(fwidth(dir)), 1e-5);
    vec3 c = vec3(0.0);
    for (int layer = 0; layer < (kLeanSky ? 2 : 3); ++layer) { // (lean: not the faintest, most numerous layer)
        float cells = layer == 0 ? 70.0 : layer == 1 ? 150.0 : 300.0;
        float chance = layer == 0 ? 0.012 : layer == 1 ? 0.03 : 0.05 * crowd;
        vec3 p = d * cells;
        vec3 cell = floor(p);
        float h = starHash(cell + float(layer) * 17.0);
        if (h >= chance) continue;
        vec3 at = normalize((cell + 0.5 + 0.3 * (vec3(starHash(cell + 1.3), starHash(cell + 2.7), starHash(cell + 4.1)) - 0.5)) / cells);
        float a = length(d - at); // the angle to the star (small)
        float r = px * (layer == 0 ? 0.95 : layer == 1 ? 0.7 : 0.55);
        float glow = exp(-a * a / (r * r));
        // The brightest have a faint halo, kept inside their own cell.
        if (layer == 0) glow += 0.06 * exp(-a * a / (9.0 * r * r)) * step(a, 0.2 / cells);
        if (glow < 0.004) continue;
        // A long tail of faint stars: each step down in brightness has more of them.
        float u = starHash(cell + 9.1);
        float bright = (layer == 0 ? 6.0 : layer == 1 ? 1.0 : 0.22) * exp2(-3.2 * spread * u * u) * (spread > 0.0 ? 1.0 : 0.6);
        float seed = starHash(cell + 7.7);
        // Low stars flicker in colour too: red, green and blue light bend a little differently,
        // so each colour's flicker lags the last by a few hundredths of a second.
        float lag = 0.035 * air * air;
        vec3 tw = vec3(starTwinkle(twinkle, t, seed, dir.y), starTwinkle(twinkle, t + lag, seed, dir.y), starTwinkle(twinkle, t + 2.0 * lag, seed, dir.y));
        c += starTint(starHash(cell + 5.5), spread) * bright * glow * tw;
    }
    if (galaxy > 0.0 && !kLeanSky) c += milkyWay(d) * min(galaxy, 2.0);
    return c;
}

// Shooting stars: now and then a streak across the sky, a second or less.
// The sky's time is cut into slots; a slot's hash decides whether it has one,
// where it starts, which way it goes and how long it lasts. About two a minute at 1.
vec3 meteors(vec3 dir, float rate, float px) {
    if (rate <= 0.0) return vec3(0.0);
    const float slot = 2.0;
    float t = lighting.cloudLife.w;
    vec3 c = vec3(0.0);
    for (int k = 0; k < 2; ++k) {
        float s = floor(t / slot) - float(k);
        vec3 seed = vec3(s, s * 0.37 + 11.0, 5.0);
        if (starHash(seed) >= 0.065 * min(rate, 15.0)) continue; // 15: a meteor shower, one every slot
        float dur = 0.45 + 0.5 * starHash(seed + 1.0);
        float age = (t - (s * slot + starHash(seed + 2.0) * (slot - 0.2))) / dur;
        if (age < 0.0 || age > 1.0) continue;
        float az = starHash(seed + 3.0) * 6.2831853, el = radians(30.0 + 45.0 * starHash(seed + 4.0));
        vec3 a = vec3(cos(el) * sin(az), sin(el), -cos(el) * cos(az));
        // Travel mostly downwards, as they fall into the air.
        vec3 side = normalize(cross(a, vec3(0.0, 1.0, 0.0)));
        vec3 down = cross(side, a);
        vec3 along = normalize(down * 0.8 + side * (starHash(seed + 5.0) * 2.0 - 1.0));
        vec3 n = normalize(cross(a, along));
        float len = radians(12.0 + 18.0 * starHash(seed + 6.0));
        float off = abs(dot(dir, n));
        float w = px * 0.7; // a line a pixel or so wide, whatever the screen
        if (off > w * 4.0) continue;
        float ang = atan(dot(dir, along), dot(dir, a)); // how far along its path this direction is
        float head = len * age, tail = max(head - len * 0.35, 0.0);
        if (ang < tail || ang > head + w) continue;
        float fade = sin(3.14159265 * age);
        float toward = (ang - tail) / max(head - tail, 1e-4);
        c += vec3(0.85, 1.0, 0.92) * 5.0 * fade * toward * toward * exp(-off * off / (w * w));
    }
    return c;
}

// The moon's disc, lit by its phase (0 new, 0.5 full), with soft grey seas.
vec3 moonDisc(vec3 dir, vec3 m, float cosRadius, float phase, float bright) {
    float cosA = dot(dir, m);
    if (cosA < cosRadius) return vec3(0.0);
    float radius = sqrt(max(1.0 - cosRadius * cosRadius, 1e-8));
    vec3 right = normalize(cross(m, abs(m.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
    vec3 up = cross(right, m);
    vec3 off = dir - m * cosA;
    vec2 uv = vec2(dot(off, right), dot(off, up)) / radius;
    float r2 = dot(uv, uv);
    if (r2 > 1.0) return vec3(0.0);
    vec3 n = vec3(uv, sqrt(1.0 - r2)); // the sphere's normal, z towards us
    float a = phase * 6.2831853;
    vec3 sunOnMoon = vec3(sin(a), 0.0, -cos(a));
    float lit = smoothstep(-0.04, 0.06, dot(n, sunOnMoon));
    float seas = 0.82 + 0.18 * starHash(floor(vec3(uv * 5.0, 1.0)));
    float edge = smoothstep(1.0, 0.9, r2); // soft limb
    return vec3(1.0, 0.97, 0.9) * bright * 6.0 * (lit * seas + 0.004) * edge; // 0.004: a faint earthshine on the dark part
}

// The cloud layer (ENG-F81, khy::WeatherLook; khy::cloudDensity; cloudNoise in
// lighting_ubo.glsl). Lit by lights[0], the sun by day and the moon by night,
// with the participating-media model of Wicked Engine's volumetric clouds
// (MIT, Turánszki János; shaders/volumetricCloud_renderCS.hlsl): a dual-lobe
// phase (bright towards the light, a little back-scatter), multiple scattering
// as octaves that lose less light each time, and the "beer-powder" darkening of
// thin edges. Here it runs on one layer, not a ray march: the light's path
// through the cloud is a few taps of the layer's noise towards the light.
// Over the gradient sky, and over a sky picture when the game asks (G398, sky.cloudsOverPicture: the moods' pictures
// are "Pure Sky", with no clouds of their own).
// hgPhase, dualLobePhase: clouds_volume.glsl.

// Where the view ray meets the layer (world x, z), and the cloud there: x = how much, y = how thick.
vec2 cloudAt(vec3 dir, out vec2 at, out float relief) {
    at = vec2(0.0);
    relief = 0.5;
    float cover = lighting.weather.z;
    if (cover <= 0.0 || dir.y <= 0.0) return vec2(0.0);
    at = lighting.cameraPos.xz + dir.xz / max(dir.y, 0.03) * lighting.cloudLayer.z;
    float n = cloudNoise(at, 5);
    relief = n;
    vec2 c = cloudCoverOf(n);
    c.x *= smoothstep(0.0, 0.08, dir.y); // far clouds melt into the haze
    return c;
}

// High wisps (cirrus), far above the layer: thin streaks along the wind on a
// fair or broken sky, none under overcast.
float cirrusAt(vec3 dir) {
    float cover = lighting.weather.z;
    float amount = smoothstep(0.03, 0.25, cover) * (1.0 - smoothstep(0.6, 0.95, cover));
    if (amount <= 0.0 || dir.y <= 0.0) return 0.0;
    vec2 at = lighting.cameraPos.xz + dir.xz / max(dir.y, 0.03) * 7000.0 + lighting.cloudLayer.xy * 1.8;
    vec2 w = lighting.cloudWind.xy;
    vec2 a = length(w) > 0.5 ? normalize(w) : normalize(vec2(1.0, 0.3));
    vec2 p = vec2(dot(at, a) / 9000.0, dot(at, vec2(-a.y, a.x)) / 1600.0); // long along the wind, thin across
    float n = valueNoise3(vec3(p, lighting.cloudLife.x * 0.5)) * 0.6 + valueNoise3(vec3(p * 2.7 + 3.0, lighting.cloudLife.x)) * 0.4;
    return smoothstep(0.6, 0.9, n) * amount * 0.22 * smoothstep(0.0, 0.15, dir.y);
}

vec3 cloudsOver(vec3 c, vec3 dir, vec2 cloud, vec2 at, float relief, float cirrus) {
    float density = cloud.x, thick = cloud.y, cover = lighting.weather.z;
    vec3 skyLight = skyGradient(vec3(0.0, 1.0, 0.0)) * 0.6 + lighting.skyHorizon.rgb * 0.4;
    float lum = dot(skyLight, vec3(0.2126, 0.7152, 0.0722));
    vec3 tint = mix(vec3(1.0), skyLight / max(lum, 1e-5), 0.3); // a little of the sky's colour (warm at sunset)
    vec3 l = sunDirection();
    float cosL = dot(dir, l);
    bool keyIsMoon = lighting.night.w < 0.0;
    vec3 key = lighting.lights[0].colorIntensity.rgb * max(lighting.lights[0].colorIntensity.a, 0.0);
    float above = smoothstep(-0.08, 0.05, l.y); // the light is up (below the horizon it lights only the undersides' rim)
    if (cirrus > 0.0) { // thin ice: lit right through, bright towards the light
        vec3 ice = tint * lum * 1.3 + key * above * 0.08 * dualLobePhase(cosL);
        c = mix(c, ice, cirrus * (1.0 - density));
    }
    if (density <= 0.0) return c;
    // The flat look (cloud light 0): thicker cloud is darker underneath; overcast is a flat grey.
    vec3 plain = tint * mix(lum * 1.6, lum * 0.9, max(thick, cover * cover));
    vec3 lining = !keyIsMoon ? lighting.sunGlow.rgb * phaseHG(cosL, 0.6) * (1.0 - thick) * (1.0 - cover * 0.7) * 2.0 : vec3(0.0);
    plain += lining;
    vec3 lit = plain;
    float light = lighting.cloudLife.y;
    if (light > 0.0) {
        // How much cloud lies between this spot and the light: taps of the noise towards it
        // across the layer (Wicked's shadow samples at 0.02, 0.1, 0.26 of the way, and further).
        vec2 towards = l.xz / max(l.y, 0.12);
        float reach = kCloudThickness * 0.5 * clamp(length(towards), 0.3, 4.0);
        vec2 step2 = length(towards) > 1e-4 ? normalize(towards) * reach : vec2(0.0);
        float depth = thick * 0.6;
        int taps = kLeanSky ? 1 : (light >= 0.5 ? 3 : 2);
        const float tapAt[3] = float[3](0.1, 0.45, 1.0);
        for (int i = 0; i < taps; ++i) depth += cloudCoverOf(cloudNoise(at + step2 * tapAt[i], 3)).y * (i == 0 ? 0.8 : 1.1);
        float tau = depth * (2.0 + 2.4 * cover); // storm clouds are dense
        // Multiple scattering (Wicked's octaves): each bounce keeps more of the light (extinction x0.1)
        // and forgets its direction (phase towards uniform, eccentricity x0.2).
        float phase = dualLobePhase(cosL), scatter = 0.0, ext = 1.0, ecc = 1.0, amp = 1.0;
        for (int ms = 0; ms < (kLeanSky ? 2 : 3); ++ms) {
            scatter += amp * exp(-tau * ext) * mix(1.0, phase, ecc);
            ext *= 0.1; ecc *= 0.2; amp *= 0.5;
        }
        // Beer-powder (Wicked's albedo): the thinnest wisps catch less light than their outline suggests.
        float powder = sqrt(clamp(thick * 20.0 * 0.9, 0.0, 1.0));
        vec3 direct = key * above * scatter * mix(0.35, 1.0, powder) * 0.5;
        // Sky light from above, a little bounced from the ground below; less inside thick cloud.
        vec3 ambient = tint * lum * (1.0 - 0.5 * thick) * (1.0 - 0.45 * cover * cover) + lighting.skyGround.rgb * 0.15;
        lit = direct + ambient;
        // Under a heavy sky the cover has no gaps left: what shows is its underside, darker
        // where the cloud above is deepest, so a storm rolls instead of being one grey sheet.
        lit *= mix(1.0, 1.3 - 0.75 * smoothstep(0.35, 0.8, relief), smoothstep(0.55, 0.95, cover));
        if (!keyIsMoon) lit += lining * 0.4;
        lit = mix(plain, lit, min(light, 1.0));
        if (light > 1.0) lit *= mix(vec3(1.0), (direct + ambient) / max(plain, vec3(1e-4)), clamp(light - 1.0, 0.0, 1.0) * 0.5); // more contrast
    }
    // At sunset the low sun catches the layer from below (what we see of it is its underside),
    // thick cloud most, the thinnest wisps less.
    lit += cloudSunsetGlow(dir, mix(1.0, 0.35, thick) * mix(1.0, 0.6, cover)); // the edges light up, deep cloud less
    // Lightning lights a storm from inside: brightest where the cloud is thick.
    float flash = lighting.cloudWind.z;
    if (flash > 0.0) lit += vec3(0.75, 0.8, 1.0) * flash * (0.4 + 2.2 * thick) * (0.6 + 0.8 * valueNoise(at / 4000.0));
    return mix(c, lit, density);
}

#ifdef KHY_GL_TIER
// G911: the GL tier's cumulus (lighting.cloudLayer.w > 0: the game asked for volumetric clouds, sky.cloudVolume,
// times the player's "3D clouds"). GL has no cloud pass and no 3D noise textures (GLES 3.0's 16 texture units), so the
// heaps are grown from the flat layer's own 2D noise: where the layer has cloud, a column stands from the base up to a
// height that follows how thick the layer is there, its shoulders rounded, its base flat. The ground's cloud shadows
// (cloudShadowAt, the flat layer's) fall from the same shapes.
// Cost (G911 round 2, Windows HD 4600: the first version cost 53 ms looking up): 3 to 5 steps by the amount, 2 or 3
// octaves, the layer's billow warp read once per pixel instead of per step, and no taps towards the light: a column's
// own height above the point stands in for the light's way through it (the light comes down from the top).
float cloudNoiseGl(vec2 xz, int octaves, vec2 warp) {
    vec2 p = (xz + lighting.cloudLayer.xy) / 1100.0;
    vec2 w = lighting.cloudWind.xy;
    float ws = length(w);
    if (ws > 0.5) {
        vec2 a = w / ws;
        p += a * dot(p, a) * (1.0 / (1.0 + min(ws, 25.0) * 0.03) - 1.0);
    }
    p += warp;
    float sum = 0.0, amp = 0.5, norm = 0.0, z = lighting.cloudLife.x;
    for (int i = 0; i < 3; ++i) {
        if (i >= octaves) break;
        sum += amp * valueNoise3(vec3(p, z));
        norm += amp;
        p = p * 2.03 + vec2(17.1, 9.2);
        z = z * 1.7 + 0.37;
        amp *= 0.5;
    }
    return sum / norm;
}

// cloudNoise's billow warp at xz (the same field), read once for a whole ray.
vec2 cloudWarpGl(vec2 xz) {
    float warpAmount = 0.55 * clamp(lighting.cloudWind.w, 0.0, 1.0);
    if (warpAmount <= 0.0) return vec2(0.0);
    vec2 q = (xz + lighting.cloudLayer.xy) / 1100.0 * 0.6;
    float phase = lighting.cloudLife.x;
    return (vec2(valueNoise3(vec3(q, phase * 0.35)), valueNoise3(vec3(q + 5.2, phase * 0.35 + 3.1))) - 0.5) * warpAmount;
}

vec4 cloudHeapsGl(vec3 dir, float amount, vec2 pixel) {
    float cover = lighting.weather.z;
    if (cover <= 0.0 || dir.y < -0.02) return vec4(0.0, 0.0, 0.0, 1.0);
    float base = lighting.cloudLayer.z, thick = kCloudThickness * mix(1.0, 2.5, smoothstep(0.5, 1.0, cover)); // storms build tall
    float t0 = shellExit(dir.y, base), t1 = shellExit(dir.y, base + thick);
    if (t0 > 60000.0) return vec4(0.0, 0.0, 0.0, 1.0);
    t1 = min(t1, t0 + 12000.0);
    float a = clamp(amount, 0.0, 1.0);
    float steps = floor(mix(3.0, 5.0, a) + 0.5);
    int octaves = a > 0.5 ? 3 : 2;
    // G911 fix 2 (Windows a5bb6ba30: fix 1's heaps lost their round puffs and drew stretched diagonal streaks): 3 to 5
    // steps over a low ray's 12 km made each step 2.4 to 4 km, more than two of the noise's 1100 m cells, so a pixel summed
    // unrelated cells along its ray. The march now covers at most kHeapStepGl a step (half a cell): a ray meets the heap
    // it looks at. The far part of a low ray is left out; its heaps were fading into the haze there anyway.
    const float kHeapStepGl = 550.0; // m: half of cloudNoiseGl's 1100 m cell
    t1 = min(t1, t0 + steps * kHeapStepGl);
    float dt = (t1 - t0) / steps;
    float jitter = fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))); // as cloudVolume: grain, not bands
    vec3 ro = lighting.cameraPos.xyz;
    vec2 warp = cloudWarpGl((ro + dir * (0.5 * (t0 + t1))).xz);
    vec3 l = sunDirection();
    float cosL = dot(dir, l);
    float phase = dualLobePhase(cosL);
    vec3 key = lighting.lights[0].colorIntensity.rgb * max(lighting.lights[0].colorIntensity.a, 0.0);
    key *= smoothstep(-0.08, 0.05, l.y);
    vec3 skyLight = skyGradient(vec3(0.0, 1.0, 0.0)) * 0.6 + lighting.skyHorizon.rgb * 0.4;
    float lum = dot(skyLight, vec3(0.2126, 0.7152, 0.0722));
    vec3 tint = mix(vec3(1.0), skyLight / max(lum, 1e-5), 0.3);
    vec3 ambientTop = tint * lum * 0.85, ambientBase = tint * lum * 0.22 + lighting.skyGround.rgb * 0.15;
    float sigma = kCloudSigma * 0.6 * (1.0 + 1.5 * smoothstep(0.6, 1.0, cover));
    float flash = lighting.cloudWind.z;
    vec3 glow = cloudSunsetGlow(dir, 1.0);
    bool glowing = dot(glow, glow) > 0.0;
    float lit = lighting.cloudLife.y; // cloud light 0: the flat look (no light through the column)
    float sunUp = max(l.y, 0.15);     // a low sun's light crosses more of the column
    vec3 scatter = vec3(0.0);
    float trans = 1.0;
    float t = t0 + dt * jitter;
    for (int i = 0; i < 5; ++i) {
        if (float(i) >= steps || trans < 0.02) break;
        vec3 p = ro + dir * t;
        float h = (cloudAltitude(p) - base) / thick;
        vec2 c = (h > 0.0 && h < 1.0) ? cloudCoverOf(cloudNoiseGl(p.xz, octaves, warp)) : vec2(0.0);
        float top = mix(0.3, 1.0, c.y);                                                        // thicker cloud stands taller
        float d = c.x * smoothstep(0.0, 0.3, 1.0 - h / top) * smoothstep(0.0, 0.05, h);       // domed top, flat base
        if (d > 0.01) {
            float sun = 1.0;
            if (lit > 0.0) {
                // The light's way in: down from the column's top to here, through this column's density.
                float tauL = sigma * c.x * max(top - h, 0.0) * thick / sunUp * 0.35;
                float ms = 0.0, ext = 1.0, ecc = 1.0, amp = 1.0;
                for (int k = 0; k < 3; ++k) {
                    ms += amp * exp(-tauL * ext) * mix(1.0, phase, ecc);
                    ext *= 0.1; ecc *= 0.2; amp *= 0.5;
                }
                sun = mix(1.0, ms, min(lit, 1.0));
            }
            float powder = mix(1.0, 1.0 - 0.65 * exp(-d * 10.0), 0.5 - 0.5 * cosL);
            vec3 light = key * sun * powder * 0.8 + mix(ambientBase, ambientTop, clamp(h, 0.0, 1.0));
            if (flash > 0.0) light += vec3(0.75, 0.8, 1.0) * flash * 3.0 * (1.0 - h);
            if (glowing) { float u = 1.0 - clamp(h, 0.0, 1.0); light += glow * (0.35 + 0.65 * u * u); }
            float stepT = exp(-d * sigma * dt);
            scatter += trans * light * (1.0 - stepT);
            trans *= stepT;
        }
        t += dt;
    }
    float fade = smoothstep(-0.02, 0.06, dir.y) * exp(-max(t0 - 8000.0, 0.0) / 25000.0); // far heaps melt into the haze
    return vec4(scatter * fade, mix(1.0, trans, fade));
}
#endif

void main() {
    vec4 a = pc.invViewProj * vec4(ndc, 0.0, 1.0), b = pc.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 dir = normalize(b.xyz / b.w - a.xyz / a.w);
    vec3 c;
    if (pc.debug.x == 1.0) { outColor = vec4(skyGradient(dir), 1.0); return; } // the gradient alone
    if (pc.debug.x == 4.0) { // how much fog hides the sky here, 0 black .. 1 white (what the picture uses: volume grid or analytic)
        float fd = pc.debug.y > 0.0 ? pc.debug.y : (lighting.weather.w > 0.0 ? lighting.weather.w : -1.0);
        float amount = 1.0 - (fogAlong(vec3(1.0), lighting.cameraPos.xyz, dir, fd).r - fogAlong(vec3(0.0), lighting.cameraPos.xyz, dir, fd).r);
        outColor = vec4(vec3(amount), 1.0);
        return;
    }
    if (pc.debug.x == 5.0) { // the analytic fog's amount alone (no grid, no mist), and 6: red = amount, green = the soft-capped one, blue = fog volume in use
        outColor = vec4(vec3(fogAmount(lighting.cameraPos.xyz, dir, -1.0)), 1.0);
        return;
    }
    if (pc.debug.x == 6.0) { // camera height / 100 in red, elevation of this pixel's ray in green, fog volume in use in blue
        outColor = vec4(lighting.cameraPos.y / 100.0, clamp(dir.y, 0.0, 1.0), lighting.fogVolume.x, 1.0);
        return;
    }
    if (skyIsPicture()) {
        c = imageSky(dir);
    } else {
        c = skyGradient(dir);
        float cosSun = dot(dir, sunDirection());
        // The disc, with an edge one pixel-ish soft so it isn't jagged.
        float edge = fwidth(cosSun) * 1.5 + 1e-6;
        // At night lights[0] is the moon (night.w < 0): drawn as the moon below, not as a sun.
        if (lighting.night.w >= 0.0) {
            c += lighting.sunDisc.rgb * smoothstep(lighting.sunDisc.a - edge, lighting.sunDisc.a, cosSun) * step(-0.02, dir.y);
            c += lighting.sunGlow.rgb * phaseHG(cosSun, 0.76) * smoothstep(-0.1, 0.05, dir.y); // the halo, gone below the horizon
        }
    }
    vec2 at = vec2(0.0);
    float relief = 0.5;
    // The clouds: the flat layer, or (cloudLayer.w > 0) the volumetric one in its place.
#ifdef KHY_GL_TIER
    bool heapsGl = skyHasClouds() && lighting.cloudLayer.w > 0.0 && !kLeanSky; // G911 (the lean sky keeps the flat layer)
#else
    const bool heapsGl = false;
#endif
    bool volume = skyHasClouds() && (KHY_CLOUDS_VOLUMETRIC || heapsGl);
    vec2 cloud = skyHasClouds() && !volume && pc.debug.x != 3.0 ? cloudAt(dir, at, relief) : vec2(0.0);
    vec4 heaps = vec4(0.0, 0.0, 0.0, 1.0);
#ifndef KHY_GL_TIER
    if (volume && pc.debug.x != 3.0) heaps = lighting.cloudImage.x > 0.5 ? textureLod(cloudImage, gl_FragCoord.xy * lighting.cloudImage.yz, 0.0)
                                                    : (kLeanSky ? vec4(0.0, 0.0, 0.0, 1.0) : cloudVolume(dir, lighting.cloudLayer.w, gl_FragCoord.xy));
#else
    if (heapsGl && pc.debug.x != 3.0) heaps = cloudHeapsGl(dir, lighting.cloudLayer.w, gl_FragCoord.xy);
#endif
    float cirrus = skyHasClouds() && pc.debug.x != 3.0 ? cirrusAt(dir) : 0.0;
    if (skyKind() == 1 && dir.y > 0.0) {
        // Stars, meteors and moon (ENG-F82): above the horizon, fading into its haze,
        // and gone behind even thin cloud (they are faint next to it).
        float clear = (1.0 - cloud.x) * (1.0 - cirrus * 0.6) * heaps.a;
        float above = smoothstep(0.0, 0.12, dir.y) * clear * clear * clear;
        if (lighting.night.x > 0.0) c += (starfield(dir) + (kLeanSky ? vec3(0.0) : meteors(dir, lighting.skyLife.w, max(length(fwidth(dir)), 1e-5)))) * lighting.night.x * above;
        if (lighting.moon.w > 0.0) c += moonDisc(dir, normalize(lighting.moon.xyz), abs(lighting.night.w), lighting.night.z, lighting.moon.w) * above;
    }
    vec3 clearSky = c; // the sky before its clouds
    if (skyHasClouds()) c = cloudsOver(c, dir, cloud, at, relief, cirrus); // in front of the stars and the moon
    if (volume) c = c * heaps.a + heaps.rgb; // the heaps below the cirrus
    // G398 round 2 (Windows c3abab003, biomes meadow): over a sky picture the clouds ended in a hard straight line at the
    // horizon, with the heaps' streaks smeared below it. The layer's own fade (cloudAt: 0.08 up) melts it into the
    // gradient's bright haze, which a picture does not have there. Over a picture every cloud (layer, cirrus, heaps) fades
    // into the picture's own horizon over the lowest 11 degrees, and none is drawn below the horizon.
    if (skyIsPicture()) c = mix(clearSky, c, smoothstep(0.02, 0.2, dir.y));
    if (pc.debug.x == 2.0) { outColor = vec4(c, 1.0); return; } // no fog
    // The sky is seen through Fog::skyDistance metres of air (weather.w; 0 = all of it); KHY_SKY_FOG_DISTANCE (debug.y) overrides it.
    float skyFog = pc.debug.y > 0.0 ? pc.debug.y : lighting.weather.w;
    c = fogAlong(c, lighting.cameraPos.xyz, dir, skyFog > 0.0 ? skyFog : -1.0);
    outColor = vec4(c, 1.0);
}
