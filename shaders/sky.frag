#version 450
#extension GL_GOOGLE_include_directive : require
// The sky behind the scene (kke::SkyRenderer): a gradient with a sun
// disc and halo, or an equirectangular HDR image. Over a gradient sky: the
// living night sky (twinkling stars, the Milky Way, meteors, the moon) and
// clouds that drift, change shape and take the sun's or the moon's light. Drawn at the far plane
// before anything else, then fogged like every lit surface (and tone
// mapped with them afterwards) so the horizon meets the ground's haze in
// the same colour.
layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform Sky { mat4 invViewProj; } pc;

#include "lighting_ubo.glsl"

layout(set = 1, binding = 0) uniform sampler2D skyImage;

vec3 imageSky(vec3 d) {
    // Turn the lookup by -yaw so the picture turns by +yaw (kke::Sky::yawDegrees,
    // kke::rotateYaw).
    float yaw = lighting.skyGround.a;
    float c = cos(yaw), s = -sin(yaw);
    vec3 r = vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
    // kke::equirectUv. One level, sampled at its own size: no mips, so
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

// kke::starTwinkle (Sky.cpp mirrors it for tests): 1 = steady.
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
    float crowd = galaxy > 0.0 ? 1.0 + 2.5 * min(galaxy, 1.0) * milkyWayBand(d) : 1.0;
    // A star is a point: drawn as a soft dot about a pixel and a half across whatever the
    // screen and the field of view (so it neither vanishes nor turns into a blob), its
    // brightness alone telling bright from faint.
    float px = max(length(fwidth(dir)), 1e-5);
    vec3 c = vec3(0.0);
    for (int layer = 0; layer < 3; ++layer) {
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
    if (galaxy > 0.0) c += milkyWay(d) * min(galaxy, 2.0);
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

// The cloud layer (ENG-F81, kke::WeatherLook; kke::cloudDensity; cloudNoise in
// lighting_ubo.glsl). Lit by lights[0], the sun by day and the moon by night,
// with the participating-media model of Wicked Engine's volumetric clouds
// (MIT, Turánszki János; shaders/volumetricCloud_renderCS.hlsl): a dual-lobe
// phase (bright towards the light, a little back-scatter), multiple scattering
// as octaves that lose less light each time, and the "beer-powder" darkening of
// thin edges. Here it runs on one layer, not a ray march: the light's path
// through the cloud is a few taps of the layer's noise towards the light.
// Over the gradient sky only (a sky image has its own clouds).
float hgPhase(float g, float cosTheta) { // normalised to 1 for light scattered the same every way
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5);
}
float dualLobePhase(float cosTheta) { return mix(hgPhase(0.5, cosTheta), hgPhase(-0.5, cosTheta), 0.2); }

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
        int taps = light >= 0.5 ? 3 : 2;
        const float tapAt[3] = float[3](0.1, 0.45, 1.0);
        for (int i = 0; i < taps; ++i) depth += cloudCoverOf(cloudNoise(at + step2 * tapAt[i], 3)).y * (i == 0 ? 0.8 : 1.1);
        float tau = depth * (2.0 + 2.4 * cover); // storm clouds are dense
        // Multiple scattering (Wicked's octaves): each bounce keeps more of the light (extinction x0.1)
        // and forgets its direction (phase towards uniform, eccentricity x0.2).
        float phase = dualLobePhase(cosL), scatter = 0.0, ext = 1.0, ecc = 1.0, amp = 1.0;
        for (int ms = 0; ms < 3; ++ms) {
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
    // Lightning lights a storm from inside: brightest where the cloud is thick.
    float flash = lighting.cloudWind.z;
    if (flash > 0.0) lit += vec3(0.75, 0.8, 1.0) * flash * (0.4 + 2.2 * thick) * (0.6 + 0.8 * valueNoise(at / 4000.0));
    return mix(c, lit, density);
}

// The distance out along a ray (dy = its y) from the camera, on the planet's surface at radius R,
// to the sphere of radius R + h: the stable root of the quadratic (no cancellation looking up).
float shellExit(float dy, float h) {
    float b = kPlanetRadius * dy;
    float c = h * (2.0 * kPlanetRadius + h);
    float s = sqrt(b * b + c);
    return b >= 0.0 ? c / (b + s) : s - b;
}

// Volumetric clouds (cloudLayer.w > 0; cloudVolumeDensity in lighting_ubo.glsl): the view
// ray marched through the layer between its base and its top, both on the planet's curve.
// Per step: the density there; where there is cloud, the light's way in, a few samples
// towards lights[0], further apart each time (diharaw's cone samples, with detail only on
// the first two); then Wicked's light model above: dual-lobe phase, multiple-scattering
// octaves, beer-powder; and Hillaire's energy-conserving step (Frostbite, "Physically based
// sky, atmosphere and cloud rendering", 2016), so the look holds at any step count.
// Returns the light the clouds send this way (rgb) and how much of what is behind gets through (a).
vec4 cloudVolume(vec3 dir, float amount) {
    float cover = lighting.weather.z;
    if (cover <= 0.0 || dir.y < -0.02) return vec4(0.0, 0.0, 0.0, 1.0);
    float base = lighting.cloudLayer.z, thick = cloudVolumeThickness();
    float t0 = shellExit(dir.y, base), t1 = shellExit(dir.y, base + thick);
    if (t0 > 80000.0) return vec4(0.0, 0.0, 0.0, 1.0);
    t1 = min(t1, t0 + 25000.0);
    float steps = floor(mix(24.0, 72.0, clamp(amount, 0.0, 1.0)) * mix(1.0, 0.6, clamp(dir.y, 0.0, 1.0)));
    float dt = (t1 - t0) / steps;
    // Interleaved gradient noise (Jimenez): each pixel starts a different fraction of a step in, so
    // the steps' banding turns into a fine grain.
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 ro = lighting.cameraPos.xyz;
    vec3 l = sunDirection();
    float cosL = dot(dir, l);
    float phase = dualLobePhase(cosL);
    vec3 key = lighting.lights[0].colorIntensity.rgb * max(lighting.lights[0].colorIntensity.a, 0.0);
    key *= smoothstep(-0.08, 0.05, l.y); // the light is up
    vec3 skyLight = skyGradient(vec3(0.0, 1.0, 0.0)) * 0.6 + lighting.skyHorizon.rgb * 0.4;
    float lum = dot(skyLight, vec3(0.2126, 0.7152, 0.0722));
    vec3 tint = mix(vec3(1.0), skyLight / max(lum, 1e-5), 0.3);
    vec3 ambientTop = tint * lum * 0.85, ambientBase = tint * lum * 0.22 + lighting.skyGround.rgb * 0.15;
    float sigma = kCloudSigma * (1.0 + 1.5 * smoothstep(0.6, 1.0, cover)); // storm clouds are dense
    float flash = lighting.cloudWind.z;
    int lightSamples = amount >= 0.5 ? 5 : 3;
    vec3 scatter = vec3(0.0);
    float trans = 1.0;
    float t = t0 + dt * jitter;
    for (int i = 0; i < 72; ++i) {
        if (float(i) >= steps || trans < 0.01) break;
        vec3 p = ro + dir * t;
        float h = (cloudAltitude(p) - base) / thick;
        float d = cloudVolumeDensity(p, h, true);
        if (d > 0.001) {
            // The light's way in.
            float tauL = 0.0, seg = thick * 0.06;
            vec3 q = p;
            for (int j = 0; j < lightSamples; ++j) {
                q += l * seg;
                tauL += cloudVolumeDensity(q, (cloudAltitude(q) - base) / thick, j < 2) * seg;
                seg *= 1.9;
            }
            tauL *= sigma;
            // Multiple scattering (Wicked's octaves): each bounce keeps more light and forgets its direction.
            float sun = 0.0, ext = 1.0, ecc = 1.0, amp = 1.0;
            for (int ms = 0; ms < 3; ++ms) {
                sun += amp * exp(-tauL * ext) * mix(1.0, phase, ecc);
                ext *= 0.1; ecc *= 0.2; amp *= 0.5;
            }
            // Beer-powder: thin cloud facing away from the light catches less of it (darker edges
            // on the shadowed side; looking towards the light, the silver lining instead).
            float powder = mix(1.0, 1.0 - 0.65 * exp(-d * 10.0), 0.5 - 0.5 * cosL);
            vec3 light = key * sun * powder * 0.8 + mix(ambientBase, ambientTop, clamp(h, 0.0, 1.0));
            if (flash > 0.0) light += vec3(0.75, 0.8, 1.0) * flash * 3.0 * (1.0 - h);
            float ext1 = d * sigma;
            float stepT = exp(-ext1 * dt);
            scatter += trans * light * (1.0 - stepT); // (S - S * T) / extinction, with scattering = extinction
            trans *= stepT;
        }
        t += dt;
    }
    // Far clouds melt into the haze at the horizon.
    float fade = smoothstep(-0.02, 0.06, dir.y) * exp(-max(t0 - 10000.0, 0.0) / 30000.0);
    return vec4(scatter * fade, mix(1.0, trans, fade));
}

void main() {
    vec4 a = pc.invViewProj * vec4(ndc, 0.0, 1.0), b = pc.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 dir = normalize(b.xyz / b.w - a.xyz / a.w);
    vec3 c;
    if (skyKind() == 2) {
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
    bool volume = skyKind() == 1 && lighting.cloudLayer.w > 0.0;
    vec2 cloud = skyKind() == 1 && !volume ? cloudAt(dir, at, relief) : vec2(0.0);
    vec4 heaps = volume ? cloudVolume(dir, lighting.cloudLayer.w) : vec4(0.0, 0.0, 0.0, 1.0);
    float cirrus = skyKind() == 1 ? cirrusAt(dir) : 0.0;
    if (skyKind() == 1 && dir.y > 0.0) {
        // Stars, meteors and moon (ENG-F82): above the horizon, fading into its haze,
        // and gone behind even thin cloud (they are faint next to it).
        float clear = (1.0 - cloud.x) * (1.0 - cirrus * 0.6) * heaps.a;
        float above = smoothstep(0.0, 0.12, dir.y) * clear * clear * clear;
        if (lighting.night.x > 0.0) c += (starfield(dir) + meteors(dir, lighting.skyLife.w, max(length(fwidth(dir)), 1e-5))) * lighting.night.x * above;
        if (lighting.moon.w > 0.0) c += moonDisc(dir, normalize(lighting.moon.xyz), abs(lighting.night.w), lighting.night.z, lighting.moon.w) * above;
    }
    if (skyKind() == 1) c = cloudsOver(c, dir, cloud, at, relief, cirrus); // in front of the stars and the moon
    if (volume) c = c * heaps.a + heaps.rgb; // the heaps below the cirrus
    c = fogAlong(c, lighting.cameraPos.xyz, dir, -1.0);
    outColor = vec4(c, 1.0);
}
