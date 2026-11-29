// Volumetric clouds, marched along a view ray: shared by sky.frag (full resolution, one
// view per pixel) and clouds.comp (khy::CloudPass: half resolution, blended over frames).
// Include after lighting_ubo.glsl (cloudVolumeDensity, cloudAltitude, kPlanetRadius).

// The clouds' phase: Wicked Engine's dual lobe (MIT; see sky.frag's cloud layer notes).
float hgPhase(float g, float cosTheta) { // normalised to 1 for light scattered the same every way
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5);
}
float dualLobePhase(float cosTheta) { return mix(hgPhase(0.5, cosTheta), hgPhase(-0.5, cosTheta), 0.2); }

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
// `pixel`: where the march starts within its first step comes from it (interleaved gradient noise).
vec4 cloudVolume(vec3 dir, float amount, vec2 pixel) {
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
    float jitter = fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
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
    vec3 glow = cloudSunsetGlow(dir, 1.0); // the sunset light from below, on the bases (times (1 - h)^2 per step)
    bool glowing = dot(glow, glow) > 0.0;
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
            // The sunset glow comes in level from the sun's side, through the same cloud as its direct light:
            // lit edges and bases, dark cores, the shape kept.
            if (glowing) { float u = 1.0 - clamp(h, 0.0, 1.0); light += glow * (0.35 + 0.65 * u * u) * exp(-tauL * 0.25); }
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

