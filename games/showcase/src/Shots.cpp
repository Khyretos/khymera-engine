// Picture hooks for the build thread: KKE_SHOWCASE_SHOT=<name> puts the demo in one state a screenshot is wanted of, so nobody has to
// press keys on a desktop. Names: hud (the plain HUD), range (at the firing range with a rifle: crosshair, ammo), spawn (the spawn menu),
// map (the world map), bag (the bag with items, one being moved), panels (the engine's F1 panels), pause (the pause menu).
// Pair it with KKE_QUIT_AT_FRAME and KKE_SHOTS (docs/TESTING.md).
#include "ShowcaseModule.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/Log.h"
#include "kke/modules/GameShellModule.h"

#include <cstring>
#include <string>
#include <utility>

namespace kke_showcase {

void ShowcaseModule::readShotHook() {
    const char* name = kke::dev::env("KKE_SHOWCASE_SHOT");
    if (!name || !*name) return;
    m_shot = name;
    m_shotTime = 0.0f;
}

void ShowcaseModule::updateShotHook(float dt) {
    if (m_shotTime < 0.0f) return;
    const float before = m_shotTime;
    m_shotTime += dt;
    // The title menu is up at the start: close it first (the game hears about it a frame later), then set the state.
    if (before < 0.5f && m_shotTime >= 0.5f && m_shot != "title" && m_shot != "pause" && m_shell && m_shell->menuOpen()) m_shell->closeMenu();
    // "title": a run with a recorder (the build thread's perf runs) skips the title, so bring it up.
    if (before < 0.5f && m_shotTime >= 0.5f && m_shot == "title" && m_shell && !m_shell->menuOpen()) m_shell->showTitle();
    if (!(before < 1.0f && m_shotTime >= 1.0f)) return; // a second in: the world has settled
    auto log = kke::log::get(name());
    log->info("shot hook: {}", m_shot);
    auto fill = [this] {
        m_inv.clear();
        for (const auto& [id, n] : { std::pair<const char*, int>{ "rifle", 1 }, { "ammo_rifle", 60 }, { "pistol", 1 }, { "ammo_pistol", 24 }, { "grenade", 3 },
                                     { "medkit", 2 }, { "canteen", 1 }, { "helmet", 1 }, { "axe", 1 }, { "apple", 4 } })
            m_inv.add(m_items, id, n);
        for (const kke::InventoryItem& it : m_inv.items())
            if (it.id == "rifle") m_inv.equip(m_items, it.uid, kke::EquipSlot::RightHand);
        syncEquipment();
        m_invDirty = true;
    };
    if (m_shot == "range") {
        travelTo(2);
        fill();
    } else if (m_shot == "spawn") {
        openSpawnMenu(true);
        m_spawnSel = 3;
        syncSpawnPage();
    } else if (m_shot == "map") {
        openMap(true);
    } else if (m_shot == "bag") {
        fill();
        openInventory(true);
        for (const kke::InventoryItem& it : m_inv.items())
            if (it.id == "medkit") {
                m_invMoving = it.uid; // picked up: the cells it would land on show green or red
                m_invMovingRotated = it.rotated;
                m_invX = 4;
                m_invY = 2;
            }
        m_invDirty = true;
    } else if (m_shot == "panels") {
        m_showPanels = true;
        for (kke::Module* p : m_panels) p->setUiVisible(true);
    } else if (m_shot == "pause") {
        if (m_shell) m_shell->openPause();
    } else if (m_shot != "hud" && m_shot != "title") {
        log->warn("shot hook: unknown name '{}' (title, hud, range, spawn, map, bag, panels, pause)", m_shot);
    }
}

} // namespace kke_showcase
