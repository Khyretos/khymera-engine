// kke_demo's weather and ground mist (Kees, 2026-11-12: "a demo with a
// character walking around in the mist, maybe together with the weather
// demo"). The pause menu's Weather row picks the sky over the whole
// world: the day it starts with, cloud, rain, a storm, fog, or Mist: low
// mist lying on the land (kke::GroundMist, docs/RENDERING_PRINCIPLES.md
// "Ground mist") that opens round you as you walk, curls behind you and
// closes again. The "Mist amount" row under it says how much.
//
// What moves the mist: every player's body (yours, split screen's, the
// ones online), crates and whatever you spawn or throw, grenades, the
// cars and the plane on the ground, and a tree coming down. Each is a
// push at where it is with the speed it has (GroundMist::push); the
// engine does the rest. The mist lies on the terrain (groundHeight), so
// it fills the dips and thins over the swells.
//
// The weathers other than the starting day use the engine's own sky in
// the mood's colours, so its clouds show (volumetric: sky.cloudVolume),
// the way demos/crowd_demo does it.

#include "ShowcaseModule.h"

#include "kke/Application.h"
#include "kke/GroundMist.h"
#include "kke/Log.h"
#include "kke/Printf.h"
#include "kke/ScriptVM.h"
#include "kke/ScriptWeather.h"
#include "kke/Sky.h"
#include "kke/Weather.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/RigidBodyModule.h"
#if KKE_ENABLE_LUA
#include "kke/modules/ScriptModule.h"
#endif

#include <glm/gtc/constants.hpp>
#include <lua.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>

namespace kke_showcase {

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

// How the Mist amount (0..1) becomes mist: more of the ground covered, thicker and harder to see through.
kke::GroundMistSettings ShowcaseModule::mistSettings(float amount) {
    const float a = std::clamp(amount, 0.0f, 1.0f);
    kke::GroundMistSettings s;
    // At 0.75, where the row starts, these are the cookbook recipe's numbers (mist.lua).
    s.coverage = 0.3f + 0.6f * a;
    s.thickness = 0.8f + 0.8f * a;
    s.density = 0.25f + 0.4f * a;
    s.refill = 0.09f; // a path stays open a little longer than the default: half closed after 8 s
    return s;
}

void ShowcaseModule::initWeather() {
    // KKE_DEMO_WEATHER=<clear|partly_cloudy|overcast|rain|storm|fog|mist>, KKE_DEMO_MIST_AMOUNT=<0..1>,
    // KKE_DEMO_MIST=1: the mist walk (screenshots, videos, checks).
    if (const char* v = std::getenv("KKE_DEMO_WEATHER"); v && *v) {
        const std::string want = v;
        if (want == "mist") m_weatherChoice = kMist;
        else
            for (size_t i = 1; i < kWeathers.size(); ++i)
                if (static_cast<int>(i) != kMist && want == kWeathers[i].weather) m_weatherChoice = static_cast<int>(i);
    }
    if (const char* v = std::getenv("KKE_DEMO_MIST_AMOUNT"); v && *v) m_mistAmount = std::clamp(static_cast<float>(std::atof(v)), 0.0f, 1.0f);
    if (const char* v = std::getenv("KKE_DEMO_MIST"); v && *v && *v != '0') {
        m_demoMist = 0.0f;
        m_weatherChoice = kMist;
    }
    m_weatherPending = m_weatherChoice != 0;
}

// The pause menu's rows (after buildPauseRows made the shell's).
void ShowcaseModule::buildWeatherRows() {
    if (!m_shell) return;
    std::vector<std::string> labels;
    for (const WeatherChoice& c : kWeathers) labels.emplace_back(c.label);
    m_shell->pauseRows().choice("Weather", &m_weatherChoice, labels, [this] { m_weatherPending = true; });
    m_shell->pauseRows().slider("Mist amount", &m_mistAmount, 0.0f, 1.0f, "%.2f", [this] { m_weatherPending = true; });
}

// The chosen weather, once the scripts' weather is there to carry it (ScriptModule comes after this one).
void ShowcaseModule::applyWeather() {
#if KKE_ENABLE_LUA
    auto* scripts = m_app->getModule<kke::ScriptModule>();
    if (!scripts || !scripts->hasVm()) return;
    if (!m_luaPlayer) {
        // player.position() / facing() / teleport(pos) for the demo's scripts and the cookbook's
        // recipes (docs/cookbook/recipes/mist.lua pushes the mist where the player is).
        m_luaPlayer = true;
        kke::ScriptVM& vm = scripts->vm();
        vm.registerFunction("player", "position", [this](lua_State* L) {
            kke::ScriptVM::pushVec3(L, m_rigid->world().characterPosition(m_player));
            return 1;
        });
        vm.registerFunction("player", "facing", [this](lua_State* L) {
            kke::ScriptVM::pushVec3(L, m_loco->facing());
            return 1;
        });
        vm.registerFunction("player", "teleport", [this](lua_State* L) {
            m_loco->teleport(kke::ScriptVM::toVec3(L, 1, m_spawn));
            return 0;
        });
    }
    if (!m_weatherPending) return;
    m_weatherPending = false;
    const int pick = std::clamp(m_weatherChoice, 0, static_cast<int>(kWeathers.size()) - 1);
    const WeatherChoice& choice = kWeathers[static_cast<size_t>(pick)];
    kke::ScriptWeather& sw = scripts->weather();
    kke::Lighting& lighting = m_app->lighting();
    const bool newWeather = pick != m_weatherApplied; // else only the Mist amount moved
    m_weatherApplied = pick;
    if (newWeather) m_app->setMood(choice.mood);
    if (!newWeather) {
        // The sky stays as it is.
    } else if (*choice.weather) {
        // The moods bring a photo sky with its clouds painted in; the engine's clouds and weather
        // draw over its own sky only. It takes the photo's colours.
        kke::Sky& sky = lighting.sky;
        if (sky.kind == kke::Sky::Kind::Image) {
            std::string error;
            if (const auto photo = kke::SkyImage::cached(sky.image, &error)) {
                const kke::SkyImage::Analysis& a = photo->analysis();
                sky.zenith = a.zenith * sky.intensity;
                sky.horizon = a.horizon * sky.intensity;
                sky.ground = a.ground * sky.intensity;
            }
            sky.kind = kke::Sky::Kind::Gradient;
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
        kke::GroundMist& mist = m_app->enableGroundMist(mistSettings(m_mistAmount));
        if (!m_mistOn) mist.setGround([this](float x, float z) { return groundHeight(x, z); });
        m_mistOn = true;
    } else if (m_mistOn) {
        m_app->disableGroundMist();
        m_mistOn = false;
    }
    kke::log::get(name())->info("weather: {}{}", choice.label, m_mistOn ? kke::formatf(", mist amount %.2f", static_cast<double>(m_mistAmount)) : std::string());
#endif
}

// Everything that moves pushes the mist this frame.
void ShowcaseModule::updateMist(float dt) {
    applyWeather();
    kke::GroundMist* mist = m_mistOn ? m_app->groundMist() : nullptr;
    if (!mist) return;
    kke::RigidWorld& w = m_rigid->world();
    const glm::vec3 me = w.characterPosition(m_player);
    // The mood's height fog is measured from a fixed height; the world's ground is not flat, so it
    // follows the ground where the player is (slowly: no jump at a teleport's far end is seen through fog).
    kke::Fog& fog = m_app->lighting().fog;
    fog.height += (groundHeight(me.x, me.z) - fog.height) * std::min(1.0f, dt * 0.5f);
    const float reach = mist->settings().extent * 0.5f;
    auto near = [&](const glm::vec3& p) { return std::abs(p.x - me.x) < reach && std::abs(p.z - me.z) < reach; };
    // People: one push at the hips, the size of a body.
    auto person = [&](const glm::vec3& feet, const glm::vec3& velocity) {
        if (near(feet)) mist->push(feet + glm::vec3(0.0f, 0.9f, 0.0f), 0.45f, velocity);
    };
    if (m_ride == Ride::None) person(me, w.characterVelocity(m_player));
    for (const LocalPlayer& p : m_locals) person(w.characterPosition(p.id), w.characterVelocity(p.id));
    for (auto& [id, avatar] : m_avatars) {
        // Someone online: where their character is drawn, and how far that moved since the last frame.
        const glm::vec3 step = avatar.at - avatar.mistLast;
        person(avatar.at, dt > 0.0f && glm::length(step) < 2.0f ? step / dt : glm::vec3(0.0f));
        avatar.mistLast = avatar.at;
    }
    // Things: only while they move (a crate at rest lets the mist lie round it).
    auto thing = [&](kke::RigidWorld::BodyId body, float radius) {
        if (body == kke::RigidWorld::kNoBody) return;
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
        const kke::RigidWorld::BodyId body = w.vehicleBody(car.id);
        if (body == kke::RigidWorld::kNoBody) continue;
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
        for (float along = 1.5f; along < t.height; along += 1.5f) {
            const glm::vec3 p = t.base + glm::vec3(0.0f, c * along, 0.0f) + t.fallDir * (s * along);
            const glm::vec3 v = (t.fallDir * c - glm::vec3(0.0f, s, 0.0f)) * (t.fallSpeed * along);
            mist->push(p, 0.6f + 0.1f * along, v);
        }
    }
}

// KKE_DEMO_MIST=1: a walk through the mist in the nature park's meadow, close behind the character;
// balls thrown through it; the same walk seen from above; then a tree felled into it. Logs how much
// mist stands at the character's feet against the mist left alone, and says so if it never parted.
void ShowcaseModule::updateMistDemo(float dt, bool& chop) {
    m_demoMist += dt;
    const float t = m_demoMist;
    auto at = [&](float mark) { return t >= mark && t - dt < mark; };
    kke::RigidWorld& w = m_rigid->world();
    auto log = kke::log::get(name());
    const glm::vec3 me = w.characterPosition(m_player);
    if (at(0.3f)) {
        travelTo(5);
        // The most open spot of the park: the point within 70 m of its middle that is farthest from any tree.
        const glm::vec3 park = kZones[5].centre;
        glm::vec2 open(park.x, park.z);
        float best = -1.0f;
        for (float dz = -70.0f; dz <= 70.0f; dz += 5.0f)
            for (float dx = -70.0f; dx <= 70.0f; dx += 5.0f) {
                const glm::vec2 p(park.x + dx, park.z + dz);
                float nearest = 1e9f;
                for (const Tree& tr : m_trees) nearest = std::min(nearest, glm::length(glm::vec2(tr.base.x, tr.base.z) - p));
                if (nearest > best) {
                    best = nearest;
                    open = p;
                }
            }
        log->info("mist demo: walking at {:.0f} {:.0f}, {:.0f} m from the nearest tree", open.x, open.y, best);
        m_loco->teleport(glm::vec3(open.x, groundHeight(open.x, open.y + 10.0f) + 0.05f, open.y + 10.0f));
        m_loco->setFacing(glm::vec3(0, 0, -1));
        m_rig.yaw = 0.0f;
        m_rig.pitch = -20.0f; // close behind and a little above
        m_demoMistArm = m_rig.settings.armLength;
        m_rig.settings.armLength = 3.2f;
    }
    // A winding walk, a stop, and on.
    if (t > 1.0f && t < 9.0f) m_moveInput = glm::vec2(std::sin(t * 0.7f) * 0.55f, 0.8f);
    for (float mark : { 10.0f, 10.7f, 11.4f }) {
        if (!at(mark)) continue;
        // A ball thrown ahead, low through the mist.
        const glm::vec3 f = m_loco->facing();
        const glm::vec3 side(-f.z, 0.0f, f.x);
        spawnProp(PropShape::Sphere, glm::vec3(0.22f), 400.0f, glm::vec3(0.95f, 0.75f, 0.2f), 0, me + glm::vec3(0.0f, 1.0f, 0.0f) + f * 0.8f, 0.0f, 0.45f);
        if (!m_props.empty()) w.setVelocity(m_props.back().body, f * 11.0f + side * ((mark - 10.7f) * 4.0f) + glm::vec3(0.0f, 1.5f, 0.0f));
    }
    // The same from above: a wide circle, the camera high over it looking down at the trail.
    if (at(13.0f)) {
        m_rig.pitch = -56.0f;
        m_rig.settings.armLength = 7.5f;
    }
    if (t > 13.0f && t < 21.0f) {
        m_moveInput = glm::vec2(0.0f, 0.8f);
        m_rig.yaw += 42.0f * dt; // the walk follows the view: a circle about 6 m across
    }
    if (at(21.0f)) {
        m_rig.pitch = -20.0f;
        m_rig.settings.armLength = 3.2f;
    }
    // A tree felled into the mist: the axe from the chopping block, the nearest tree.
    if (at(21.3f)) {
        const glm::vec3 block = chopBlockAt();
        m_loco->teleport(block + glm::vec3(0.0f, groundHeight(block.x, block.z) + 0.05f, 0.9f));
        m_loco->setFacing(glm::vec3(0, 0, -1));
        m_rig.yaw = 0.0f;
    }
    if (at(22.0f)) {
        const int item = itemInReach();
        if (item >= 0) takeItem(item);
    }
    if (at(22.5f)) {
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
            from = glm::normalize(from);
            const glm::vec3 stand = tr.base + from * (tr.trunk + 0.8f);
            m_loco->teleport(glm::vec3(stand.x, groundHeight(stand.x, stand.z) + 0.05f, stand.z));
            m_loco->setFacing(-from);
            m_rig.yaw = glm::degrees(std::atan2(-from.x, from.z)) + 35.0f;
            m_rig.settings.armLength = 5.0f;
        }
    }
    for (float mark : { 23.2f, 24.1f, 25.0f, 25.9f }) chop = chop || (axeInHand() && at(mark));

    // What the mist does, twice a second: at the feet, and 8 m to the side where nothing walked.
    if (const kke::GroundMist* mist = m_app->groundMist(); mist && t > 1.0f && std::fmod(t, 0.5f) < dt) {
        const glm::vec3 f = m_loco->facing();
        const float here = mist->mistAt(me.x, me.z), rest = mist->restAt(me.x, me.z);
        const float beside = mist->mistAt(me.x - f.z * 8.0f, me.z + f.x * 8.0f);
        if (rest > 0.5f && t < 21.0f) {
            ++m_demoMistSamples;
            if (here < rest * 0.5f) ++m_demoMistParted;
        }
        m_demoMistPushes = std::max(m_demoMistPushes, mist->pushesLanded());
        log->info("mist demo: {:.1f} s, mist at the feet {:.2f} (left alone it would be {:.2f}), 8 m to the side {:.2f}, {} pushes moved it, {:.3f} ms", t, here,
                  rest, beside, mist->pushesLanded(), m_app->groundMistMs());
    }
    if (at(33.0f)) {
        m_rig.settings.armLength = m_demoMistArm;
        const bool parted = m_demoMistSamples > 0 && m_demoMistParted * 10 >= m_demoMistSamples * 8;
        if (!m_mistOn)
            log->info("mist demo: done without mist (Mist amount 0): the same walk, for comparing frame times");
        else if (parted)
            log->info("mist demo: done. The mist parted round the character in {} of {} checks, {} tree(s) felled", m_demoMistParted, m_demoMistSamples, m_felled);
        else
            log->error("mist demo: FAILED. The mist parted round the character in only {} of {} checks ({} pushes reached it at most)", m_demoMistParted,
                       m_demoMistSamples, m_demoMistPushes);
        m_demoMist = -1.0f;
    }
}

} // namespace kke_showcase
