---
id: effects/living-sky-twinkle-and-cloud-light
title: A living sky without a volumetric renderer
area: effects
kind: technique
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [sky, stars, clouds, twinkle]
what: Stars that twinkle and clouds lit by the sun in the flat sky.
why: The sky sets the mood of every scene.
how: See the body (sky.frag).
source: thread lesson file lessons/living-sky-twinkle-and-cloud-light.md
---

## The lesson as written by its thread

Context: khymera-engine's sky.frag drew stars as fixed dots and clouds as one flat noise layer. Goal: stars that
twinkle, clouds that change shape and take light, all cheap and all adjustable.

### What worked
1. **Size point lights in pixels, not angles.** A star drawn with an angular radius is a blob at 720p and gone
   at 4K. Use `px = length(fwidth(dir))` and a gaussian of radius ~1 px; brightness alone says bright or faint.
2. **Twinkle = two sines at unrelated rates, per-star seed.** `sin(t*f + s*40)*0.6 + sin(t*f*1.73 + s*91)*0.4`,
   f = 2.3..6.4 Hz, amount grows with air mass `(1 - dir.y)^2`. Colour scintillation: lag each colour channel's
   time by a few hundredths of a second, near the horizon only. Random seed offsets per channel turn every star
   green and pink.
3. **Give time to the noise, not to the offset.** Clouds that only scroll look painted. Use 3D value noise with
   z = a "shape phase" that the CPU accumulates (`phase += dt * rate * (calm + wind)`), so changing the rate never
   jumps the shapes. Smaller octaves get z * 1.7 so puffs change faster than big shapes.
4. **Borrow the light model, not the renderer.** Wicked Engine (MIT) clouds: dual-lobe HG (0.5, -0.5, blend 0.2),
   multiple scattering as 3 octaves (extinction x0.1, eccentricity x0.2), beer-powder. Run on a 2D layer with 3
   noise taps toward the light. That gives lit edges and dark bodies at a fraction of a ray march.
5. **Cut a hash cell's effect at its edge.** A halo bigger than its grid cell is clipped into a square or diamond.
6. **Rare random events need a test knob.** Meteors at 2 a minute across the whole sky almost never cross a
   4-second clip. A legit high value (`sky.meteors(15)`, a shower) makes them testable; don't try to predict a
   GPU hash in Python (float rounding differs).
7. **Check an effect is on before tuning it.** Cloud shadows looked absent: a debug `return 0.2` proved the code
   path ran, a debug noise view proved the shadow simply fell in a clear patch over a small map.

### Check (tested in the cloud, lavapipe)
- `starTwinkle` CPU mirror: mean 1, std horizon > 2.5 x zenith, 0 when twinkle is 0, 20..300 crossings in 10 s.
- Cloud phase grows faster in a storm's wind and holds still with cloud motion 0 (game or player).

From the thread lesson file lessons/living-sky-twinkle-and-cloud-light.md.
