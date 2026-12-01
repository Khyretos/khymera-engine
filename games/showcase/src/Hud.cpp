// khy_demo's RmlUi HUD (docs/ACTION_PLAN.md 1.4, issue #12) and its rows in the
// shared pause menu. The HUD says what the character is doing and, near a
// station, what to try there (live numbers where there are some). Esc or a
// controller's Start or Select opens the pause menu (khy::GameShellModule,
// whose look started as this game's own; KHY_MAIN_MENU=pause opens it at
// start, for screenshots): the game stops (unless it's online), the mouse
// is free, and the menu works with a controller too.

#include "ShowcaseModule.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Localization.h"
#include "khy/Log.h"
#include "khy/DevTools.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_NET
#include "khy/modules/NetModule.h"
#endif


#include <glm/gtc/matrix_transform.hpp>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace khy_showcase {

using namespace layout;

void ShowcaseModule::buildHud() {
    m_ui = m_app->getModule<khy::UiModule>();
    if (!m_ui) return;
    m_hudPage = std::make_unique<khy::ui::Page>(*m_app, "demo");
    for (const char* text : { "move", "speed", "station", "station_text", "menu_hint", "station_live", "prompt", "toast", "ammo" })
        m_hudPage->declare(text, "");
    for (const char* flag : { "trick", "crosshair", "reloading" }) m_hudPage->declare(flag, false);
    if (!m_hudPage->load("ui/showcase_hud.rml")) {
        khy::log::get(name())->warn("HUD: could not load ui/showcase_hud.rml");
        m_hudPage.reset();
        return;
    }
    m_hudPage->show();
}

// This game's rows in the shared pause menu: back to the start, how many
// players share the screen, and the engine's panels.
void ShowcaseModule::buildPauseRows() {
    m_shell = m_app->getModule<khy::GameShellModule>();
    if (!m_shell) return;
    // Esc, Start or Select close the bag or the spawn menu first (onEvent).
    m_shell->blockPause = [this] { return m_invOpen || m_spawnOpen || m_mapOpen; };
    m_shell->selectIsTheGames = [] { return true; }; // View opens the bag; Start pauses
    m_shell->addPauseItem("World map", [this] {
        m_shell->closeMenu();
        openMap(true);
    });
    m_shell->addPauseItem("Reset the world", [this] {
        resetWorld();
        m_shell->closeMenu();
    });
    m_shell->pauseRows().choice("Players on this screen", &m_playersChoice, { "1", "2", "3", "4" },
                                [this] { setLocalPlayers(m_playersChoice + 1); });
    buildWeatherRows(); // Weather, Mist amount (Weather.cpp)
    if (khy::dev::kEnabled)
        m_shell->pauseRows().toggle("Engine panels (F1)", &m_showPanels, [this] {
            for (khy::Module* p : m_panels) p->setUiVisible(m_showPanels);
        });
}

// Before the game's update, paused or not: follow the shared menu (it
// freed the mouse when it opened).
void ShowcaseModule::frameStart(const khy::UpdateContext& ctx) {
    const bool open = m_shell && m_shell->menuOpen();
    if (open && !m_menuOpen) m_captured = false;
    m_menuOpen = open;
    m_playersChoice = static_cast<int>(m_locals.size());
    updateShotHook(ctx.dt); // runs under the title and pause menus too
}

namespace {
// Words come from locales/<code>.json (BUG 218-29): "{value} m/s" is one string so a language sets the unit and the order.
std::string hudWord(const char* key) { return khy::Localization::get().tr(key); }
std::string metres(float v) {
    const khy::Localization& loc = khy::Localization::get();
    return loc.tr("hud.speed", { { "value", loc.number(static_cast<double>(v), 1) } });
}
bool within(const glm::vec3& p, const glm::vec3& c, float hx, float hz) { return std::abs(p.x - c.x) < hx && std::abs(p.z - c.z) < hz; }
} // namespace

void ShowcaseModule::updateHud() {
    if (!m_hudPage || !m_loco) return;
    using State = khy::Locomotion::State;
    const State st = m_loco->state();
    const float speed = m_loco->groundSpeed();
    std::string move;
    switch (st) {
    case State::Ground:
        move = hudWord(m_crouch ? "hud.crouching" : speed > 4.8f ? "hud.sprinting" : speed > 2.2f ? "hud.running" : speed > 0.2f ? "hud.walking" : "hud.standing");
        break;
    case State::Air: move = hudWord("hud.air"); break;
    case State::Vault: move = hudWord("hud.vaulting"); break;
    case State::Climb: move = hudWord("hud.climbing"); break;
    case State::Hang: move = hudWord(m_loco->shimmySpeed() != 0.0f ? "hud.shimmying" : "hud.hanging"); break;
    case State::Leap: move = hudWord("hud.leaping"); break;
    case State::WallRun: move = hudWord("hud.wallrun"); break;
    case State::Ladder: move = hudWord("hud.climbing"); break;
    }
    const bool trick = st == State::Vault || st == State::Climb || st == State::Hang || st == State::Leap || st == State::WallRun || st == State::Ladder;
    std::string speedText = st == State::Hang ? "" : metres(speed);

    // The station you're at, and what to do there.
    const glm::vec3 p = m_rigid->world().characterPosition(m_player);
    std::string station, text, live;
    if (within(p, kLavaCenter, 5.0f, 5.0f)) {
        station = "LAVA";
        text = "Lava pours on a block and melts it. Push a crate in.";
        if (m_lava) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%s block, %.0f%% left", m_lava->blockName(), static_cast<double>(m_lava->blockLeft() * 100.0f));
            live = buf;
            live[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(live[0])));
        }
    } else if (within(p, kPoolCenter, 7.0f, 7.0f)) {
        station = "POOL";
        text = "Vault the wall and wade in. Crates, planks and a raft float; steel sinks.";
    } else if (within(p, kYard, 7.0f, 6.0f)) {
        station = "BREAKING YARD";
        text = "Shoot {fire} at the glass, the plank and the stone wall.";
    } else if (within(p, kSupply, 3.0f, 3.0f)) {
        station = "SUPPLY TABLE";
        text = "Pick things up {pickup}, then open your bag {inv.open} to equip them.";
    } else if (within(p, kCratePile, 3.5f, 3.5f)) {
        station = "CRATES";
        text = "Pick one up {pickup}, push them {interact} or shoot them over {fire}. More from the spawn menu {spawn.menu}.";
    } else if (p.x > kTrickX - 3.0f && p.x < 30.0f && p.z > -4.0f && p.z < 25.0f) {
        station = "TRICK COURSE";
        text = p.z > 10.0f ? "Sprint {sprint} beside the wall and jump {jump} to run along it. Jump again to kick off."
                           : "Jump {jump} to hang from a pillar. Jump with left or right leaps to the next; at the thin wall, jump leaps up.";
    } else if (std::abs(p.x - kLaneX) < 3.0f && p.z > 5.0f && p.z < 29.0f) {
        station = "PARKOUR LANE";
        text = "Run at it: vault the fences, climb the blocks, sprint for the high ledge.";
    } else if (within(p, kLowRoof, 2.5f, 2.5f)) {
        station = "LOW ROOF";
        text = "Crouch {crouch} to get under it.";
    } else if (within(p, kPlatform, 7.0f, 3.0f)) {
        station = "MOVING PLATFORM";
        text = "Stand on it: it carries you.";
    } else if (parkourStation(p, station, text)) {
        // A section of the parkour park (Parkour.cpp).
    } else if (const int zone = zoneAt(p); zone > 0) {
        station = kZones[zone].name;
        text = kZones[zone].text;
        if (zone == 2) { // the firing range
            text = armed() ? "Fire {fire}, aim {aim}, reload {pickup}. Hit the plates, break the glass and the walls, shoot a red barrel."
                           : "Pick up a gun from the bench {pickup}: it goes straight into your hand.";
            live = "Plates down: " + std::to_string(platesDown()) + " of " + std::to_string(plateCount());
        }
        if (zone == 5) {
            if (axeInHand()) text = "Swing the axe {fire} at a tree: four hits fell it. Swing at a log to split it into firewood.";
            live = "Trees felled: " + std::to_string(m_felled);
        }
    }

    if (m_ride != Ride::None) {
        // Riding: what it is, how to drive or fly it, the numbers.
        move = hudWord(m_ride == Ride::Plane ? (m_plane.wreck >= 0.0f ? "hud.crashed" : m_plane.s.onGround ? "hud.taxiing" : "hud.flying") : "hud.driving");
        speedText.clear();
        if (m_ride == Ride::Car) {
            station = std::string(m_cars[static_cast<size_t>(m_rideCar)].name);
            for (char& ch : station) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            text = "Steer {move}, gas {drive.gas}, brake or reverse {drive.brake}, handbrake {jump}. Back on its wheels {reset}, get out {pickup}.";
        } else {
            station = "STUNT PLANE";
            text = m_plane.s.onGround ? "Throttle up {drive.gas} and roll: it lifts off by itself. Steer {move}, brakes {jump}, get out {pickup} once stopped."
                                      : "Stick {move} (forward: nose down), throttle {drive.gas} / {drive.brake}. Land on the runway or a flat field.";
        }
        live = rideHud();
    }
    auto set = [this](const char* name, std::string value) { m_hudPage->set(name, std::move(value)); };
    set("move", move);
    set("speed", speedText);
    set("station", station);
    // Station text is prompt text: {action} shows that button on the device in use.
    const khy::InputModule* input = m_app->getModule<khy::InputModule>();
    set("station_text", input ? input->promptText(text) : text);
    set("station_live", live);
    // "Esc menu" on the keyboard, "(Start) menu" on a controller.
    const bool keys = !input || input->promptStyle() == khy::PromptStyle::Keyboard;
    set("menu_hint", keys ? "<span class=\"keycap\">Esc</span> " + hudWord("hud.menu") : input->promptText("{shell.pause} " + hudWord("hud.menu")));
    // What pickup would do here: with the shared interaction system it is
    // outlined and prompted there (offerInteractions); the HUD keeps the
    // gun's buttons.
    std::string prompt;
    if (m_inter) offerInteractions();
    if (!m_invOpen && !m_spawnOpen && m_held.body == khy::RigidWorld::kNoBody && st == State::Ground) {
        const int item = m_inter ? -1 : itemInReach();
        if (item >= 0)
            if (const khy::ItemDef* def = m_items.find(m_worldItems[static_cast<size_t>(item)].id)) {
                const int n = m_worldItems[static_cast<size_t>(item)].count;
                prompt = "{pickup} Pick up " + (n > 1 ? std::to_string(n) + " x " : std::string()) + def->name;
            }
        if (prompt.empty() && m_ride == Ride::None && !m_inter) {
            if (const int car = carInReach(); car >= 0) prompt = std::string("{pickup} Drive the ") + m_cars[static_cast<size_t>(car)].name;
            else if (planeInReach()) prompt = "{pickup} Fly the plane";
            else if (const int f = flowerInReach(); f >= 0) prompt = "{pickup} Pick the " + flowerName(f);
        }
        // A gun or a grenade in hand: its buttons, always on screen (Kees
        // 2026-11-15: "I don't know how to reload or shoot"). Not while a
        // button in the world is in reach: its own prompt shows then.
        if (prompt.empty() && m_ride == Ride::None && !buttonInReach() && !interactionFocused()) {
            if (gunInHand()) prompt = "{fire} shoot   {aim} aim   {pickup} reload";
            else if (grenadeInHand()) prompt = "{fire} throw   {aim} aim";
        }
    }
    set("prompt", prompt.empty() || !input ? prompt : input->promptText(prompt));
    // The gun: rounds in it and in the bag, or reloading; the crosshair.
    std::string ammo;
    if (const GunDef* gun = gunInHand()) {
        const auto mag = m_mags.find(gun->id);
        ammo = std::to_string(mag == m_mags.end() ? 0 : mag->second.loaded) + " / " + std::to_string(m_inv.count(gun->ammo));
    } else if (grenadeInHand()) {
        ammo = "Grenades " + std::to_string(m_inv.count("grenade"));
    }
    set("ammo", ammo);
    m_hudPage->set("crosshair", armed() && m_ride == Ride::None && !m_invOpen && !m_spawnOpen && !m_mapOpen);
    m_hudPage->set("reloading", m_reloading && gunInHand());
    m_hudPage->set("trick", trick);
}

// What pickup (F, X on a controller) would do here, offered to the shared
// interaction system (task 208): the item in front of you, else a car or
// the plane beside you, else a flower. This game's own reach tests pick
// it (Items.cpp itemInReach is where that system's rule came from); the
// system outlines it, prompts it and calls back on the press.
void ShowcaseModule::offerInteractions() {
    if (!m_inter || !m_loco) return;
    if (m_invOpen || m_spawnOpen || m_mapOpen || m_ride != Ride::None || m_held.body != khy::RigidWorld::kNoBody) return;
    if (m_loco->state() != khy::Locomotion::State::Ground) return;
    khy::RigidWorld& w = m_rigid->world();
    auto base = [](std::string name, std::string label) {
        khy::Interactable t;
        t.owner = "showcase";
        t.name = std::move(name);
        t.inReach = true;
        khy::InteractAction a;
        a.id = "pickup";
        a.label = std::move(label);
        a.input = "pickup";
        t.actions.push_back(std::move(a));
        return t;
    };
    if (const int item = itemInReach(); item >= 0) {
        const WorldItem& it = m_worldItems[static_cast<size_t>(item)];
        const khy::ItemDef* def = m_items.find(it.id);
        if (!def) return;
        std::string what = def->name;
        for (char& ch : what) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        // "Pick up the rifle"; a stack says how many ("Pick up 30 x Rifle rounds", as before).
        khy::Interactable t = it.count > 1 ? base(what, "Pick up " + std::to_string(it.count) + " x " + def->name) : base(what, "Pick up");
        if (it.count > 1) { // the callout says the name and "x30"; the list/prompt path keeps the long label
            t.detail = "x" + std::to_string(it.count);
            t.actions[0].label = "Pick up";
        }
        t.world = w.transform(it.body);
        if (auto f = m_looks.find(it.id); f != m_looks.end()) t.half = glm::max((f->second.hi - f->second.lo) * 0.5f, glm::vec3(0.025f));
        const khy::RigidWorld::BodyId body = it.body;
        t.onAction = [this, body](const khy::Interactable&, const khy::InteractAction&) {
            for (size_t k = 0; k < m_worldItems.size(); ++k)
                if (m_worldItems[k].body == body) {
                    takeItem(static_cast<int>(k));
                    return;
                }
        };
        m_inter->things().offer("item", std::move(t));
        return;
    }
    if (const int car = carInReach(); car >= 0) {
        const auto& c = m_cars[static_cast<size_t>(car)];
        std::string what = c.name;
        for (char& ch : what) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        khy::Interactable t = base(what, "Drive");
        t.world = w.transform(w.vehicleBody(c.id));
        t.half = c.half;
        t.onAction = [this, car](const khy::Interactable&, const khy::InteractAction&) { enterVehicle(Ride::Car, car); };
        m_inter->things().offer("car", std::move(t));
        return;
    }
    if (planeInReach()) {
        khy::Interactable t = base("plane", "Fly");
        t.world = glm::translate(glm::mat4(1.0f), m_plane.s.position);
        t.center = glm::vec3(0.0f, 0.6f, 0.0f);
        t.half = glm::vec3(4.2f, 1.2f, 4.2f);
        t.onAction = [this](const khy::Interactable&, const khy::InteractAction&) { enterVehicle(Ride::Plane, -1); };
        m_inter->things().offer("plane", std::move(t));
        return;
    }
    if (const int f = flowerInReach(); f >= 0) {
        khy::Interactable t = base(flowerName(f), "Pick"); // the callout's name row already says which flower
        t.world = glm::translate(glm::mat4(1.0f), m_flowers[static_cast<size_t>(f)].at);
        t.center = glm::vec3(0.0f, 0.18f, 0.0f);
        t.half = glm::vec3(0.12f, 0.2f, 0.12f);
        t.onAction = [this, f](const khy::Interactable&, const khy::InteractAction&) { pickFlower(f); };
        m_inter->things().offer("flower", std::move(t));
    }
}

bool ShowcaseModule::interactionFocused() const {
    const khy::Interactable* f = m_inter ? m_inter->focused() : nullptr;
    return f && f->owner == "showcase";
}

} // namespace khy_showcase
