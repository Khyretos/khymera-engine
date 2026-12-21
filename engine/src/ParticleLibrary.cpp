#include "khy/ParticleLibrary.h"

#include "khy/DataFile.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>

namespace khy {

namespace {

// The editor's saved effect changes and every library they go on (ParticleLibrary::setEdits).
struct Edits {
    std::mutex mutex;
    std::shared_ptr<const nlohmann::json> edits;
    std::vector<ParticleLibrary*> libraries;
};
Edits& editsRegistry() {
    static Edits r; // function-local: made before the first library, gone after the last
    return r;
}

// The built-in effects. Glow, spark and ring colours are light (linear,
// above 1 blooms); smoke and flake colours are sRGB albedo. Written as the
// same YAML a game's own file would be (docs/PARTICLE_EFFECTS.md), so any
// of them is a starting point to copy.
constexpr const char* kBuiltIn = R"YAML(
fire:
  description: "Flames licking up, smoke above them"
  layers:
    - { kind: glow, flame: 1.9, rate: 22, duration: 1.5, speed: [0.15, 0.5], spread: 20, up: true, jitter: 0.14,
        colors: [[0.78, 0.3, 0.06]], colorEnd: [0.39, 0.07, 0.01], radius: [0.16, 0.26], growth: -0.1,
        life: [0.5, 0.85], drag: 2.5, rise: 1.4 }
    - { kind: glow, flame: 1.5, rate: 12, duration: 1.5, speed: [0, 0.08], spread: 10, up: true, jitter: 0.12,
        colors: [[0.64, 0.26, 0.05]], colorEnd: [0.44, 0.14, 0.02], radius: [0.2, 0.28], life: [0.25, 0.4], drag: 4, rise: 0.3 }
    - { kind: smoke, rate: 6, duration: 1.5, delay: 0.3, speed: [0.5, 0.9], spread: 20, up: true, jitter: 0.1,
        colors: [[0.18, 0.17, 0.16]], colorEnd: [0.45, 0.45, 0.45], radius: [0.15, 0.25], growth: 0.5,
        opacity: 0.45, life: [1.6, 2.4], drag: 1.2, rise: 0.9 }
campfire:
  description: "A small fire that keeps burning, with embers and smoke"
  layers:
    - { kind: glow, flame: 1.9, rate: 18, speed: [0.1, 0.4], spread: 18, up: true, jitter: 0.1,
        colors: [[0.74, 0.28, 0.05]], colorEnd: [0.37, 0.06, 0.01], radius: [0.11, 0.18], growth: -0.08,
        life: [0.5, 0.8], drag: 2.5, rise: 1.2 }
    - { kind: glow, flame: 1.5, rate: 10, speed: [0, 0.06], spread: 10, up: true, jitter: 0.09,
        colors: [[0.61, 0.25, 0.05]], colorEnd: [0.41, 0.13, 0.02], radius: [0.14, 0.2], life: [0.25, 0.4], drag: 4, rise: 0.3 }
    - { kind: spark, rate: 3, speed: [0.3, 0.8], spread: 30, up: true, jitter: 0.12,
        colors: [[1.6, 0.45, 0.07]], colorEnd: [0.8, 0.1, 0.015], radius: [0.007, 0.012], life: [1.2, 2.2], drag: 1.2, rise: 0.8,
        stretch: 0.012 }
    - { kind: smoke, rate: 3, delay: 0.4, speed: [0.4, 0.7], spread: 15, up: true, jitter: 0.08,
        colors: [[0.35, 0.34, 0.33]], radius: [0.12, 0.2], growth: 0.35, opacity: 0.3, life: [2.5, 3.5], drag: 1, rise: 0.6 }
torch:
  description: "A flame on a stick (move() it along with the torch)"
  layers:
    - { kind: glow, flame: 1.8, rate: 16, speed: [0.05, 0.2], spread: 12, up: true, jitter: 0.02, follow: 1, sway: 1.2, waver: 0.18,
        colors: [[0.92, 0.34, 0.07]], colorEnd: [0.45, 0.08, 0.01], radius: [0.065, 0.1], growth: -0.04,
        life: [0.4, 0.65], drag: 3, rise: 0.9 }
    - { kind: glow, flame: 1.4, rate: 10, speed: [0, 0.04], spread: 10, up: true, jitter: 0.01, follow: 1, sway: 0.8, waver: 0.05,
        colors: [[0.76, 0.31, 0.05]], colorEnd: [0.5, 0.16, 0.02], radius: [0.07, 0.1], life: [0.2, 0.32], drag: 4, rise: 0.2 }
explosion:
  description: "A fireball, a shockwave, debris sparks and a column of smoke"
  layers:
    - { kind: glow, count: 40, speed: [1.5, 5], spread: 180, jitter: 0.3, colors: [[12, 6, 2]], colorEnd: [3, 0.5, 0.08],
        radius: [0.5, 0.9], growth: 1.2, life: [0.35, 0.7], drag: 4, rise: 2 }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[6, 3.5, 1.5]], radius: [0.2, 0.2], growth: 14,
        life: [0.45, 0.45], thickness: 0.18 }
    - { kind: spark, collide: true, count: 50, speed: [6, 16], spread: 75, colors: [[9, 4.2, 1.2]], radius: [0.015, 0.025],
        life: [0.5, 1.2], drag: 0.5, rise: -9.81, stretch: 0.04 }
    - { kind: smoke, count: 26, delay: 0.1, speed: [0.8, 3], spread: 90, jitter: 0.6, colors: [[0.12, 0.11, 0.1]],
        colorEnd: [0.4, 0.4, 0.4], brightness: 0.15, radius: [0.5, 0.9], growth: 1.4, opacity: 0.7, life: [3, 4.5], drag: 1.5, rise: 1 }
    - { kind: flake, collide: true, count: 18, speed: [4, 9], spread: 60, colors: [[0.2, 0.18, 0.16]], radius: [0.03, 0.07],
        life: [2.5, 3.5], drag: 0.3, rise: -9.81, spin: [-8, 8], flip: [-12, 12], shape: shard }
smoke_column:
  description: "Thick black smoke rising from something burning"
  layers:
    - { kind: smoke, rate: 10, speed: [0.8, 1.5], spread: 15, up: true, jitter: 0.25, colors: [[0.08, 0.08, 0.08]],
        colorEnd: [0.3, 0.3, 0.3], brightness: 0.15, radius: [0.35, 0.5], growth: 0.7, opacity: 0.6, life: [4, 6], drag: 0.8, rise: 0.8 }
steam:
  description: "White steam puffing up (a kettle, a vent, a hot spring)"
  layers:
    - { kind: smoke, rate: 14, speed: [1, 1.8], spread: 12, up: true, colors: [[0.95, 0.95, 0.97]], radius: [0.08, 0.14],
        growth: 0.45, opacity: 0.35, life: [1.2, 1.8], drag: 1.5, rise: 1.2 }
dust:
  description: "A puff of dust off the ground (a landing, a footstep, a falling crate)"
  layers:
    - { kind: smoke, count: 14, speed: [0.8, 2.2], spread: 80, colors: [[0.62, 0.55, 0.45]], brightness: 0.1,
        radius: [0.15, 0.3], growth: 0.6, opacity: 0.4, life: [1.2, 2], drag: 2.5, rise: 0.1 }
impact_dirt:
  description: "Earth and stones kicked up by a hit"
  layers:
    - { kind: flake, collide: true, count: 22, speed: [2, 5], spread: 35, colors: [[0.36, 0.27, 0.18], [0.45, 0.38, 0.3]], radius: [0.02, 0.05],
        life: [1.5, 2.2], drag: 0.4, rise: -9.81, spin: [-6, 6], flip: [-10, 10], shape: shard }
    - { kind: smoke, count: 8, speed: [0.6, 1.6], spread: 40, colors: [[0.5, 0.42, 0.32]], radius: [0.12, 0.22],
        growth: 0.5, opacity: 0.45, life: [1, 1.6], drag: 2.5 }
sparks:
  description: "A shower of sparks off metal"
  layers:
    - { kind: spark, collide: true, count: 36, speed: [3, 9], spread: 50, colors: [[9, 4.2, 1.2]], brightness: 0.4, radius: [0.012, 0.022],
        life: [0.25, 0.7], drag: 0.6, rise: -9.81, stretch: 0.035 }
welding:
  description: "Steady sparks and a blue-white glow (move() it along the seam)"
  layers:
    - { kind: glow, rate: 30, speed: [0, 0.05], spread: 180, colors: [[6, 7, 10]], radius: [0.06, 0.1], life: [0.05, 0.1] }
    - { kind: spark, rate: 90, speed: [2, 6], spread: 70, colors: [[9, 5, 1.6]], radius: [0.008, 0.014],
        life: [0.2, 0.6], drag: 0.6, rise: -9.81, stretch: 0.03 }
muzzle_flash:
  description: "A gun's flash, sparks and a wisp of smoke, along the normal"
  layers:
    - { kind: glow, count: 4, speed: [2, 6], spread: 8, colors: [[14, 9, 4]], radius: [0.12, 0.2], life: [0.04, 0.07], drag: 6 }
    - { kind: spark, count: 6, speed: [8, 14], spread: 12, colors: [[9, 5, 1.5]], radius: [0.01, 0.015], life: [0.08, 0.15], stretch: 0.02 }
    - { kind: smoke, count: 3, speed: [0.8, 1.5], spread: 15, colors: [[0.7, 0.7, 0.7]], radius: [0.05, 0.08], growth: 0.3,
        opacity: 0.35, life: [0.6, 1], drag: 3, rise: 0.3 }
wood_chips:
  description: "Splinters and dust from wood breaking"
  layers:
    - { kind: flake, collide: true, count: 26, speed: [2, 5], spread: 70, colors: [[0.62, 0.45, 0.26], [0.5, 0.34, 0.18], [0.78, 0.62, 0.42]],
        radius: [0.02, 0.05], life: [2.5, 3.5], drag: 0.6, rise: -9.81, spin: [-10, 10], flip: [-14, 14], shape: shard }
    - { kind: smoke, count: 6, speed: [0.5, 1.2], spread: 60, colors: [[0.7, 0.6, 0.48]], radius: [0.1, 0.18], growth: 0.4,
        opacity: 0.3, life: [1, 1.5], drag: 2.5 }
stone_chips:
  description: "Grit and grey dust from stone breaking"
  layers:
    - { kind: flake, collide: true, count: 24, speed: [2, 6], spread: 70, colors: [[0.55, 0.55, 0.53], [0.42, 0.41, 0.4]], radius: [0.015, 0.04],
        life: [2, 3], drag: 0.3, rise: -9.81, spin: [-8, 8], flip: [-10, 10], shape: shard }
    - { kind: smoke, count: 10, speed: [0.6, 1.8], spread: 70, colors: [[0.68, 0.67, 0.65]], radius: [0.15, 0.28], growth: 0.6,
        opacity: 0.4, life: [1.5, 2.2], drag: 2.5 }
wall_crack:
  description: "A hammer cracking a wall: chunky chips spraying out along the normal and a puff of dust"
  layers:
    - { kind: flake, collide: true, count: 18, speed: [3, 7], spread: 45, colors: [[0.5, 0.42, 0.38], [0.38, 0.33, 0.3], [0.62, 0.55, 0.5]],
        radius: [0.025, 0.06], life: [1.8, 2.6], drag: 0.3, rise: -9.81, spin: [-12, 12], flip: [-14, 14], shape: shard }
    - { kind: smoke, count: 12, speed: [1, 2.6], spread: 55, jitter: 0.3, colors: [[0.66, 0.62, 0.57]], brightness: 0.1,
        radius: [0.18, 0.32], growth: 0.9, opacity: 0.5, life: [1.2, 1.9], drag: 3, rise: 0.15 }
demolition:
  description: "A demolition charge: a white flash, a fireball, shards and chunks flying, then a thick cloud of dust and smoke"
  layers:
    - { kind: glow, count: 6, speed: [0, 0.5], spread: 180, colors: [[30, 26, 20]], radius: [1.4, 2.0], growth: 1.5, life: [0.08, 0.14] }
    - { kind: glow, count: 50, speed: [2, 7], spread: 180, jitter: 0.3, colors: [[14, 7, 2.5]], colorEnd: [3, 0.6, 0.1],
        radius: [0.6, 1.1], growth: 1.4, life: [0.35, 0.75], drag: 4, rise: 2 }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[7, 4, 2]], radius: [0.3, 0.3], growth: 20,
        life: [0.5, 0.5], thickness: 0.22 }
    - { kind: spark, collide: true, count: 70, speed: [8, 20], spread: 80, colors: [[9, 4.2, 1.2]], radius: [0.015, 0.03],
        life: [0.5, 1.3], drag: 0.5, rise: -9.81, stretch: 0.05 }
    - { kind: flake, collide: true, count: 45, speed: [5, 14], spread: 70, colors: [[0.45, 0.38, 0.34], [0.3, 0.27, 0.25], [0.2, 0.18, 0.16]],
        radius: [0.04, 0.11], life: [2.5, 3.5], drag: 0.25, rise: -9.81, spin: [-10, 10], flip: [-12, 12], shape: shard }
    - { kind: smoke, count: 30, delay: 0.05, speed: [2, 5], spread: 85, jitter: 0.5, colors: [[0.62, 0.58, 0.52]], brightness: 0.12,
        radius: [0.6, 1.0], growth: 1.6, opacity: 0.6, life: [2.5, 3.5], drag: 2.2, rise: 0.2 }
    - { kind: smoke, count: 24, delay: 0.15, speed: [0.8, 2.5], spread: 60, up: true, jitter: 0.5, colors: [[0.1, 0.09, 0.08]],
        colorEnd: [0.4, 0.4, 0.4], brightness: 0.15, radius: [0.6, 1.0], growth: 1.5, opacity: 0.7, life: [3.5, 5], drag: 1.4, rise: 1.1 }
glass_shatter:
  description: "Glinting slivers of glass"
  layers:
    - { kind: flake, collide: true, count: 40, speed: [2, 6], spread: 80, colors: [[0.85, 0.93, 0.95], [0.7, 0.85, 0.9]], radius: [0.01, 0.03],
        opacity: 0.8, life: [1.5, 2.5], drag: 0.3, rise: -9.81, spin: [-12, 12], flip: [-20, 20], shape: shard }
splash:
  description: "A splash of water: droplets and a ring on the surface"
  layers:
    - { kind: flake, count: 40, speed: [2, 5], spread: 30, colors: [[0.75, 0.85, 0.95]], radius: [0.015, 0.03],
        opacity: 0.75, life: [0.8, 1.2], drag: 0.2, rise: -9.81, shape: disc }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[0.5, 0.6, 0.7]], radius: [0.1, 0.1], growth: 1.6,
        life: [1.2, 1.2], thickness: 0.12 }
    - { kind: smoke, count: 6, speed: [0.5, 1.5], spread: 35, colors: [[0.92, 0.95, 1]], radius: [0.08, 0.14], growth: 0.4,
        opacity: 0.3, life: [0.6, 1], drag: 2.5 }
rain:
  description: "Rain over a 20 m square (move() it with the camera)"
  layers:
    - { kind: spark, gpu: true, rate: 900, up: true, spread: 0, speed: [-9, -7], box: [10, 0.5, 10], colors: [[0.45, 0.5, 0.55]],
        brightness: 0.2, radius: [0.006, 0.009], life: [1.4, 1.4], drag: 0, rise: 0, stretch: 0.05 }
downpour:
  description: "A cloudburst over a 30 m square, tens of thousands of drops at once (the GPU moves them)"
  layers:
    - { kind: spark, gpu: true, rate: 20000, up: true, spread: 0, speed: [-11, -9], box: [15, 0.5, 15], colors: [[0.42, 0.47, 0.52]],
        brightness: 0.2, radius: [0.005, 0.008], life: [1.4, 1.4], drag: 0, rise: 0, stretch: 0.045 }
snow:
  description: "Snow drifting down over a 40 m square (move() it with the camera)"
  layers:
    - { kind: flake, gpu: true, rate: 1000, up: true, spread: 0, speed: [-1.2, -0.8], box: [20, 0.5, 20], colors: [[0.97, 0.98, 1]],
        radius: [0.015, 0.03], life: [8, 8], drag: 1, rise: -0.4, flutter: 0.5, shape: disc }
leaves:
  description: "Autumn leaves tumbling down"
  layers:
    - { kind: flake, gpu: true, rate: 6, up: true, spread: 0, speed: [-0.6, -0.3], box: [3, 0.3, 3],
        colors: [[0.8, 0.45, 0.12], [0.65, 0.25, 0.08], [0.85, 0.65, 0.2], [0.45, 0.5, 0.15]],
        radius: [0.04, 0.07], life: [10, 10], drag: 2, rise: -1.2, spin: [-1.5, 1.5], flip: [-4, 4], flutter: 0.9, shape: shard }
confetti:
  description: "A burst of party confetti"
  layers:
    - { kind: flake, gpu: true, count: 120, speed: [4, 8], spread: 35, up: true,
        colors: [[0.95, 0.2, 0.3], [0.2, 0.6, 0.95], [0.98, 0.85, 0.2], [0.3, 0.85, 0.4], [0.75, 0.35, 0.9], [1, 0.55, 0.15]],
        radius: [0.02, 0.035], life: [5, 7], drag: 2.2, rise: -3, spin: [-6, 6], flip: [-12, 12], flutter: 0.6, shape: square }
fireworks:
  description: "A firework bursting into a ball of coloured stars"
  layers:
    - { kind: glow, count: 1, speed: [0, 0], colors: [[14, 12, 9]], radius: [1, 1], life: [0.12, 0.12] }
    - { kind: spark, gpu: true, count: 140, speed: [7, 10], spread: 180, colors: [[8, 1.6, 2.4], [2, 5, 9], [8, 6.4, 1.6], [2.4, 8, 3]],
        radius: [0.025, 0.035], life: [1.4, 2.2], drag: 1.2, rise: -2.5, stretch: 0.08 }
magic:
  description: "Sparkles swirling up and a soft glow (a spell, a pickup, a portal)"
  layers:
    - { kind: glow, rate: 40, speed: [0.3, 0.8], spread: 180, jitter: 0.4, colors: [[1.6, 2.8, 7], [4.5, 1.8, 7]],
        radius: [0.03, 0.06], life: [0.8, 1.4], drag: 1.5, rise: 0.8 }
    - { kind: ring, rate: 1.2, speed: [0, 0], colors: [[1.5, 2.5, 6]], radius: [0.05, 0.05], growth: 0.9, life: [1.2, 1.2],
        thickness: 0.08 }
heal:
  description: "Green sparkles rising round a character"
  layers:
    - { kind: glow, count: 40, up: true, spread: 10, speed: [0.6, 1.4], box: [0.4, 0.1, 0.4], colors: [[1.6, 6, 1.8]],
        radius: [0.03, 0.06], life: [1, 1.6], drag: 1, rise: 0.4 }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[1.2, 4, 1.4]], radius: [0.2, 0.2], growth: 1.4,
        life: [0.8, 0.8], thickness: 0.1 }
shockwave:
  description: "A ring of force across the ground"
  layers:
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[3, 3.6, 5]], radius: [0.2, 0.2], growth: 10, life: [0.6, 0.6], thickness: 0.2 }
    - { kind: smoke, count: 24, speed: [3, 5], spread: 88, colors: [[0.6, 0.58, 0.55]], radius: [0.15, 0.25], growth: 0.8,
        opacity: 0.35, life: [0.8, 1.2], drag: 2.5 }
coins:
  description: "Gold coins bursting out and spinning to the ground"
  layers:
    - { kind: flake, count: 24, speed: [3, 6], spread: 30, up: true, colors: [[1, 0.78, 0.25]], radius: [0.035, 0.045],
        life: [3, 4], drag: 0.2, rise: -9.81, spin: [0, 0], flip: [-16, 16], shape: disc }
    - { kind: glow, count: 10, speed: [0.5, 1.5], spread: 180, colors: [[6, 4.5, 1.2]], radius: [0.03, 0.05], life: [0.3, 0.6], drag: 3 }
firework_rocket:
  description: "A rocket that climbs on a trail of sparks and bursts into fireworks where it runs out"
  layers:
    - { kind: spark, count: 1, up: true, spread: 6, speed: [15, 17], colors: [[10, 6, 2.5]], radius: [0.03, 0.03], life: [1.1, 1.3],
        drag: 0.2, rise: -9.81, stretch: 0.06, trail: 0.35, trailWidth: 0.8, onDeath: fireworks }
    - { kind: glow, rate: 40, duration: 1.1, up: true, spread: 6, speed: [12, 14], colors: [[5, 3, 1]], colorEnd: [1, 0.3, 0.05],
        radius: [0.04, 0.06], life: [0.3, 0.5], drag: 1.2, rise: -6 }
dust_devil:
  description: "A whirl of dust and leaves spinning up round its spot (start() it and let it wander)"
  layers:
    - { kind: smoke, rate: 18, up: true, spread: 20, speed: [0.6, 1.2], jitter: 0.8, colors: [[0.62, 0.55, 0.45]], brightness: 0.1,
        radius: [0.2, 0.35], growth: 0.3, opacity: 0.35, life: [2, 3], drag: 0.8, rise: 0.9, vortex: 3, attract: 0.6,
        sizeOverLife: [0.6, 1.4, 1.8], opacityOverLife: [0, 1, 1, 0] }
    - { kind: flake, rate: 6, up: true, spread: 30, speed: [1, 2], jitter: 0.8, colors: [[0.55, 0.42, 0.2], [0.4, 0.35, 0.15]],
        radius: [0.03, 0.05], life: [2.5, 3.5], drag: 0.8, rise: 1.2, flip: [-8, 8], flutter: 0.4, vortex: 4, attract: 0.8 }
fireflies:
  description: "Fireflies drifting on the evening air round their spot (start() it): the GPU carries them on turbulence"
  layers:
    - { kind: glow, gpu: true, rate: 30, speed: [0.1, 0.3], spread: 180, box: [1.4, 0.6, 1.4], colors: [[3.5, 4.5, 0.8], [2.5, 4, 1]],
        radius: [0.04, 0.06], life: [5, 8], drag: 0.6, turbulence: 1.2, turbulenceSize: 3 }
magic_ribbon:
  description: "A ribbon of light winding up round its spot with sparkles trailing off it (start() it)"
  layers:
    - { kind: glow, rate: 40, up: true, spread: 10, speed: [1.2, 1.4], colors: [[1.5, 3, 6]], colorEnd: [4, 1.2, 5], radius: [0.06, 0.06],
        life: [1.5, 1.5], drag: 0.2, rise: 0.4, vortex: 5, attract: 0.5, ribbon: true, trailWidth: 1.2 }
    - { kind: glow, rate: 8, up: true, spread: 60, speed: [0.8, 1.6], colors: [[4, 4, 6]], radius: [0.02, 0.03], life: [0.8, 1.2],
        drag: 0.5, rise: -1, trail: 0.4, trailWidth: 0.7 }
spark_shower:
  description: "A shower of welding sparks that bounce off whatever they land on (the GPU collides them with what is on screen)"
  layers:
    - { kind: spark, gpu: true, rate: 600, speed: [3, 6], spread: 50, colors: [[9, 4.5, 1.2], [8, 6, 2]], radius: [0.008, 0.014],
        life: [1.2, 2], drag: 0.3, rise: -9.81, stretch: 0.03, collide: true }
# G887 (Kees voice note 14 Dec: replicate the Synty POLYGON Particle FX pack): one or two effects for each of the pack's
# categories that the set above had no effect for (Synty's own setups are Unity prefabs, so these are ours, made to match).
bubbles:
  description: "Bubbles wobbling up and popping (a fish tank, a potion, a diver) (start() it)"
  layers:
    - { kind: flake, rate: 10, up: true, spread: 8, speed: [0.4, 0.8], box: [0.25, 0.05, 0.25], colors: [[0.75, 0.9, 1]],
        radius: [0.05, 0.12], opacity: 0.6, life: [1.6, 2.4], drag: 0.8, rise: 0.6, flutter: 0.35, shape: disc,
        sizeOverLife: [0.6, 1, 1.15], opacityOverLife: [0, 1, 1, 0] }
    - { kind: glow, rate: 4, up: true, spread: 8, speed: [0.4, 0.8], box: [0.25, 0.05, 0.25], colors: [[1.2, 1.6, 2]],
        radius: [0.016, 0.024], life: [1.6, 2.2], drag: 0.8, rise: 0.6 }
goo_splat:
  description: "A splat of green goo: blobs flying out and a stain ring (toy-safe, for slime and paint hits)"
  layers:
    - { kind: flake, collide: true, count: 26, speed: [2, 5], spread: 60, colors: [[0.35, 0.8, 0.2], [0.25, 0.65, 0.15]], radius: [0.03, 0.07],
        life: [1.2, 2], drag: 0.4, rise: -9.81, flip: [-6, 6], shape: disc }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[0.6, 1.6, 0.4]], radius: [0.1, 0.1], growth: 1.2, life: [0.5, 0.5], thickness: 0.3 }
cartoon_poof:
  description: "A cartoon poof: round white puffs bursting out and a few stars (something appears or vanishes)"
  layers:
    - { kind: smoke, count: 14, speed: [1.5, 3], spread: 180, jitter: 0.1, colors: [[0.97, 0.97, 0.97]], radius: [0.2, 0.3], growth: 0.6,
        opacity: 0.9, life: [0.5, 0.8], drag: 5, sizeOverLife: [0.5, 1.2, 1.3], opacityOverLife: [1, 1, 0] }
    - { kind: glow, count: 6, speed: [2, 3.5], spread: 180, colors: [[6, 5, 1.5]], radius: [0.05, 0.07], life: [0.4, 0.6], drag: 3 }
stunned:
  description: "Stars circling over a dazed head (start() it at the head)"
  layers:
    - { kind: glow, rate: 6, speed: [0, 0], box: [0.25, 0.02, 0.25], colors: [[2.5, 2.1, 0.6]], radius: [0.02, 0.03],
        life: [1.2, 1.2], drag: 0, rise: 0, vortex: 2.2, attract: 0.4, trail: 0.1, trailWidth: 0.3 }
    # G887 r3 (Windows 40992f280: a flat white-yellow puff, no star): five-pointed yellow stars circling the ring
    - { kind: flake, rate: 4, speed: [0, 0], box: [0.25, 0.02, 0.25], colors: [[1, 0.85, 0.15], [1, 0.95, 0.4]], radius: [0.09, 0.12],
        life: [1.2, 1.2], drag: 0, rise: 0, vortex: 2.2, attract: 0.4, spin: [-2, 2], flip: [0, 0], offset: [0, 0.12, 0], shape: star }
ui_sparkle:
  description: "A small twinkle of light, for something to notice (an item to pick up, a button in the world)"
  layers:
    - { kind: glow, rate: 6, speed: [0, 0.1], spread: 180, jitter: 0.25, colors: [[6, 6, 5]], radius: [0.05, 0.08], life: [0.3, 0.5],
        drag: 2, sizeOverLife: [0, 1.6, 0] }
    # G887 r2 (phone: two soft dots, no star): rays out of each twinkle, a star's points
    - { kind: spark, rate: 36, speed: [0.7, 1], spread: 180, jitter: 0.25, colors: [[8, 8, 6.5]], radius: [0.006, 0.01], life: [0.12, 0.2],
        drag: 3, rise: 0, stretch: 0.14 }
electric:
  description: "Electric crackle: blue-white sparks snapping out and a flickering glow (a broken cable, a shock) (start() it)"
  layers:
    - { kind: spark, rate: 60, speed: [2, 6], spread: 180, colors: [[4, 6, 12], [8, 9, 12]], radius: [0.006, 0.01], life: [0.05, 0.12],
        drag: 1, stretch: 0.06 }
    - { kind: glow, rate: 20, speed: [0, 0], colors: [[2, 3, 8]], brightness: 0.6, radius: [0.12, 0.22], life: [0.04, 0.08] }
lightning_strike:
  description: "A lightning strike on the ground: a jagged bolt from above, a white flash, a burst of blue sparks, a scorch ring and smoke"
  layers:
    # G887 r2 (phone b1ff88cf5: a burst but no bolt): the bolt, short bright streaks every way along a 10 m column over the spot
    - { kind: spark, count: 34, offset: [0, 5, 0], box: [0.3, 5, 0.3], speed: [18, 28], spread: 180, colors: [[14, 16, 24]],
        radius: [0.02, 0.035], life: [0.12, 0.2], drag: 0, rise: 0, stretch: 0.035 }
    - { kind: glow, count: 8, offset: [0, 5, 0], box: [0.08, 5, 0.08], speed: [0, 0], colors: [[10, 12, 20]], radius: [0.18, 0.3],
        life: [0.1, 0.15] }
    # G887 r3 (Windows 40992f280: at 40 and 100 frames only a smoke blob): the bolt strikes twice more and its column glows
    # on for a moment after, as a real strike flickers
    - { kind: spark, count: 26, delay: 0.12, offset: [0, 5, 0], box: [0.3, 5, 0.3], speed: [18, 28], spread: 180, colors: [[14, 16, 24]],
        radius: [0.02, 0.035], life: [0.1, 0.16], drag: 0, rise: 0, stretch: 0.035 }
    - { kind: spark, count: 20, delay: 0.3, offset: [0, 5, 0], box: [0.3, 5, 0.3], speed: [18, 28], spread: 180, colors: [[12, 14, 22]],
        radius: [0.02, 0.03], life: [0.08, 0.14], drag: 0, rise: 0, stretch: 0.035 }
    - { kind: glow, count: 10, offset: [0, 5, 0], box: [0.06, 5, 0.06], speed: [0, 0], colors: [[3, 4, 8]], colorEnd: [0.2, 0.25, 0.6],
        radius: [0.25, 0.4], life: [0.7, 1] }
    - { kind: glow, count: 1, speed: [0, 0], colors: [[20, 22, 30]], radius: [1.5, 1.5], life: [0.1, 0.1] }
    - { kind: spark, collide: true, count: 40, speed: [4, 10], spread: 70, colors: [[6, 8, 14]], radius: [0.01, 0.02], life: [0.3, 0.7],
        drag: 0.6, rise: -9.81, stretch: 0.05 }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[3, 4, 9]], radius: [0.2, 0.2], growth: 6, life: [0.35, 0.35], thickness: 0.15 }
    - { kind: smoke, count: 10, delay: 0.05, speed: [0.5, 1.5], spread: 60, colors: [[0.25, 0.25, 0.27]], radius: [0.2, 0.35], growth: 0.8,
        opacity: 0.5, life: [1.5, 2.5], drag: 2, rise: 0.6 }
flies:
  description: "Flies buzzing round their spot (a bin, a carcass) (start() it)"
  layers:
    - { kind: flake, rate: 6, speed: [0.5, 1], spread: 180, box: [0.4, 0.3, 0.4], colors: [[0.05, 0.05, 0.05]], radius: [0.015, 0.022],
        life: [3, 5], drag: 0.5, rise: 0, flutter: 0.2, shape: disc, turbulence: 1.8, turbulenceSize: 0.6, attract: 1.5 }
ground_fog:
  description: "Low fog creeping over the ground round its spot (start() it)"
  layers:
    - { kind: smoke, gpu: true, rate: 12, speed: [0.05, 0.2], spread: 90, box: [5, 0.1, 5], colors: [[0.9, 0.92, 0.95]], radius: [1.2, 2],
        growth: 0.2, opacity: 0.4, life: [8, 12], drag: 0.4, rise: 0, turbulence: 0.25, turbulenceSize: 6 }
ground_slam:
  description: "A heavy hit on the ground: a ring of force, chunks of earth and a wall of dust"
  layers:
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[2, 1.8, 1.4]], radius: [0.3, 0.3], growth: 7, life: [0.45, 0.45], thickness: 0.25 }
    - { kind: flake, collide: true, count: 24, speed: [3, 7], spread: 40, up: true, colors: [[0.4, 0.31, 0.22], [0.5, 0.45, 0.38]],
        radius: [0.04, 0.1], life: [1.5, 2.5], drag: 0.3, rise: -9.81, spin: [-8, 8], flip: [-10, 10], shape: shard }
    - { kind: smoke, count: 30, speed: [2.5, 4.5], spread: 88, up: true, colors: [[0.6, 0.53, 0.44]], brightness: 0.1, radius: [0.25, 0.4],
        growth: 1, opacity: 0.45, life: [1.2, 2], drag: 3, rise: 0.2 }
laser_hit:
  description: "A laser bolt hitting a surface: a hot red flash, sparks along the normal and a glowing ring"
  layers:
    - { kind: glow, count: 2, speed: [0, 0.3], colors: [[12, 1.5, 1]], radius: [0.15, 0.25], life: [0.08, 0.12] }
    - { kind: spark, count: 20, speed: [3, 7], spread: 40, colors: [[10, 2.5, 1.2]], radius: [0.008, 0.014], life: [0.15, 0.35],
        drag: 1, rise: -6, stretch: 0.04 }
    - { kind: ring, count: 1, speed: [0, 0], colors: [[6, 1, 0.6]], radius: [0.05, 0.05], growth: 2, life: [0.2, 0.2], thickness: 0.15 }
impact_bullet:
  description: "A bullet hitting a wall: a small flash, a jet of grit along the normal and a puff of dust"
  layers:
    - { kind: glow, count: 1, speed: [0, 0], colors: [[8, 5, 2]], radius: [0.06, 0.06], life: [0.04, 0.04] }
    - { kind: flake, collide: true, count: 12, speed: [3, 6], spread: 20, colors: [[0.5, 0.47, 0.42]], radius: [0.008, 0.02],
        life: [0.8, 1.4], drag: 0.4, rise: -9.81, spin: [-10, 10], flip: [-14, 14], shape: shard }
    - { kind: smoke, count: 5, speed: [1, 2.5], spread: 15, colors: [[0.68, 0.65, 0.6]], radius: [0.06, 0.1], growth: 0.5,
        opacity: 0.45, life: [0.6, 1], drag: 3 }
pollen:
  description: "Pollen and seeds drifting in warm light round their spot (start() it)"
  layers:
    - { kind: glow, gpu: true, rate: 30, speed: [0.05, 0.15], spread: 180, box: [3, 1, 3], colors: [[2.4, 2.2, 1.2]], radius: [0.025, 0.04],
        life: [6, 9], drag: 0.6, rise: 0.02, turbulence: 0.5, turbulenceSize: 2.5 }
loot_beam:
  description: "A beam of light over loot on the ground, sparkles rising in it and a ring at its foot (start() it)"
  layers:
    - { kind: glow, rate: 30, up: true, spread: 0, speed: [1.5, 2.5], box: [0.15, 0.05, 0.15], colors: [[4, 3.2, 1]], colorEnd: [1.5, 0.8, 0.2],
        radius: [0.03, 0.05], life: [1, 1.6], drag: 0.2, stretch: 0.2, trail: 0.25, trailWidth: 0.6 }
    - { kind: ring, rate: 0.8, speed: [0, 0], flat: true, colors: [[3, 2.4, 0.8]], radius: [0.15, 0.15], growth: 0.6, life: [1.2, 1.2], thickness: 0.12 }
pickup_collect:
  description: "Something picked up: a burst of sparkles upward, a ring and a soft flash"
  layers:
    - { kind: glow, count: 1, speed: [0, 0], colors: [[4, 4, 3]], radius: [0.35, 0.35], life: [0.15, 0.15], sizeOverLife: [0.6, 1.4] }
    - { kind: glow, count: 24, up: true, spread: 50, speed: [1.5, 3.5], colors: [[5, 4.5, 1.4], [3, 4.5, 6]], radius: [0.025, 0.045],
        life: [0.5, 0.9], drag: 2, rise: 1, trail: 0.15, trailWidth: 0.6 }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[3, 3, 2]], radius: [0.1, 0.1], growth: 2.5, life: [0.4, 0.4], thickness: 0.12 }
poison_cloud:
  description: "A green poison cloud bubbling and hanging low round its spot (start() it)"
  layers:
    - { kind: smoke, rate: 8, up: true, spread: 60, speed: [0.2, 0.5], jitter: 0.6, colors: [[0.35, 0.6, 0.2], [0.45, 0.7, 0.25]],
        radius: [0.35, 0.55], growth: 0.25, opacity: 0.35, life: [2.5, 3.5], drag: 1.5, rise: 0.1, turbulence: 0.3 }
    - { kind: flake, rate: 6, up: true, spread: 20, speed: [0.3, 0.6], jitter: 0.5, colors: [[0.55, 0.95, 0.3]], radius: [0.02, 0.04],
        opacity: 0.7, life: [0.8, 1.3], drag: 1, rise: 0.4, shape: disc, sizeOverLife: [0.4, 1, 1.4] }
crystal_shatter:
  description: "A crystal bursting into glowing blue shards and a cold flash"
  layers:
    - { kind: glow, count: 1, speed: [0, 0], colors: [[3, 6, 10]], radius: [0.5, 0.5], life: [0.12, 0.12] }
    - { kind: flake, collide: true, count: 30, speed: [3, 7], spread: 180, colors: [[0.45, 0.75, 1], [0.7, 0.9, 1], [0.35, 0.55, 0.95]],
        radius: [0.03, 0.07], opacity: 0.9, life: [1.5, 2.5], drag: 0.4, rise: -9.81, spin: [-12, 12], flip: [-16, 16], shape: shard }
    - { kind: glow, count: 14, speed: [1, 3], spread: 180, colors: [[2, 4, 8]], radius: [0.02, 0.04], life: [0.4, 0.8], drag: 2 }
slash_hit:
  description: "A blade hit: a fan of white streaks along the cut and a bright spark at the contact"
  layers:
    - { kind: spark, count: 18, speed: [5, 10], spread: 25, colors: [[6, 6, 7]], radius: [0.012, 0.02], life: [0.08, 0.16],
        drag: 4, stretch: 0.12 }
    - { kind: glow, count: 2, speed: [0, 0], colors: [[8, 8, 9]], radius: [0.1, 0.16], life: [0.05, 0.08] }
steam_vent:
  description: "A hissing jet of steam out of a pipe or vent, along the normal (start() it)"
  layers:
    - { kind: smoke, rate: 40, speed: [4, 6], spread: 6, colors: [[0.96, 0.96, 0.98]], radius: [0.05, 0.08], growth: 0.9,
        opacity: 0.4, life: [0.8, 1.2], drag: 2.2, rise: 1.2 }
glow_orb:
  description: "A floating orb of light with a soft pulse (a wisp, a lamp spirit) (start() and move() it)"
  layers:
    - { kind: glow, rate: 12, speed: [0, 0], follow: 1, colors: [[3, 4, 6]], radius: [0.12, 0.16], life: [0.4, 0.4],
        sizeOverLife: [0.8, 1.1, 0.8] }
    - { kind: glow, rate: 10, speed: [0.1, 0.3], spread: 180, colors: [[2, 3, 5]], radius: [0.015, 0.025], life: [0.6, 1], drag: 1, rise: 0.3 }
swirl:
  description: "Sparkles spiralling in toward their spot (charging up a spell) (start() it)"
  layers:
    - { kind: glow, rate: 40, speed: [0, 0.2], box: [0.8, 0.4, 0.8], colors: [[3, 2, 7], [2, 4, 7]], radius: [0.025, 0.04], life: [0.8, 1.2],
        drag: 0.5, vortex: 4, attract: 4, trail: 0.2, trailWidth: 0.6 }
portal:
  description: "A swirling portal standing on its spot: a ring of light, sparks drawn into its middle, mist at its foot (start() it)"
  layers:
    - { kind: ring, rate: 2, speed: [0, 0], colors: [[2.5, 1.5, 6]], radius: [0.9, 0.9], growth: -0.6, life: [1, 1], thickness: 0.08 }
    - { kind: glow, rate: 60, speed: [0, 0.1], box: [0.9, 0.9, 0.05], colors: [[3, 1.6, 7], [1.6, 2.5, 7]], radius: [0.02, 0.035],
        life: [0.8, 1.1], drag: 0.6, vortex: 3, attract: 3 }
    - { kind: smoke, rate: 5, up: true, spread: 40, speed: [0.1, 0.3], box: [0.6, 0.05, 0.2], colors: [[0.45, 0.35, 0.7]], radius: [0.3, 0.45],
        growth: 0.2, opacity: 0.25, life: [2, 3], drag: 1, rise: 0.1 }
sparkle_trail:
  description: "Sparkles left behind something moving (a wand, a pickup flying to the HUD): start() it and move() it along"
  layers:
    - { kind: glow, rate: 90, speed: [0, 0.3], spread: 180, colors: [[5, 4.5, 2], [3, 4, 6]], radius: [0.06, 0.1], life: [0.5, 0.9],
        drag: 1.5, rise: -0.6, sizeOverLife: [1, 0.6, 0] }
    # G887 r3 (Windows: small): a few stars in the trail
    - { kind: flake, rate: 8, speed: [0, 0.3], spread: 180, colors: [[1, 0.9, 0.3]], radius: [0.04, 0.06], life: [0.5, 0.8], drag: 1.5,
        rise: -0.6, spin: [-3, 3], shape: star }
water_drip:
  description: "Drops falling from a leak, each splashing where it lands (start() it under the leak)"
  layers:
    # G887 r3 (Windows: nearly invisible): bigger, brighter drops, more of them
    - { kind: flake, rate: 5, speed: [0, 0.05], colors: [[0.8, 0.9, 1]], radius: [0.035, 0.05], opacity: 0.95, life: [0.6, 0.6],
        drag: 0, rise: -9.81, shape: disc, onDeath: splash_small }
splash_small:
  description: "A small splash: a few droplets and a ripple (a drip landing, a footstep in a puddle)"
  layers:
    - { kind: flake, count: 10, up: true, speed: [0.8, 1.6], spread: 35, colors: [[0.8, 0.9, 1]], radius: [0.018, 0.03],
        opacity: 0.85, life: [0.3, 0.5], drag: 0.2, rise: -9.81, shape: disc }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[0.6, 0.75, 0.9]], radius: [0.04, 0.04], growth: 0.9, life: [0.6, 0.6], thickness: 0.18 }
wind_gust:
  description: "A gust of wind: faint streaks and a few leaves blown along the normal across the spot (start() it)"
  layers:
    - { kind: spark, rate: 14, speed: [6, 9], spread: 4, box: [0.1, 1, 2], colors: [[0.75, 0.78, 0.82]], radius: [0.015, 0.024], life: [0.4, 0.7],
        drag: 0, rise: 0, stretch: 0.25, opacityOverLife: [0, 1, 0] }
    - { kind: flake, rate: 2, speed: [4, 6], spread: 10, box: [0.1, 0.8, 2], colors: [[0.5, 0.55, 0.2], [0.7, 0.45, 0.15]], radius: [0.03, 0.05],
        life: [1, 1.6], drag: 0.6, rise: -1, spin: [-4, 4], flip: [-8, 8], flutter: 0.6, shape: shard }
nuke:
  description: "A huge blast: a white flash, a fireball rising into a mushroom of smoke, and a shockwave along the ground (scale it)"
  layers:
    - { kind: glow, count: 1, speed: [0, 0], colors: [[30, 28, 22]], radius: [6, 6], life: [0.25, 0.25] }
    - { kind: glow, count: 30, up: true, spread: 25, speed: [3, 6], jitter: 1.5, colors: [[10, 5, 1.6]], colorEnd: [2, 0.4, 0.06],
        radius: [1.5, 2.5], growth: 1, life: [1.2, 2], drag: 1, rise: 3 }
    - { kind: ring, count: 1, speed: [0, 0], flat: true, colors: [[5, 4, 3]], radius: [1, 1], growth: 30, life: [1, 1], thickness: 0.2 }
    - { kind: smoke, count: 40, delay: 0.3, up: true, spread: 20, speed: [4, 8], jitter: 1.5, colors: [[0.3, 0.27, 0.25]], colorEnd: [0.55, 0.53, 0.5],
        radius: [1.5, 2.5], growth: 1.5, opacity: 0.7, life: [6, 9], drag: 0.6, rise: 0.4 }
    - { kind: smoke, count: 30, delay: 0.1, speed: [8, 14], spread: 88, up: true, colors: [[0.55, 0.5, 0.45]], radius: [1, 1.8], growth: 1.5,
        opacity: 0.5, life: [2.5, 4], drag: 1.2, rise: 0.1 }
fire_blue:
  description: "A blue magic flame that keeps burning (start() it)"
  layers:
    - { kind: glow, flame: 1.9, rate: 18, speed: [0.1, 0.4], spread: 18, up: true, jitter: 0.1,
        colors: [[0.03, 0.2, 1.5]], colorEnd: [0.01, 0.04, 0.55], radius: [0.11, 0.18], growth: -0.08, life: [0.5, 0.8], drag: 2.5, rise: 1.2 }
    - { kind: glow, rate: 4, speed: [0.5, 1.2], spread: 25, up: true, jitter: 0.1, colors: [[0.8, 2, 8]], radius: [0.01, 0.016],
        life: [0.8, 1.4], drag: 0.5, rise: 1 }
bonfire:
  description: "A big bonfire: tall flames, a rush of embers and a thick smoke plume (start() it)"
  layers:
    - { kind: glow, flame: 2.2, rate: 30, speed: [0.3, 0.8], spread: 20, up: true, jitter: 0.45,
        colors: [[0.8, 0.3, 0.06]], colorEnd: [0.4, 0.07, 0.01], radius: [0.35, 0.55], growth: -0.15, life: [0.7, 1.1], drag: 2, rise: 1.8 }
    - { kind: glow, flame: 1.5, rate: 14, speed: [0, 0.1], spread: 10, up: true, jitter: 0.4,
        colors: [[0.65, 0.26, 0.05]], colorEnd: [0.44, 0.14, 0.02], radius: [0.4, 0.55], life: [0.3, 0.5], drag: 4, rise: 0.3 }
    - { kind: spark, rate: 14, speed: [1.5, 3], spread: 30, up: true, jitter: 0.4, colors: [[5, 1.6, 0.3]], radius: [0.01, 0.018],
        life: [1.5, 2.8], drag: 0.4, rise: 1.5, stretch: 0.05, turbulence: 0.8 }
    - { kind: smoke, rate: 6, delay: 0.5, speed: [0.8, 1.4], spread: 15, up: true, jitter: 0.3, colors: [[0.22, 0.21, 0.2]], colorEnd: [0.45, 0.45, 0.45],
        radius: [0.4, 0.6], growth: 0.7, opacity: 0.45, life: [4, 6], drag: 0.8, rise: 0.8 }
smoke_puff:
  description: "A quick grey puff (an engine starting, a chimney cough, a door slammed on dust)"
  layers:
    - { kind: smoke, count: 8, speed: [0.6, 1.4], spread: 30, colors: [[0.55, 0.55, 0.56]], radius: [0.15, 0.25], growth: 0.6,
        opacity: 0.55, life: [1, 1.6], drag: 2.5, rise: 0.5 }
)YAML";

ParticleEffects::Kind kindOf(const std::string& s, bool& ok) {
    ok = true;
    if (s == "smoke") return ParticleEffects::Kind::Smoke;
    if (s == "spark") return ParticleEffects::Kind::Spark;
    if (s == "glow") return ParticleEffects::Kind::Glow;
    if (s == "flake") return ParticleEffects::Kind::Flake;
    if (s == "ring") return ParticleEffects::Kind::Ring;
    ok = false;
    return ParticleEffects::Kind::Smoke;
}

// Numbers go through datafile::as/number: YAML hands "0.900000", "9e-1" and
// "-.5" over as text (khy/DataFile.h), and a bad value is an error with its
// file and line (datafile::BadValue), never a silent 0 (task 160).
ParticleLibrary::Range rangeOf(const nlohmann::json& j) {
    if (j.is_array() && j.size() == 2) return { datafile::as<float>(j[0]), datafile::as<float>(j[1]) };
    if (j.is_array()) throw datafile::BadValue(&j, "must be one number or [min, max]");
    const float v = datafile::as<float>(j);
    return { v, v };
}

bool vec3Of(const nlohmann::json& j, glm::vec3& out) {
    if (!j.is_array() || j.size() != 3) return false;
    for (int i = 0; i < 3; ++i) out[i] = datafile::as<float>(j[static_cast<size_t>(i)]);
    return true;
}

float number(const nlohmann::json& layer, const char* key, float fallback) { return datafile::number<float>(layer, key, fallback); }

bool parseLayer(const nlohmann::json& j, ParticleLibrary::Layer& l, std::string& error) {
    if (!j.is_object()) {
        error = "a layer must be a map";
        return false;
    }
    bool ok = true;
    l.kind = kindOf(j.value("kind", std::string("smoke")), ok);
    if (!ok) {
        error = "unknown kind '" + j.value("kind", std::string()) + "' (smoke, spark, glow, flake or ring)";
        return false;
    }
    l.count = number(j, "count", 0.0f);
    l.rate = number(j, "rate", 0.0f);
    if (l.count <= 0.0f && l.rate <= 0.0f) {
        error = "a layer needs a count (a burst) or a rate (a stream)";
        return false;
    }
    l.duration = number(j, "duration", 0.0f);
    l.delay = number(j, "delay", 0.0f);
    if (j.contains("speed")) l.speed = rangeOf(j["speed"]);
    l.spread = number(j, "spread", l.spread);
    l.up = j.value("up", false);
    l.inherit = number(j, "inherit", 0.0f);
    l.follow = number(j, "follow", 0.0f);
    l.sway = std::clamp(number(j, "sway", 0.0f), 0.0f, 10.0f);
    l.waver = number(j, "waver", 0.0f);
    if (l.waver < 0.0f || l.waver > 1.0f) {
        error = "waver must be 0 to 1 (m the flame's tip wavers side to side)";
        return false;
    }
    if (l.follow < 0.0f || l.follow > 1.0f) {
        error = "follow must be 0 to 1 (how much of the emitter's moves its particles take)";
        return false;
    }
    l.jitter = number(j, "jitter", 0.0f);
    if (j.contains("box") && !vec3Of(j["box"], l.box)) {
        error = "box must be [x, y, z]";
        return false;
    }
    if (j.contains("offset") && !vec3Of(j["offset"], l.offset)) {
        error = "offset must be [x, y, z]";
        return false;
    }
    if (j.contains("colors")) {
        l.colors.clear();
        for (const nlohmann::json& c : j["colors"]) {
            glm::vec3 v;
            if (!vec3Of(c, v)) {
                error = "colors must be a list of [r, g, b]";
                return false;
            }
            l.colors.push_back(v);
        }
        if (l.colors.empty()) l.colors.push_back(glm::vec3(0.8f));
    } else if (j.contains("color")) {
        glm::vec3 v;
        if (!vec3Of(j["color"], v)) {
            error = "color must be [r, g, b]";
            return false;
        }
        l.colors = { v };
    }
    if (j.contains("colorEnd") && !vec3Of(j["colorEnd"], l.colorEnd)) {
        error = "colorEnd must be [r, g, b]";
        return false;
    }
    l.brightness = number(j, "brightness", 0.0f);
    if (j.contains("radius")) l.radius = rangeOf(j["radius"]);
    l.growth = number(j, "growth", 0.0f);
    l.opacity = number(j, "opacity", 1.0f);
    if (j.contains("life")) l.life = rangeOf(j["life"]);
    l.drag = number(j, "drag", l.drag);
    l.rise = number(j, "rise", 0.0f);
    if (j.contains("spin")) l.spin = rangeOf(j["spin"]);
    if (j.contains("flip")) l.flip = rangeOf(j["flip"]);
    l.flutter = number(j, "flutter", 0.0f);
    l.stretch = number(j, "stretch", l.stretch);
    l.thickness = number(j, "thickness", l.thickness);
    const std::string shape = j.value("shape", std::string("square"));
    if (shape == "square") l.shape = ParticleEffects::Shape::Square;
    else if (shape == "disc") l.shape = ParticleEffects::Shape::Disc;
    else if (shape == "shard") l.shape = ParticleEffects::Shape::Shard;
    else if (shape == "star") l.shape = ParticleEffects::Shape::Star;
    else {
        error = "unknown shape '" + shape + "' (square, disc, shard or star)";
        return false;
    }
    l.flat = j.value("flat", false);
    // ENG-G18: curves, forces, collisions, sub-effects.
    auto keys = [&](const char* key, std::vector<float>& out) {
        if (!j.contains(key)) return true;
        const nlohmann::json& a = j[key];
        if (!a.is_array() || a.empty() || a.size() > 16) return false;
        for (const nlohmann::json& v : a) out.push_back(datafile::as<float>(v));
        return true;
    };
    if (!keys("sizeOverLife", l.sizeOverLife)) {
        error = "sizeOverLife must be a list of 1 to 16 numbers";
        return false;
    }
    if (!keys("opacityOverLife", l.opacityOverLife)) {
        error = "opacityOverLife must be a list of 1 to 16 numbers";
        return false;
    }
    if (j.contains("colorOverLife")) {
        const nlohmann::json& a = j["colorOverLife"];
        bool good = a.is_array() && !a.empty() && a.size() <= 16;
        for (size_t i = 0; good && i < a.size(); ++i) {
            glm::vec3 v;
            good = vec3Of(a[i], v);
            l.colorOverLife.push_back(v);
        }
        if (!good) {
            error = "colorOverLife must be a list of 1 to 16 [r, g, b]";
            return false;
        }
    }
    l.vortex = number(j, "vortex", 0.0f);
    l.attract = number(j, "attract", 0.0f);
    l.collide = j.value("collide", false);
    // ENG-F11: swirling air.
    l.turbulence = number(j, "turbulence", 0.0f);
    l.turbulenceSize = number(j, "turbulenceSize", 2.0f);
    if (l.turbulenceSize <= 0.0f) {
        error = "turbulenceSize must be above 0 (m)";
        return false;
    }
    if (j.contains("onDeath")) {
        if (!j["onDeath"].is_string() || j["onDeath"].get<std::string>().empty()) {
            error = "onDeath must be the name of an effect";
            return false;
        }
        l.onDeath = j["onDeath"].get<std::string>();
    }
    // Task 203: a glow drawn as a tongue of flame, this many times as tall as wide (0: round).
    l.flame = number(j, "flame", 0.0f);
    if (l.flame != 0.0f && (l.flame < 1.0f || l.flame > 8.0f)) {
        error = "flame must be 0 (a round glow) or 1 to 8 (a tongue of flame that many times as tall as it is wide)";
        return false;
    }
    if (l.flame > 0.0f && l.kind != ParticleEffects::Kind::Glow) {
        error = "flame is for glow layers (a tongue of flame is light)";
        return false;
    }
    // Row "mesh and textured-card particle kinds": a model or a picture from an asset pack.
    for (const char* key : { "model", "texture" }) {
        if (!j.contains(key)) continue;
        if (!j[key].is_string() || j[key].get<std::string>().empty()) {
            error = std::string(key) + " must be the name of an asset (a model or a picture in the game's packs)";
            return false;
        }
        (key[0] == 'm' ? l.model : l.texture) = j[key].get<std::string>();
    }
    if (!l.model.empty() && l.kind != ParticleEffects::Kind::Flake) {
        error = "model is for flake layers (a model tumbles and settles as a flake does)";
        return false;
    }
    if (!l.texture.empty() && l.model.empty() && l.kind != ParticleEffects::Kind::Flake && l.kind != ParticleEffects::Kind::Smoke) {
        error = "texture is for smoke or flake layers (a picture on a card; sparks, glows and rings are light)";
        return false;
    }
    // ENG-F11: trails and ribbons.
    l.trail = number(j, "trail", 0.0f);
    l.trailWidth = number(j, "trailWidth", 1.0f);
    l.ribbon = j.value("ribbon", false);
    if (l.trail < 0.0f || l.trail > 10.0f) {
        error = "trail must be 0 to 10 (seconds of its path)";
        return false;
    }
    if (l.trailWidth <= 0.0f) {
        error = "trailWidth must be above 0 (times the radius)";
        return false;
    }
    if (l.ribbon && l.count > 0.0f && l.rate <= 0.0f) {
        error = "a ribbon joins a stream's particles: give it a rate, not a count";
        return false;
    }
    l.gpu = j.value("gpu", false);
    if (l.gpu) {
        // ENG-F11: attract, turbulence and collide are stepped on the GPU (collide: off the last frame's depth).
        const char* cpuOnly = !l.onDeath.empty() ? "onDeath"
                            : !l.sizeOverLife.empty() ? "sizeOverLife" : !l.colorOverLife.empty() ? "colorOverLife"
                            : !l.opacityOverLife.empty() ? "opacityOverLife" : l.ribbon ? "ribbon" : l.flame > 0.0f ? "flame"
                            : !l.model.empty() ? "model" : !l.texture.empty() ? "texture" : nullptr;
        if (cpuOnly) {
            error = std::string("a gpu layer can't use ") + cpuOnly + " (only the CPU does that): drop gpu or " + cpuOnly;
            return false;
        }
    }
    return true;
}

} // namespace

ParticleLibrary::ParticleLibrary(ParticleSim& sim, uint32_t seed) : m_sim(sim), m_rng(seed ? seed : 1u) {
    nlohmann::json builtIn;
    std::string error;
    if (!datafile::parse(kBuiltIn, datafile::Format::Yaml, builtIn, &error) || !add(builtIn, &error))
        log::get("Particles")->error("built-in particle effects: {}", error);
    if constexpr (dev::kEnabled) editor::watch::addLibrary(this, &m_sim); // the editor's scene tree (khy/EditorWatch.h)
    {
        std::lock_guard<std::mutex> lock(editsRegistry().mutex);
        editsRegistry().libraries.push_back(this);
    }
    applyEditsTo({});
}

ParticleLibrary::~ParticleLibrary() {
    if constexpr (dev::kEnabled) editor::watch::removeLibrary(this);
    Edits& r = editsRegistry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.libraries.erase(std::remove(r.libraries.begin(), r.libraries.end(), this), r.libraries.end());
}

void ParticleLibrary::setEdits(std::shared_ptr<const nlohmann::json> edits) {
    Edits& r = editsRegistry();
    std::vector<ParticleLibrary*> libraries;
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        r.edits = std::move(edits);
        libraries = r.libraries;
    }
    for (ParticleLibrary* l : libraries) l->applyEditsTo({});
}

bool ParticleLibrary::setEffect(const std::string& name, const nlohmann::json& effect, std::string* error) {
    if (name.empty()) {
        if (error) *error = "an effect needs a name";
        return false;
    }
    if (!validate(nlohmann::json{ { name, effect } }, error)) return false;
    auto next = std::make_shared<nlohmann::json>();
    if (const auto now = edits(); now && now->is_object()) *next = *now;
    (*next)[name] = nlohmann::json{ { "effect", effect } };
    setEdits(std::move(next));
    return true;
}

void ParticleLibrary::dropEdit(const std::string& name) {
    const auto now = edits();
    if (!now || !now->is_object() || !now->contains(name)) return;
    auto next = std::make_shared<nlohmann::json>(*now);
    next->erase(name);
    setEdits(std::move(next));
}

std::shared_ptr<const nlohmann::json> ParticleLibrary::edits() {
    Edits& r = editsRegistry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.edits;
}

void ParticleLibrary::applyEditsTo(const std::vector<std::string>& names) {
    const std::shared_ptr<const nlohmann::json> all = edits();
    if (!all || !all->is_object()) return;
    std::map<std::string, Effect> whole; // {"effect": {...}}: the editor's own version of the whole effect
    for (auto it = all->begin(); it != all->end(); ++it) {
        if (!names.empty() && std::find(names.begin(), names.end(), it.key()) == names.end()) continue;
        if (it.value().is_object() && it.value().contains("effect")) {
            std::map<std::string, Effect> one;
            std::string why;
            if (parseEffects(nlohmann::json{ { it.key(), it.value()["effect"] } }, one, &why)) whole.merge(one);
            else log::get("Particles")->warn("editor effect '{}' not used: {}", it.key(), why);
            continue;
        }
        if (auto e = m_effects.find(it.key()); e != m_effects.end()) applyEdits(e->second, it.value());
    }
    install(whole);
}

nlohmann::json ParticleLibrary::toJson(const Effect& effect) {
    auto vec = [](const glm::vec3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); };
    auto range = [](const Range& r) { return r.min == r.max ? nlohmann::json(r.min) : nlohmann::json::array({ r.min, r.max }); };
    static constexpr const char* kKinds[] = { "smoke", "spark", "glow", "flake", "ring" };
    static constexpr const char* kShapes[] = { "square", "disc", "shard", "star" };
    const Layer d; // the defaults: left out
    nlohmann::json layers = nlohmann::json::array();
    for (const Layer& l : effect.layers) {
        nlohmann::json j = nlohmann::json::object();
        j["kind"] = kKinds[std::clamp(int(l.kind), 0, 4)];
        if (l.count > 0.0f) j["count"] = l.count;
        if (l.rate > 0.0f) j["rate"] = l.rate;
        if (l.duration != 0.0f) j["duration"] = l.duration;
        if (l.delay != 0.0f) j["delay"] = l.delay;
        j["speed"] = range(l.speed);
        j["spread"] = l.spread;
        if (l.up) j["up"] = true;
        if (l.inherit != 0.0f) j["inherit"] = l.inherit;
        if (l.follow != 0.0f) j["follow"] = l.follow;
        if (l.sway != 0.0f) j["sway"] = l.sway;
        if (l.waver != 0.0f) j["waver"] = l.waver;
        if (l.jitter != 0.0f) j["jitter"] = l.jitter;
        if (l.box != glm::vec3(0.0f)) j["box"] = vec(l.box);
        if (l.offset != glm::vec3(0.0f)) j["offset"] = vec(l.offset);
        nlohmann::json colors = nlohmann::json::array();
        for (const glm::vec3& c : l.colors) colors.push_back(vec(c));
        j["colors"] = std::move(colors);
        if (l.colorEnd != d.colorEnd) j["colorEnd"] = vec(l.colorEnd);
        if (l.brightness != 0.0f) j["brightness"] = l.brightness;
        j["radius"] = range(l.radius);
        if (l.growth != 0.0f) j["growth"] = l.growth;
        if (l.opacity != 1.0f) j["opacity"] = l.opacity;
        j["life"] = range(l.life);
        j["drag"] = l.drag;
        if (l.rise != 0.0f) j["rise"] = l.rise;
        if (l.spin.min != 0.0f || l.spin.max != 0.0f) j["spin"] = range(l.spin);
        if (l.flip.min != 0.0f || l.flip.max != 0.0f) j["flip"] = range(l.flip);
        if (l.flutter != 0.0f) j["flutter"] = l.flutter;
        if (l.stretch != d.stretch) j["stretch"] = l.stretch;
        if (l.thickness != d.thickness) j["thickness"] = l.thickness;
        if (l.shape != d.shape) j["shape"] = kShapes[std::clamp(int(l.shape), 0, 3)];
        if (l.flat) j["flat"] = true;
        if (!l.sizeOverLife.empty()) j["sizeOverLife"] = l.sizeOverLife;
        if (!l.opacityOverLife.empty()) j["opacityOverLife"] = l.opacityOverLife;
        if (!l.colorOverLife.empty()) {
            nlohmann::json keys = nlohmann::json::array();
            for (const glm::vec3& c : l.colorOverLife) keys.push_back(vec(c));
            j["colorOverLife"] = std::move(keys);
        }
        if (l.vortex != 0.0f) j["vortex"] = l.vortex;
        if (l.attract != 0.0f) j["attract"] = l.attract;
        if (l.collide) j["collide"] = true;
        if (l.turbulence != 0.0f) j["turbulence"] = l.turbulence;
        if (l.turbulenceSize != d.turbulenceSize) j["turbulenceSize"] = l.turbulenceSize;
        if (!l.onDeath.empty()) j["onDeath"] = l.onDeath;
        if (l.flame != 0.0f) j["flame"] = l.flame;
        if (!l.model.empty()) j["model"] = l.model;
        if (!l.texture.empty()) j["texture"] = l.texture;
        if (l.trail != 0.0f) j["trail"] = l.trail;
        if (l.trailWidth != d.trailWidth) j["trailWidth"] = l.trailWidth;
        if (l.ribbon) j["ribbon"] = true;
        if (l.gpu) j["gpu"] = true;
        layers.push_back(std::move(j));
    }
    nlohmann::json out = nlohmann::json::object();
    if (!effect.description.empty()) out["description"] = effect.description;
    out["layers"] = std::move(layers);
    return out;
}

nlohmann::json ParticleLibrary::editsOf(const Effect& effect) {
    auto range = [](const Range& r) { return nlohmann::json::array({ r.min, r.max }); };
    nlohmann::json layers = nlohmann::json::array();
    for (const Layer& l : effect.layers) {
        nlohmann::json j;
        j["kind"] = int(l.kind);
        j["count"] = l.count;
        j["rate"] = l.rate;
        j["duration"] = l.duration;
        j["delay"] = l.delay;
        j["speed"] = range(l.speed);
        j["spread"] = l.spread;
        j["radius"] = range(l.radius);
        j["growth"] = l.growth;
        j["life"] = range(l.life);
        if (!l.colors.empty()) j["color"] = nlohmann::json::array({ l.colors[0].x, l.colors[0].y, l.colors[0].z });
        j["opacity"] = l.opacity;
        j["drag"] = l.drag;
        j["rise"] = l.rise;
        j["turbulence"] = l.turbulence;
        j["flame"] = l.flame;
        layers.push_back(std::move(j));
    }
    return nlohmann::json{ { "layers", std::move(layers) } };
}

void ParticleLibrary::applyEdits(Effect& effect, const nlohmann::json& patch) {
    if (!patch.is_object() || !patch.contains("layers") || !patch["layers"].is_array()) return;
    const nlohmann::json& layers = patch["layers"];
    for (size_t i = 0; i < layers.size() && i < effect.layers.size(); ++i) {
        const nlohmann::json& j = layers[i];
        if (!j.is_object()) continue;
        Layer& l = effect.layers[i];
        auto num = [&](const char* key, float& to) {
            if (auto f = j.find(key); f != j.end() && f->is_number()) to = f->get<float>();
        };
        auto range = [&](const char* key, Range& to) {
            if (auto f = j.find(key); f != j.end() && f->is_array() && f->size() == 2 && (*f)[0].is_number() && (*f)[1].is_number()) {
                to.min = (*f)[0].get<float>();
                to.max = std::max(to.min, (*f)[1].get<float>());
            }
        };
        if (auto f = j.find("kind"); f != j.end() && f->is_number_integer())
            l.kind = ParticleEffects::Kind(std::clamp(f->get<int>(), 0, ParticleSim::kKindCount - 1));
        num("count", l.count);
        num("rate", l.rate);
        num("duration", l.duration);
        num("delay", l.delay);
        range("speed", l.speed);
        num("spread", l.spread);
        range("radius", l.radius);
        num("growth", l.growth);
        range("life", l.life);
        if (auto f = j.find("color"); f != j.end() && f->is_array() && f->size() == 3 && (*f)[0].is_number() && (*f)[1].is_number() && (*f)[2].is_number()) {
            const glm::vec3 c((*f)[0].get<float>(), (*f)[1].get<float>(), (*f)[2].get<float>());
            if (l.colors.empty()) l.colors.push_back(c);
            else l.colors[0] = c;
        }
        num("opacity", l.opacity);
        num("drag", l.drag);
        num("rise", l.rise);
        num("turbulence", l.turbulence);
        num("flame", l.flame);
        if (l.kind != ParticleEffects::Kind::Glow || !(l.flame >= 1.0f)) l.flame = 0.0f; // round
        else l.flame = std::min(l.flame, 8.0f);
    }
}

void ParticleLibrary::finish(const Emitter& e, bool stopped) {
    if constexpr (!dev::kEnabled) return;
    if (e.chained || !e.effect) return;
    if (m_finished.size() >= kFinishedKept) m_finished.erase(m_finished.begin());
    m_finished.push_back({ e.id, e.name, e.spot, e.startedAt, m_clock, m_clock + longestLife(*e.effect), stopped });
}

float ParticleLibrary::longestLife(const Effect& effect) {
    float most = 0.0f;
    for (const Layer& l : effect.layers) most = std::max(most, l.life.max);
    return most;
}

ParticleLibrary::Effect* ParticleLibrary::editEffect(const std::string& name) {
    auto it = m_effects.find(name);
    return it == m_effects.end() ? nullptr : &it->second;
}

bool ParticleLibrary::load(const std::filesystem::path& file, std::string* error) {
    std::string text;
    std::filesystem::path used;
    bool there = false;
    if (!datafile::readText(file, text, &there, &used)) {
        if (error) *error = there ? "can't read " + used.string() : "no " + file.string();
        return false;
    }
    nlohmann::json data;
    std::string e;
    if (!datafile::parseAny(text, data, &e)) {
        if (error) *error = used.string() + ": " + e;
        return false;
    }
    std::map<std::string, Effect> parsed;
    if (!parseEffects(data, parsed, &e, used, text)) {
        if (error) *error = e; // already starts with file:line
        return false;
    }
    commit(parsed);
    return true;
}

bool ParticleLibrary::parseEffects(const nlohmann::json& effects, std::map<std::string, Effect>& out, std::string* error,
                                   const std::filesystem::path& file, const std::string& text) {
    // "file:line: " for a value inside `effects`; "" when there's no file.
    auto at = [&](const nlohmann::json* node) {
        if (file.empty()) return std::string();
        const int line = text.empty() ? 0 : datafile::lineOf(text, datafile::pathOf(effects, node));
        return file.string() + (line > 0 ? ":" + std::to_string(line) : std::string()) + ": ";
    };
    if (!effects.is_object()) {
        if (error) *error = at(nullptr) + "expected a map of effect name -> effect";
        return false;
    }
    for (auto it = effects.begin(); it != effects.end(); ++it) {
        const nlohmann::json& j = it.value();
        Effect e;
        std::string why;
        const nlohmann::json* where = &j;
        const nlohmann::json* layers = j.is_object() && j.contains("layers") ? &j["layers"] : nullptr;
        if (!layers || !layers->is_array() || layers->empty()) why = "needs a list of layers";
        try {
            if (j.is_object()) e.description = j.value("description", std::string());
            if (why.empty() && layers)
                for (const nlohmann::json& lj : *layers) {
                    Layer l;
                    where = &lj;
                    if (!parseLayer(lj, l, why)) break;
                    e.layers.push_back(std::move(l));
                }
        } catch (const datafile::BadValue& bad) {
            if (error) *error = datafile::describe(bad, effects, file, text); // the path names the effect
            return false;
        } catch (const nlohmann::json::exception& bad) { // "kind: 3", "up: 1": the wrong type for a word or a switch
            why = std::string("a value of the wrong type: ") + bad.what();
        }
        if (!why.empty()) {
            if (error) *error = at(where) + "effect '" + it.key() + "': " + why;
            return false;
        }
        out[it.key()] = std::move(e);
    }
    return true;
}

bool ParticleLibrary::validate(const nlohmann::json& effects, std::string* error) {
    std::map<std::string, Effect> scratch;
    return parseEffects(effects, scratch, error);
}

const char* ParticleLibrary::builtInYaml() { return kBuiltIn; }

bool ParticleLibrary::add(const nlohmann::json& effects, std::string* error) {
    std::map<std::string, Effect> parsed;
    if (!parseEffects(effects, parsed, error)) return false; // all or nothing
    commit(parsed);
    return true;
}

void ParticleLibrary::commit(std::map<std::string, Effect>& parsed) {
    std::vector<std::string> names;
    names.reserve(parsed.size());
    for (const auto& [name, e] : parsed) names.push_back(name);
    install(parsed);
    applyEditsTo(names); // the editor's saved changes stay on an effect the game loads again
}

void ParticleLibrary::install(std::map<std::string, Effect>& parsed) {
    // Replacing one in use: emitters keep a pointer to the map's entry,
    // which stays; their per-layer counters are resized in update().
    for (auto& [name, e] : parsed) {
        for (Layer& l : e.layers) {
            if (!l.sizeOverLife.empty() || !l.colorOverLife.empty() || !l.opacityOverLife.empty())
                l.curve = m_sim.addCurve({ l.sizeOverLife, l.colorOverLife, l.opacityOverLife });
            if (!l.model.empty() || !l.texture.empty()) l.look = m_sim.addLook({ l.model, l.texture });
            if (!l.onDeath.empty()) {
                auto it = std::find(m_deathNames.begin(), m_deathNames.end(), l.onDeath);
                if (it == m_deathNames.end()) it = m_deathNames.insert(m_deathNames.end(), l.onDeath);
                l.death = static_cast<uint16_t>(it - m_deathNames.begin() + 1);
            }
        }
        m_effects[name] = std::move(e);
    }
}

std::vector<std::string> ParticleLibrary::names() const {
    std::vector<std::string> out;
    out.reserve(m_effects.size());
    for (const auto& [name, e] : m_effects) out.push_back(name);
    return out;
}

bool ParticleLibrary::has(const std::string& name) const { return m_effects.count(name) != 0; }

const ParticleLibrary::Effect* ParticleLibrary::effect(const std::string& name) const {
    auto it = m_effects.find(name);
    return it == m_effects.end() ? nullptr : &it->second;
}

std::string ParticleLibrary::description(const std::string& name) const {
    const Effect* e = effect(name);
    return e ? e->description : std::string();
}

bool ParticleLibrary::looping(const std::string& name) const {
    const Effect* e = effect(name);
    if (!e) return false;
    return std::any_of(e->layers.begin(), e->layers.end(), [](const Layer& l) { return l.rate > 0.0f && l.duration <= 0.0f; });
}

bool ParticleLibrary::play(const std::string& name, const Spot& spot) {
    const Effect* e = effect(name);
    if (!e) return false;
    // A one-shot emitter: lives until its last layer is done.
    float ends = 0.0f;
    for (const Layer& l : e->layers) ends = std::max(ends, l.delay + (l.rate > 0.0f ? (l.duration > 0.0f ? l.duration : 1.0f) : 0.0f));
    Emitter em;
    em.id = m_nextId++;
    if (m_nextId == 0) m_nextId = 1;
    em.effect = e;
    em.name = name;
    em.spot = spot;
    em.endsAt = ends;
    em.startedAt = m_clock;
    em.chained = m_chaining;
    m_emitters.push_back(std::move(em));
    update(0.0f); // the bursts with no delay go out now
    return true;
}

ParticleLibrary::EmitterId ParticleLibrary::start(const std::string& name, const Spot& spot) {
    const Effect* e = effect(name);
    if (!e) return 0;
    Emitter em;
    em.id = m_nextId++;
    if (m_nextId == 0) m_nextId = 1;
    em.effect = e;
    em.name = name;
    em.spot = spot;
    em.startedAt = m_clock;
    m_emitters.push_back(std::move(em));
    return m_emitters.back().id;
}

void ParticleLibrary::move(EmitterId id, const Spot& spot) {
    for (Emitter& e : m_emitters) {
        if (e.id != id) continue;
        // Task 133j: the layers that follow take their living particles along.
        if (std::any_of(e.effect->layers.begin(), e.effect->layers.end(), [](const Layer& l) { return l.follow > 0.0f && !l.gpu; }))
            m_sim.carry(e.id, spot.position - e.spot.position);
        e.spot = spot;
    }
}

void ParticleLibrary::stop(EmitterId id) {
    for (const Emitter& e : m_emitters)
        if (e.id == id) finish(e, true);
    m_emitters.erase(std::remove_if(m_emitters.begin(), m_emitters.end(), [id](const Emitter& e) { return e.id == id; }), m_emitters.end());
}

void ParticleLibrary::stopAll() {
    for (const Emitter& e : m_emitters) finish(e, true);
    m_emitters.clear();
}

float ParticleLibrary::random01() {
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return static_cast<float>(m_rng & 0xffffffu) / static_cast<float>(0x1000000);
}

void ParticleLibrary::emitLayer(const Layer& l, const Spot& spot, int count, uint32_t ribbon, uint32_t carrier) {
    const float s = spot.scale;
    const glm::vec3 axis = l.up ? glm::vec3(0.0f, 1.0f, 0.0f)
                                : (glm::length(spot.normal) > 1e-4f ? glm::normalize(spot.normal) : glm::vec3(0.0f, 1.0f, 0.0f));
    // Two directions across the axis, for the cone.
    const glm::vec3 helper = std::fabs(axis.y) > 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tx = glm::normalize(glm::cross(helper, axis)), ty = glm::cross(axis, tx);
    const float cosMax = std::cos(glm::radians(std::clamp(l.spread, 0.0f, 180.0f)));
    for (int i = 0; i < count; ++i) {
        ParticleEffects::Particle p;
        p.kind = l.kind;
        // A direction in the cone, evenly over its solid angle.
        const float cz = 1.0f - random01() * (1.0f - cosMax);
        const float sz = std::sqrt(std::max(0.0f, 1.0f - cz * cz));
        const float phi = random01() * 6.2831853f;
        const glm::vec3 dir = axis * cz + (tx * std::cos(phi) + ty * std::sin(phi)) * sz;
        glm::vec3 at = spot.position;
        if (l.jitter > 0.0f) {
            glm::vec3 r(random01() * 2.0f - 1.0f, random01() * 2.0f - 1.0f, random01() * 2.0f - 1.0f);
            at += r * (l.jitter * s);
        }
        if (l.box != glm::vec3(0.0f))
            at += glm::vec3(random01() * 2.0f - 1.0f, random01() * 2.0f - 1.0f, random01() * 2.0f - 1.0f) * l.box * s;
        at += l.offset * s;
        p.position = at;
        p.velocity = dir * pick(l.speed) * s + spot.velocity * l.inherit;
        glm::vec3 color = l.colors[std::min(l.colors.size() - 1, static_cast<size_t>(random01() * static_cast<float>(l.colors.size())))];
        if (l.brightness > 0.0f) color *= 1.0f + l.brightness * (random01() * 2.0f - 1.0f);
        p.color = color;
        p.colorEnd = l.colorEnd;
        p.radius = pick(l.radius) * s;
        p.growth = l.growth * s;
        p.opacity = l.opacity;
        p.life = std::max(0.01f, pick(l.life));
        p.drag = l.drag;
        p.rise = l.rise;
        p.spin = pick(l.spin);
        p.flip = pick(l.flip);
        p.flutter = l.flutter * s;
        p.stretch = l.stretch;
        p.thickness = l.thickness;
        p.floor = spot.floor;
        p.shape = l.shape;
        p.flat = l.flat;
        p.origin = spot.position;
        p.vortex = l.vortex * s;
        p.attract = l.attract * s;
        p.collide = l.collide;
        p.turbulence = l.turbulence * s;
        p.turbulenceSize = l.turbulenceSize * s;
        p.curve = l.curve;
        p.look = l.look;
        p.onDeath = l.death;
        p.angle = random01() * 6.2831853f;
        p.flipAngle = random01() * 6.2831853f;
        p.seed = random01();
        p.trail = l.trail;
        p.trailWidth = l.trailWidth;
        p.flame = l.flame;
        p.ribbon = l.ribbon ? ribbon : 0u;
        p.carrier = l.follow > 0.0f && !l.gpu ? carrier : 0u;
        p.follow = p.carrier ? l.follow : 0.0f;
        p.sway = p.carrier ? l.sway : 0.0f;
        p.waver = l.waver;
        if (p.kind == ParticleEffects::Kind::Ring && l.flat) p.position.y = std::max(p.position.y, spot.floor + 0.02f);
        if (l.gpu) m_sim.emitGpu(p);
        else m_sim.emit(p);
    }
}

bool ParticleLibrary::setHidden(EmitterId id, bool hidden) {
    for (Emitter& e : m_emitters)
        if (e.id == id) {
            e.hidden = hidden;
            return true;
        }
    return false;
}

void ParticleLibrary::update(float dt, const glm::vec3& wind) {
    m_clock += dt;
    for (Emitter& em : m_emitters) {
        const std::vector<Layer>& layers = em.effect->layers;
        em.owed.resize(layers.size(), 0.0f);
        em.burst.resize(layers.size(), false);
        const float was = em.age;
        em.age += dt;
        if (em.hidden) continue; // the editor's eye: time passes, nothing is emitted
        for (size_t i = 0; i < layers.size(); ++i) {
            const Layer& l = layers[i];
            if (em.age < l.delay) continue;
            if (l.count > 0.0f && !em.burst[i]) {
                em.burst[i] = true;
                emitLayer(l, em.spot, static_cast<int>(std::lround(l.count)), 0u, em.endsAt < 0.0f ? em.id : 0u);
            }
            if (l.rate <= 0.0f) continue;
            // A stream: as many as are due since the last frame (fractions carried over).
            const float from = std::max(was, l.delay);
            float until = em.age;
            if (em.endsAt >= 0.0f || l.duration > 0.0f) {
                const float length = l.duration > 0.0f ? l.duration : 1.0f;
                if (em.endsAt >= 0.0f) until = std::min(until, l.delay + length);
            }
            if (until <= from) continue;
            em.owed[i] += l.rate * std::max(0.0f, em.spot.rate) * (until - from);
            const int n = static_cast<int>(em.owed[i]);
            if (n > 0) {
                em.owed[i] -= static_cast<float>(n);
                emitLayer(l, em.spot, n, static_cast<uint32_t>(em.id) * 64u + static_cast<uint32_t>(i) + 1u, // one ribbon per emitter and layer
                          em.endsAt < 0.0f ? em.id : 0u);
            }
        }
    }
    m_emitters.erase(std::remove_if(m_emitters.begin(), m_emitters.end(),
                                    [this](const Emitter& e) {
                                        const bool done = e.endsAt >= 0.0f && e.age >= e.endsAt;
                                        if (done) finish(e, false);
                                        return done;
                                    }),
                     m_emitters.end());
    m_sim.update(dt, wind);
    if (m_sim.deaths().empty()) return;
    // Copied: play() runs update(0), which starts the sim's list again.
    const std::vector<ParticleSim::Death> deaths = m_sim.deaths();
    for (size_t i = 0; i < deaths.size() && i < static_cast<size_t>(kMaxDeathsPerUpdate); ++i) {
        const ParticleSim::Death& d = deaths[i];
        if (d.onDeath == 0 || d.onDeath > m_deathNames.size()) continue;
        m_chaining = true;
        play(m_deathNames[d.onDeath - 1], Spot{ d.position, glm::vec3(0.0f, 1.0f, 0.0f), d.velocity, 1.0f, d.floor });
        m_chaining = false;
    }
}

} // namespace khy
