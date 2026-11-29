// khy_demo's weather and ground mist (Kees, 2026-11-12: "a demo with a
// character walking around in the mist, maybe together with the weather
// demo"). The pause menu's Weather row picks the sky over the whole
// world: the day it starts with, cloud, rain, a storm, fog, or Mist: low
// mist lying on the land (khy::GroundMist, docs/RENDERING_PRINCIPLES.md
// "Ground mist") that opens round you as you walk, curls behind you and
// closes again. The "Mist amount" row under it says how much.
//
// What moves the mist: every player's body (yours, split screen's, the
// ones online), crates and whatever you spawn or throw, grenades, the
// cars and the plane on the ground, and a tree coming down. Each is a
// push at where it is with the speed it has (GroundMist::push): a run
// leaves a swirling wake, a slow walk barely stirs it. Actions are gusts
// (GroundMist::gust): an axe swing throws the mist ahead of the blade, a
// throw blows a jet after the thing thrown, a jump landing puffs it out
// round the feet, an explosion or a tree crashing down blasts it away.
// The mist piles up at a gust's edge and rolls back. It drifts and rolls
// with the weather's wind. The mist lies on the terrain (groundHeight), so
// it fills the dips and thins over the swells. The pause menu's Mist
// reacts and Mist wind rows tune how much of all that happens.
//
// The weathers other than the starting day use the engine's own sky in
// the mood's colours, so its clouds show (volumetric: sky.cloudVolume),
// the way demos/crowd_demo does it.

#include "ShowcaseModule.h"
#include "khy/Steps.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/GroundMist.h"
#include "khy/Log.h"
#include "khy/Printf.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptWeather.h"
#include "khy/Sky.h"
#include "khy/Weather.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/RigidBodyModule.h"
#if KHY_ENABLE_LUA
#include "khy/modules/ScriptModule.h"
#endif

#include <glm/gtc/constants.hpp>
#include <lua.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>

namespace khy_showcase {

using namespace layout;

namespace {

// The Weather row: what the player reads, the engine's weather (weather.set names), the mood.
struct WeatherChoice {
    const char* label;
    const char* weather; // "" = leave the sky as the demo starts
    const char* mood;
};
constexpr std::array<WeatherChoice, 7> kWeathers{ {
    { "Clear day", "", "clear_day" },
    { "Partly cloudy", "partly_cloudy", "clear_day" },
    { "Overcast", "overcast", "clear_day" },
    { "Rain", "rain", "clear_day" },
    { "Storm", "storm", "clear_day" },
    { "Fog", "fog", "clear_day" },
    { "Mist", "partly_cloudy", "misty_morning" },
} };
constexpr int kMist = 6;


} // namespace

// How the Mist amount (0..1) becomes mist: more of the ground covered, thicker and harder to see
// through. Mist reacts (0..2) scales the wakes, gusts and swirls; Mist wind (0..2) how much of the
// weather's wind it drifts with; Mist density (0..2) how hard it is to see through, on top of the
// amount; Mist heaviness (0..2) how heavy it moves (0 = the quick, liquid round 2 of task 96b).
khy::GroundMistSettings ShowcaseModule::mistSettings(float amount, float react, float wind, float density, float heaviness) {
    const float a = std::clamp(amount, 0.0f, 1.0f);
    khy::GroundMistSettings s;
    // At 0.75, where the row starts, these are the cookbook recipe's numbers (mist.lua).
    s.coverage = 0.3f + 0.6f * a;
    s.thickness = 0.8f + 0.8f * a;
    s.density = (0.25f + 0.4f * a) * std::clamp(density, 0.0f, 2.0f);
    s.heaviness = std::clamp(heaviness, 0.0f, 2.0f);
    s.refill = 0.09f; // a path stays open a little longer than the default: half closed after 8 s
    const float r = std::clamp(react, 0.0f, 2.0f);
    s.wake = r;
    s.gustStrength = r;
    s.swirl = r;
    s.windResponse *= std::clamp(wind, 0.0f, 2.0f);
    s.turbulence = 0.5f + 0.5f * std::clamp(wind, 0.0f, 2.0f);
    return s;
}

void ShowcaseModule::mistGust(const glm::vec3& origin, const glm::vec3& direction, float strength, float radius, float spread) {
    if (khy::GroundMist* mist = m_mistOn ? m_app->groundMist() : nullptr) mist->gust(origin, direction, strength, radius, spread);
}

void ShowcaseModule::initWeather() {
    // KHY_DEMO_WEATHER=<clear|partly_cloudy|overcast|rain|storm|fog|mist>, KHY_DEMO_MIST_AMOUNT=<0..1>,
    // KHY_DEMO_MIST=1: the mist walk (screenshots, videos, checks).
    if (const char* v = std::getenv("KHY_DEMO_WEATHER"); v && *v) {
        const std::string want = v;
        if (want == "mist") m_weatherChoice = kMist;
        else
            for (size_t i = 1; i < kWeathers.size(); ++i)
                if (static_cast<int>(i) != kMist && want == kWeathers[i].weather) m_weatherChoice = static_cast<int>(i);
    }
    if (const char* v = std::getenv("KHY_DEMO_MIST_AMOUNT"); v && *v) m_mistAmount = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 1.0f);
    // KHY_DEMO_MIST_DENSITY=<0..2>, KHY_DEMO_MIST_HEAVINESS=<0..2> (0 = the 96b mist, for before/after videos).
    if (const char* v = std::getenv("KHY_DEMO_MIST_DENSITY"); v && *v) m_mistDensity = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 2.0f);
    if (const char* v = std::getenv("KHY_DEMO_MIST_HEAVINESS"); v && *v) m_mistHeavy = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 2.0f);
    if (const char* v = std::getenv("KHY_DEMO_MIST"); v && *v && *v != '0') {
        m_demoMist = 0.0f;
        m_weatherChoice = kMist;
    }
    m_weatherPending = m_weatherChoice != 0;
}

// The pause menu's rows (after buildPauseRows made the shell's).
void ShowcaseModule::buildWeatherRows() {
    if (!m_shell) return;
    std::vector<std::string> labels;
    labels.reserve(kWeathers.size());
    for (const WeatherChoice& c : kWeathers) labels.emplace_back(c.label);
    m_shell->pauseRows().choice("Weather", &m_weatherChoice, labels, [this] { m_weatherPending = true; });
    m_shell->pauseRows().slider("Mist amount", &m_mistAmount, 0.0f, 1.0f, "%.2f", [this] { m_weatherPending = true; });
    m_shell->pauseRows().slider("Mist reacts", &m_mistReact, 0.0f, 2.0f, "%.2f", [this] { m_weatherPending = true; });
    m_shell->pauseRows().slider("Mist wind", &m_mistWind, 0.0f, 2.0f, "%.2f", [this] { m_weatherPending = true; });
    // Task 96d: how thick it looks, and how heavy it moves (0 = quick like a liquid).
    m_shell->pauseRows().slider("Mist density", &m_mistDensity, 0.0f, 2.0f, "%.2f", [this] { m_weatherPending = true; });
    m_shell->pauseRows().slider("Mist heaviness", &m_mistHeavy, 0.0f, 2.0f, "%.2f", [this] { m_weatherPending = true; });
    // How finely it is drawn (task 96c): the most steps along a view ray, and the light shafts in the air above it.
    m_shell->pauseRows().slider("Mist steps", &m_mistSteps, 1.0f, 16.0f, "%.0f", [this] { m_weatherPending = true; });
    m_shell->pauseRows().toggle("Mist light shafts", &m_mistShafts, [this] { m_app->setGroundMistFogGrid(m_mistShafts); });
}

bool ShowcaseModule::buttonInReach() const {
#if KHY_ENABLE_LUA
    const auto* scripts = m_app->getModule<khy::ScriptModule>();
    return scripts && scripts->buttonInReach() != 0;
#else
    return false;
#endif
}

// The chosen weather, once the scripts' weather is there to carry it (ScriptModule comes after this one).
void ShowcaseModule::applyWeather() {
#if KHY_ENABLE_LUA
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts || !scripts->hasVm()) return;
    if (!m_luaPlayer) {
        // player.position() / facing() / teleport(pos) for the demo's scripts and the cookbook's
        // recipes (docs/cookbook/recipes/mist.lua pushes the mist where the player is).
        m_luaPlayer = true;
        khy::ScriptVM& vm = scripts->vm();
        // Buttons in the world (button.*) are in reach of the character's feet.
        scripts->setPlayerFeet([this] { return m_rigid->world().characterPosition(m_player); });
        vm.registerFunction("player", "position", [this](lua_State* L) {
            khy::ScriptVM::pushVec3(L, m_rigid->world().characterPosition(m_player));
            return 1;
        });
        vm.registerFunction("player", "facing", [this](lua_State* L) {
            khy::ScriptVM::pushVec3(L, m_loco->facing());
            return 1;
        });
        vm.registerFunction("player", "teleport", [this](lua_State* L) {
            m_loco->teleport(khy::ScriptVM::toVec3(L, 1, m_spawn));
            m_ik.reset(); // as travelTo does: nothing held from where it stood
            return 0;
        });
    }
    if (!m_weatherPending) return;
    m_weatherPending = false;
    const int pick = std::clamp(m_weatherChoice, 0, static_cast<int>(kWeathers.size()) - 1);
    const WeatherChoice& choice = kWeathers[static_cast<size_t>(pick)];
    khy::ScriptWeather& sw = scripts->weather();
    khy::Lighting& lighting = m_app->lighting();
    const bool newWeather = pick != m_weatherApplied; // else only the Mist amount moved
    m_weatherApplied = pick;
    if (newWeather) m_app->setMood(choice.mood);
    if (!newWeather) {
        // The sky stays as it is.
    } else if (*choice.weather) {
        // The moods bring a photo sky with its clouds painted in; the engine's clouds and weather
        // draw over its own sky only. It takes the photo's colours.
        khy::Sky& sky = lighting.sky;
        if (sky.kind == khy::Sky::Kind::Image) {
            std::string error;
            if (const auto photo = khy::SkyImage::cached(sky.image, &error)) {
                const khy::SkyImage::Analysis& a = photo->analysis();
                sky.zenith = a.zenith * sky.intensity;
                sky.horizon = a.horizon * sky.intensity;
                sky.ground = a.ground * sky.intensity;
            }
            sky.kind = khy::Sky::Kind::Gradient;
        }
        lighting.life.cloudVolume = 1.0f; // 3D clouds; the player's Settings > SKY turns them down
        if (sw.wantsCloudVolume) sw.wantsCloudVolume();
        sw.start("showcase");
        sw.weather().setWeather(choice.weather, 0.0f);
    } else if (sw.active() && sw.owner() == "showcase") {
        sw.stop();
        lighting.life.cloudVolume = 0.0f;
    }
    if (newWeather && pick == kMist) {
        // The mood's own fog is a thick bank for a still picture. Here the low mist is what you walk
        // in, so the air above it is thinner: trees a field away still show, and the mist reads as a layer.
        lighting.fog.density *= 0.4f;
    }
    // The mist itself.
    if (pick == kMist && m_mistAmount > 0.0f) {
        khy::GroundMistSettings settings = mistSettings(m_mistAmount, m_mistReact, m_mistWind, m_mistDensity, m_mistHeavy);
        settings.drawSteps = static_cast<int>(std::lround(m_mistSteps));
        khy::GroundMist& mist = m_app->enableGroundMist(settings);
        if (!m_mistOn) mist.setGround([this](float x, float z) { return groundHeight(x, z); });
        m_mistOn = true;
    } else if (m_mistOn) {
        m_app->disableGroundMist();
        m_mistOn = false;
    }
    khy::log::get(name())->info("weather: {}{}", choice.label, m_mistOn ? khy::formatf(", mist amount %.2f", static_cast<double>(m_mistAmount)) : std::string());
#endif
}

// Everything that moves pushes the mist this frame.
void ShowcaseModule::updateMist(float dt) {
    applyWeather();
    khy::GroundMist* mist = m_mistOn ? m_app->groundMist() : nullptr;
    if (!mist) return;
    khy::RigidWorld& w = m_rigid->world();
    const glm::vec3 me = w.characterPosition(m_player);
    // The mood's height fog is measured from a fixed height; the world's ground is not flat, so it
    // follows the ground where the player is (slowly: no jump at a teleport's far end is seen through fog).
    khy::Fog& fog = m_app->lighting().fog;
    fog.height += (groundHeight(me.x, me.z) - fog.height) * std::min(1.0f, dt * 0.5f);
    const float reach = mist->settings().extent * 0.5f;
    auto near = [&](const glm::vec3& p) { return std::abs(p.x - me.x) < reach && std::abs(p.z - me.z) < reach; };
    // People: one push at the hips, the size of a body.
    auto person = [&](const glm::vec3& feet, const glm::vec3& velocity) {
        if (near(feet)) mist->push(feet + glm::vec3(0.0f, 0.9f, 0.0f), 0.45f, velocity);
    };
    if (m_ride == Ride::None) {
        person(me, w.characterVelocity(m_player));
        // A jump landing puffs the mist out round the feet, more from higher up.
        if (m_loco->landed() && m_loco->fallHeight() > 0.4f) {
            const float fall = std::min(m_loco->fallHeight(), 6.0f);
            mist->gust(me + glm::vec3(0.0f, 0.2f, 0.0f), glm::vec3(0.0f), 3.0f + 1.5f * fall, 2.2f + 0.4f * fall);
        }
    }
    for (const LocalPlayer& p : m_locals) person(w.characterPosition(p.id), w.characterVelocity(p.id));
    for (auto& [id, avatar] : m_avatars) {
        // Someone online: where their character is drawn, and how far that moved since the last frame.
        const glm::vec3 step = avatar.at - avatar.mistLast;
        person(avatar.at, dt > 0.0f && glm::length(step) < 2.0f ? step / dt : glm::vec3(0.0f));
        avatar.mistLast = avatar.at;
    }
    // Things: only while they move (a crate at rest lets the mist lie round it).
    auto thing = [&](khy::RigidWorld::BodyId body, float radius) {
        if (body == khy::RigidWorld::kNoBody) return;
        const glm::vec3 v = w.velocity(body);
        if (glm::dot(v, v) < 0.09f) return;
        const glm::vec3 p = w.position(body);
        if (near(p)) mist->push(p, radius, v);
    };
    for (const Crate& c : m_crates) thing(c.body, std::max(c.half.x, c.half.z));
    for (const Prop& p : m_props) thing(p.body, std::max(p.half.x, 0.2f));
    for (const Grenade& g : m_grenades) thing(g.body, 0.2f);
    thing(m_held.body, 0.3f);
    for (const Car& car : m_cars) {
        // A car: a push at each axle.
        const khy::RigidWorld::BodyId body = w.vehicleBody(car.id);
        if (body == khy::RigidWorld::kNoBody) continue;
        const glm::vec3 v = w.velocity(body);
        const glm::mat4 t = w.transform(body);
        const glm::vec3 at(t[3]), forward(t[2]);
        if (glm::dot(v, v) < 0.09f || !near(at)) continue;
        for (float s : { -1.0f, 1.0f }) mist->push(at + forward * (s * car.half.z * 0.55f), 1.0f, v);
    }
    thing(m_plane.body, 1.5f);
    for (const Tree& t : m_trees) {
        // A tree coming down: its trunk sweeps through the mist from the foot outwards.
        if (t.state != TreeState::Falling || !near(t.base)) continue;
        const float c = std::cos(t.fall), s = std::sin(t.fall);
        for (const float along : khy::stepsBelow<float>(1.5f, t.height, 1.5f)) {
            const glm::vec3 p = t.base + glm::vec3(0.0f, c * along, 0.0f) + t.fallDir * (s * along);
            const glm::vec3 v = (t.fallDir * c - glm::vec3(0.0f, s, 0.0f)) * (t.fallSpeed * along);
            mist->push(p, 0.6f + 0.1f * along, v);
        }
    }
}

// KHY_DEMO_MIST=1: the mist walk for a video (40 s), in the nature park's meadow, in four shots that
// each show one way the mist reacts, then a tree felled into it:
//    1  0-7 s    the axe from the chopping block, then wind alone: standing still, the camera low,
//                a steady breeze rolls the mist past
//    2  7-15 s   a slow walk that barely stirs it, then a run that leaves a swirling wake
//    3  15-22 s  three axe swings at the air and a throw: each throws the mist aside into a bank
//    4  22-31 s  from high above: a running circle and a grenade's blast; no rings on the ground
//       31-40 s  a tree felled into the mist
// It logs what each shot moved, and "mist demo: FAILED" if one did not happen.
void ShowcaseModule::updateMistDemo(float dt, bool& chop) {
    m_demoMist += dt;
    const float t = m_demoMist;
    auto at = [&](float mark) { return t >= mark && t - dt < mark; };
    khy::RigidWorld& w = m_rigid->world();
    auto log = khy::log::get(name());
    const glm::vec3 me = w.characterPosition(m_player);
    khy::GroundMist* mist = m_mistOn ? m_app->groundMist() : nullptr;
    const float moved = mist ? mist->disturbance() : 0.0f;
    auto face = [&](const glm::vec3& dir, float camYaw) {
        m_loco->setFacing(dir);
        m_rig.yaw = camYaw;
    };
    if (at(0.2f)) {
        // The axe first, from the chopping block.
        travelTo(5);
        m_demoMistArm = m_rig.settings.armLength;
    }
    if (at(0.4f)) {
        const glm::vec3 block = chopBlockAt();
        m_loco->teleport(block + glm::vec3(0.0f, groundHeight(block.x, block.z) + 0.05f, 0.9f));
        face(glm::vec3(0, 0, -1), 0.0f); // the axe is picked up only when the character faces it
    }
    if (t > 0.9f && t < 1.6f && !axeInHand()) { // once the character stands at the block
        const int item = itemInReach();
        if (item >= 0) takeItem(item);
    }
    if (at(1.7f)) {
        // The most open spot of the park: the point within 70 m of its middle that is farthest from any tree.
        const glm::vec3 park = kZones[5].centre;
        glm::vec2 open(park.x, park.z);
        float best = -1.0f;
        for (const float dz : khy::steps<float>(-70.0f, 70.0f, 5.0f))
            for (const float dx : khy::steps<float>(-70.0f, 70.0f, 5.0f)) {
                const glm::vec2 p(park.x + dx, park.z + dz);
                float nearest = 1e9f;
                for (const Tree& tr : m_trees) nearest = std::min(nearest, glm::length(glm::vec2(tr.base.x, tr.base.z) - p));
                if (nearest > best) {
                    best = nearest;
                    open = p;
                }
            }
        log->info("mist demo: walking at {:.0f} {:.0f}, {:.0f} m from the nearest tree, axe in hand: {}", open.x, open.y, best, axeInHand());
        m_loco->teleport(glm::vec3(open.x, groundHeight(open.x, open.y + 10.0f) + 0.05f, open.y + 10.0f));
        face(glm::vec3(0, 0, -1), 0.0f);
        // Shot 1: low and close, looking along the ground, a steady breeze from the left.
        m_rig.pitch = -12.0f;
        m_rig.settings.armLength = 3.6f;
        m_app->setGroundMistWind(glm::vec2(3.5f, 0.0f));
        if (mist) m_demoMistDriftFrom = mist->driftOffset();
    }
    if (at(6.8f) && mist) {
        m_demoMistWind = glm::length(mist->driftOffset() - m_demoMistDriftFrom);
        log->info("mist demo: shot 1, wind alone: the mist drifted {:.1f} m in 5.1 s and rolled as it went", m_demoMistWind);
        m_app->setGroundMistWind(glm::vec2(1.2f, 0.0f)); // a lighter breeze for the rest
    }
    // Shot 2: a slow walk (3 s), a pause, a run (3 s), the camera a little higher behind.
    if (at(7.0f)) {
        m_rig.pitch = -24.0f;
        m_rig.settings.armLength = 4.2f;
        m_demoMistBefore = moved;
    }
    if (t > 7.0f && t < 10.0f) {
        m_moveInput = glm::vec2(0.0f, 0.6f);
        m_walk = true;
    }
    if (at(10.5f)) {
        m_demoMistWalk = moved - m_demoMistBefore;
        m_demoMistBefore = moved;
    }
    if (t > 10.5f && t < 13.5f) {
        m_moveInput = glm::vec2(std::sin((t - 10.5f) * 1.4f) * 0.35f, 1.0f);
        m_sprint = true;
    }
    if (at(13.6f)) {
        m_demoMistRun = moved - m_demoMistBefore;
        log->info("mist demo: shot 2, wake: a slow walk moved {:.0f}, a run {:.0f} (cells of mist off their rest)", m_demoMistWalk, m_demoMistRun);
    }
    // Shot 3: three swings at the air, turning between them, then a ball thrown; seen from the side and above.
    if (at(15.0f)) {
        m_rig.pitch = -38.0f;
        m_rig.settings.armLength = 5.5f;
        m_rig.yaw = 70.0f;
    }
    for (float mark : { 15.6f, 17.0f, 18.4f }) {
        if (at(mark - 0.3f)) {
            const float a = (mark - 15.6f) * 0.75f; // a different way each time
            face(glm::vec3(std::sin(a), 0.0f, -std::cos(a)), 70.0f);
        }
        if (at(mark)) {
            m_demoMistBefore = 0.0f;
            m_demoMistPeakAt = 0.0f;
            chop = chop || axeInHand();
        }
        if (mist && t > mark && t <= mark + 0.9f) {
            // The fastest the mist flows along the swing, 1 to 3 m ahead (the wake fades on its own,
            // so the whole map's change is no measure here; the gust's push is).
            glm::vec3 f = m_loco->facing();
            f.y = 0.0f;
            f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, -1);
            for (float d : { 1.0f, 2.0f, 3.0f }) {
                const glm::vec3 p = me + f * d;
                const float along = glm::dot(mist->stirAt(p.x, p.z), glm::vec2(f.x, f.z));
                if (along > m_demoMistBefore) {
                    m_demoMistBefore = along;
                    m_demoMistPeakAt = t - mark; // task 96d: a heavier mist takes longer to get going
                }
            }
        }
        if (at(mark + 0.9f)) {
            ++m_demoMistSwings;
            if (m_demoMistBefore > 1.0f) ++m_demoMistSwingsMoved;
            log->info("mist demo: shot 3, axe swing {} threw the mist ahead at {:.1f} m/s at most, {:.2f} s after the swing (heaviness {:.2f})", m_demoMistSwings,
                      m_demoMistBefore, m_demoMistPeakAt, mist ? mist->settings().heaviness : 0.0f);
        }
    }
    if (at(20.2f)) {
        // A ball thrown ahead, low through the mist: its jet and its own trail.
        const glm::vec3 f = m_loco->facing();
        spawnProp(PropShape::Sphere, glm::vec3(0.22f), 400.0f, glm::vec3(0.95f, 0.75f, 0.2f), 0, me + glm::vec3(0.0f, 1.0f, 0.0f) + f * 0.8f, 0.0f, 0.45f);
        if (!m_props.empty()) {
            const glm::vec3 v = f * 11.0f + glm::vec3(0.0f, 1.5f, 0.0f);
            w.setVelocity(m_props.back().body, v);
            mistGust(me + glm::vec3(0.0f, 1.0f, 0.0f) + f * 0.6f, v, 6.0f, 3.5f, 0.25f);
        }
    }
    // Shot 4: high above, looking down: a running circle, then a grenade's blast ahead.
    if (at(22.0f)) {
        m_rig.pitch = -68.0f;
        m_rig.settings.armLength = 9.5f;
    }
    if (t > 22.0f && t < 28.0f) {
        m_moveInput = glm::vec2(0.0f, 1.0f);
        m_sprint = true;
        m_rig.yaw += 55.0f * dt; // the run follows the view: a circle
    }
    if (at(28.6f)) {
        const glm::vec3 f = m_loco->facing();
        const glm::vec3 boom = me + f * 7.0f;
        explode(glm::vec3(boom.x, groundHeight(boom.x, boom.z) + 0.3f, boom.z), 0.5f);
    }
    // A tree felled into the mist: the nearest tree, four swings (each one a gust too).
    if (at(31.0f)) {
        m_rig.pitch = -20.0f;
        int best = -1;
        float bestD = 1e9f;
        for (size_t k = 0; k < m_trees.size(); ++k)
            if (m_trees[k].state == TreeState::Standing && glm::length(m_trees[k].base - me) < bestD) {
                bestD = glm::length(m_trees[k].base - me);
                best = static_cast<int>(k);
            }
        if (best >= 0) {
            const Tree& tr = m_trees[static_cast<size_t>(best)];
            glm::vec3 from = me - tr.base;
            from.y = 0.0f;
            from = glm::length(from) > 1e-3f ? glm::normalize(from) : glm::vec3(0, 0, 1);
            const glm::vec3 stand = tr.base + from * (tr.trunk + 0.8f);
            m_loco->teleport(glm::vec3(stand.x, groundHeight(stand.x, stand.z) + 0.05f, stand.z));
            face(-from, glm::degrees(std::atan2(-from.x, from.z)) + 35.0f);
            m_rig.settings.armLength = 5.0f;
        }
    }
    for (float mark : { 31.8f, 32.7f, 33.6f, 34.5f }) chop = chop || (axeInHand() && at(mark));

    // What the mist does, twice a second: at the feet, and 8 m to the side where nothing walked.
    if (mist && t > 1.5f && std::fmod(t, 0.5f) < dt) {
        const glm::vec3 f = m_loco->facing();
        const float here = mist->mistAt(me.x, me.z), rest = mist->restAt(me.x, me.z);
        const float beside = mist->mistAt(me.x - f.z * 8.0f, me.z + f.x * 8.0f);
        if (rest > 0.5f && t > 7.0f && t < 28.0f && glm::length(w.characterVelocity(m_player)) > 0.5f) {
            ++m_demoMistSamples;
            if (here < rest * 0.6f) ++m_demoMistParted;
        }
        m_demoMistPushes = std::max(m_demoMistPushes, mist->pushesLanded());
        log->info("mist demo: {:.1f} s, mist at the feet {:.2f} (left alone it would be {:.2f}), 8 m to the side {:.2f}, {:.0f} off its rest, {:.3f} ms", t,
                  here, rest, beside, moved, m_app->groundMistMs());
    }
    if (at(40.0f)) {
        m_rig.settings.armLength = m_demoMistArm;
        m_app->clearGroundMistWind();
        if (!m_mistOn) {
            log->info("mist demo: done without mist (Mist amount 0): the same walk, for comparing frame times");
        } else {
            // Each shot must have done its part: the wind carried it, a run stirred clearly more than a
            // slow walk, the swings threw it, and the walker parted it.
            std::string failed;
            if (m_demoMistWind < 3.0f) failed += " the wind did not carry it;";
            if (m_demoMistRun < m_demoMistWalk * 1.5f || m_demoMistRun < 50.0f) failed += " the run left no more wake than the walk;";
            if (m_demoMistSwingsMoved < 3) failed += khy::formatf(" only %d of 3 swings moved it;", m_demoMistSwingsMoved);
            if (m_demoMistSamples == 0 || m_demoMistParted * 10 < m_demoMistSamples * 7)
                failed += khy::formatf(" it parted round the walker in only %d of %d checks;", m_demoMistParted, m_demoMistSamples);
            if (failed.empty())
                log->info("mist demo: done. Wind {:.1f} m, walk {:.0f} vs run {:.0f}, {} of 3 swings threw it, parted in {} of {} checks, {} tree(s) felled",
                          m_demoMistWind, m_demoMistWalk, m_demoMistRun, m_demoMistSwingsMoved, m_demoMistParted, m_demoMistSamples, m_felled);
            else
                log->error("mist demo: FAILED:{} ({} pushes reached it at most)", failed, m_demoMistPushes);
        }
        m_demoMist = -1.0f;
    }
}

} // namespace khy_showcase
