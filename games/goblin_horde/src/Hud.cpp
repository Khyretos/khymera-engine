// The HUD (RmlUi, ui/horde_hud.rml): a panel per player at this screen in
// their part of the split screen (health, stamina, weapon, the bow's draw,
// a crosshair while aiming), the wave and the goblins left, a boss's
// health, a banner between waves, the controls; and the inventory, where a
// player swaps weapons without pausing anyone else.

#include "HordeModule.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/Viewports.h"
#include "khy/modules/InputModule.h"
#include "khy/ui/Page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace horde {

namespace ui = khy::ui;

namespace {

std::string percent(float fraction) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%.1f%%", static_cast<double>(std::clamp(fraction, 0.0f, 1.0f) * 100.0f));
    return buf;
}

std::string hexColor(const glm::vec3& c) {
    char buf[16];
    auto b = [](float v) { return static_cast<int>(std::round(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", b(c.r), b(c.g), b(c.b));
    return buf;
}

const char* kindName(Weapon::Kind k) {
    switch (k) {
    case Weapon::Kind::OneHand: return "One-handed";
    case Weapon::Kind::TwoHand: return "Two-handed";
    case Weapon::Kind::Bow: return "Bow";
    case Weapon::Kind::Crossbow: return "Crossbow";
    }
    return "";
}

// What a player needs to know about each weapon's quirks.
const char* aboutWeapon(Weapon::Kind k) {
    switch (k) {
    case Weapon::Kind::OneHand: return "Quick three-hit combo. Heavy: a big swing. Hold heavy: spin and hit all round.";
    case Weapon::Kind::TwoHand: return "Slow, wide combo that hits hard. Heavy can't be blocked. Hold heavy: a wider spin.";
    case Weapon::Kind::Bow: return "Hold to draw: the longer, the harder and faster. Aim for the head. Heavy: a kick.";
    case Weapon::Kind::Crossbow: return "Every bolt hits the same, aimed or not, then a slow reload. Heavy: a kick.";
    }
    return "";
}

} // namespace

namespace {

ui::Value playersValue(const std::vector<PlayerHud>& items) {
    ui::Value list = ui::Value::list();
    for (const auto& h : items) {
        ui::Value v = ui::Value::object();
        v["name"] = h.name; v["health"] = h.health; v["stamina"] = h.stamina; v["weapon"] = h.weapon; v["ammo"] = h.ammo;
        v["accent"] = h.accent; v["charge"] = h.charge; v["status"] = h.status; v["low"] = h.low; v["aiming"] = h.aiming;
        v["charged"] = h.charged; v["down"] = h.down; v["drawing"] = h.drawing; v["x"] = h.x; v["y"] = h.y; v["w"] = h.w; v["h"] = h.h;
        list.push(std::move(v));
    }
    return list;
}

ui::Value rowsValue(const std::vector<InventoryRow>& items) {
    ui::Value list = ui::Value::list();
    for (const auto& r : items) {
        ui::Value v = ui::Value::object();
        v["label"] = r.label; v["kind"] = r.kind; v["line"] = r.line; v["focused"] = r.focused; v["equipped"] = r.equipped;
        list.push(std::move(v));
    }
    return list;
}

} // namespace

void HordeModule::buildHud() {
    m_hudPage = std::make_unique<ui::Page>(*m_app, "horde");
    for (const char* name : { "players", "rows" }) m_hudPage->declare(name, ui::Value::list());
    for (const char* name : { "wave", "left", "kills", "banner", "sub", "hint", "boss", "inventory_title", "inventory_hint" })
        m_hudPage->declare(name, std::string());
    m_hudPage->declare("boss_health", "0%");
    for (const char* name : { "inv_x", "inv_y" }) m_hudPage->declare(name, "0%");
    for (const char* name : { "inv_w", "inv_h" }) m_hudPage->declare(name, "100%");
    for (const char* name : { "boss_shown", "inventory" }) m_hudPage->declare(name, false);
    if (!m_hudPage->load("ui/horde_hud.rml")) {
        khy::log::get(name())->error("HUD: could not load ui/horde_hud.rml");
        return;
    }
    m_hudPage->show();
}

void HordeModule::openInventory(int hero) {
    if (hero < 0 || hero >= static_cast<int>(m_heroes.size()) || m_heroes[static_cast<size_t>(hero)]->remote) return;
    if (m_inventoryHero == hero) {
        m_inventoryHero = -1;
        return;
    }
    m_inventoryHero = hero;
    m_inventoryRow = m_heroes[static_cast<size_t>(hero)]->weapon;
    m_inventoryFresh = true;
}

// The inventory reads its player's menu buttons; everyone else plays on.
void HordeModule::updateInventory() {
    if (m_inventoryHero >= static_cast<int>(m_heroes.size()) || m_phase == Phase::Lobby) m_inventoryHero = -1;
    if (m_inventoryHero < 0) return;
    Hero& h = *m_heroes[static_cast<size_t>(m_inventoryHero)];
    if (m_inventoryFresh) {
        m_inventoryFresh = false;
        return;
    }
    khy::InputMap& in = m_input->map(h.player);
    const int n = static_cast<int>(m_roster.weapons.size());
    if (in.pressed("horde.up")) m_inventoryRow = (m_inventoryRow + n - 1) % n;
    if (in.pressed("horde.down")) m_inventoryRow = (m_inventoryRow + 1) % n;
    if (in.pressed("horde.accept")) {
        equip(h, m_inventoryRow);
        m_inventoryHero = -1;
    } else if (in.pressed("horde.back") || in.pressed("horde.inventory")) {
        m_inventoryHero = -1;
    }
}

void HordeModule::updateHud() {
    if (!m_hudPage || !m_hudPage->loaded()) return;
    auto set = [this](std::string& field, const std::string& value, const char* var) {
        if (field == value) return;
        field = value;
        m_hudPage->set(var, field);
    };
    auto setBool = [this](bool& field, bool value, const char* var) {
        if (field == value) return;
        field = value;
        m_hudPage->set(var, field);
    };
    const khy::InputModule* input = m_input;
    auto prompt = [input](const std::string& text, int player) { return input ? input->promptText(text, player) : text; };

    // A panel per player here, in their part of the screen.
    std::vector<Hero*> here;
    for (auto& h : m_heroes)
        if (!h->remote) here.push_back(h.get());
    std::sort(here.begin(), here.end(), [](const Hero* a, const Hero* b) { return a->slot < b->slot; });
    const std::vector<khy::ViewRect> rects = khy::splitScreen(std::max(1, static_cast<int>(here.size())), true);
    std::vector<PlayerHud> players;
    const bool playing = m_phase != Phase::Lobby;
    for (size_t i = 0; playing && i < here.size(); ++i) {
        const Hero& h = *here[i];
        const khy::Combatant& c = m_combat.get(h.id);
        const Weapon& w = weaponOf(h);
        PlayerHud p;
        p.name = h.name;
        p.health = percent(c.healthFraction());
        p.stamina = percent(c.staminaFraction());
        p.low = c.alive() && c.healthFraction() < 0.25f;
        p.down = !c.alive();
        p.accent = hexColor(h.color);
        p.weapon = w.label;
        p.aiming = h.aiming && c.alive();
        p.drawing = h.drawing;
        p.charged = h.charged;
        if (w.kind == Weapon::Kind::Bow) {
            const float k = h.drawing ? std::min(1.0f, h.draw / std::max(0.1f, w.draw)) : 0.0f;
            p.charge = percent(k);
            p.ammo = h.drawing ? (k >= 1.0f ? "Full draw" : "Drawing") : "";
        } else if (w.kind == Weapon::Kind::Crossbow) {
            p.charge = percent(h.reload > 0.0f ? 1.0f - h.reload / std::max(0.1f, w.reload) : 1.0f);
            p.ammo = h.reload > 0.0f ? "Reloading" : "Loaded";
        } else {
            const float k = h.heavyHeld >= 0.0f ? std::min(1.0f, h.heavyHeld / std::max(0.2f, w.spin.charge)) : 0.0f;
            p.charge = percent(k);
            p.ammo = h.charged ? "Spin ready: let go" : h.combo > 0 && h.sinceSwing < 0.9f ? "Combo " + std::to_string(h.combo) + "/3" : "";
        }
        p.status = p.down ? "Down: back next wave" : "";
        const khy::ViewRect r = rects[std::min(i, rects.size() - 1)];
        p.x = percent(r.x);
        p.y = percent(r.y);
        p.w = percent(r.w);
        p.h = percent(r.h);
        players.push_back(p);
    }
    bool changed = players.size() != m_hud.players.size();
    for (size_t i = 0; !changed && i < players.size(); ++i) {
        const PlayerHud &a = players[i], &b = m_hud.players[i];
        changed = a.name != b.name || a.health != b.health || a.stamina != b.stamina || a.weapon != b.weapon || a.ammo != b.ammo || a.accent != b.accent ||
                  a.charge != b.charge || a.status != b.status || a.low != b.low || a.aiming != b.aiming || a.charged != b.charged || a.down != b.down ||
                  a.drawing != b.drawing || a.x != b.x || a.y != b.y || a.w != b.w || a.h != b.h;
    }
    if (changed) {
        m_hud.players = std::move(players);
        m_hudPage->set("players", playersValue(m_hud.players));
    }

    const int alive = aliveFoes();
    set(m_hud.wave, playing ? "Wave " + std::to_string(m_wave) : "", "wave");
    set(m_hud.left, playing ? std::to_string(alive + m_toSpawn) + " goblins left" : "", "left");
    set(m_hud.kills, playing ? std::to_string(m_kills) + " slain" : "", "kills");

    // A boss up: its name and health across the top.
    const Foe* boss = nullptr;
    for (const auto& f : m_foes)
        if (!f->dead && f->type && f->type->boss) boss = f.get();
    setBool(m_hud.bossShown, boss != nullptr, "boss_shown");
    if (boss) {
        set(m_hud.boss, boss->type->label, "boss");
        set(m_hud.bossHealth, percent(boss->health), "boss_health");
    }

    std::string banner, sub;
    switch (m_phase) {
    case Phase::Lobby:
        break;
    case Phase::Intro:
        banner = "Wave " + std::to_string(m_wave);
        sub = std::to_string(m_waveSize) + " goblins are coming";
        if (m_bossToSpawn >= 0 && m_bossToSpawn < static_cast<int>(m_roster.bosses.size()))
            sub += ", and " + m_roster.bosses[static_cast<size_t>(m_bossToSpawn)].label;
        break;
    case Phase::Fighting:
        if (m_morale < 0.15f && alive > 0 && !boss) banner = "They're breaking!";
        break;
    case Phase::Cleared:
        banner = "Wave " + std::to_string(m_wave) + " beaten";
        sub = "Catch your breath";
        break;
    case Phase::Overrun:
        banner = "Overrun";
        sub = "Wave " + std::to_string(m_wave) + ", " + std::to_string(m_kills) + " goblins slain." + (netClient() ? " The host starts again." : " {horde.again} to try again");
        break;
    }
    set(m_hud.banner, banner, "banner");
    set(m_hud.sub, prompt(sub, here.empty() ? 0 : here.front()->player), "sub");

    // The controls (for the first player here, on their device).
    std::string hint;
    if (playing && !here.empty() && m_phase != Phase::Overrun) {
        const Hero& h = *here.front();
        const bool keyboard = !input || input->promptStyle(h.player) == khy::PromptStyle::Keyboard;
        const Weapon& w = weaponOf(h);
        std::string moves;
        if (w.kind == Weapon::Kind::Bow) moves = "{horde.aim} aim  ·  hold {horde.attack} draw, let go to shoot  ·  {horde.heavy} kick";
        else if (w.kind == Weapon::Kind::Crossbow) moves = "{horde.aim} aim  ·  {horde.attack} shoot  ·  {horde.heavy} kick";
        else moves = "{horde.attack} combo  ·  {horde.heavy} heavy (hold: spin)  ·  {horde.block} block";
        hint = std::string(keyboard && !m_captured && h.slot == 0 ? "{mouse:left} take the mouse  ·  " : "") + "{move} move  ·  " + moves +
               "  ·  {horde.roll} roll  ·  {horde.swap} next weapon  ·  {horde.inventory} inventory";
        hint = prompt(hint, h.player);
    }
    set(m_hud.hint, hint, "hint");

    // The inventory, over its player's part of the screen.
    const bool open = m_inventoryHero >= 0;
    setBool(m_hud.inventory, open, "inventory");
    if (open) {
        const Hero& h = *m_heroes[static_cast<size_t>(m_inventoryHero)];
        std::vector<InventoryRow> rows;
        for (size_t i = 0; i < m_roster.weapons.size(); ++i) {
            const Weapon& w = m_roster.weapons[i];
            InventoryRow r;
            r.label = w.label;
            r.kind = kindName(w.kind);
            r.line = aboutWeapon(w.kind);
            r.focused = static_cast<int>(i) == m_inventoryRow;
            r.equipped = static_cast<int>(i) == h.weapon;
            rows.push_back(r);
        }
        bool rowsChanged = rows.size() != m_hud.rows.size();
        for (size_t i = 0; !rowsChanged && i < rows.size(); ++i)
            rowsChanged = rows[i].label != m_hud.rows[i].label || rows[i].focused != m_hud.rows[i].focused || rows[i].equipped != m_hud.rows[i].equipped;
        if (rowsChanged) {
            m_hud.rows = std::move(rows);
            m_hudPage->set("rows", rowsValue(m_hud.rows));
        }
        set(m_hud.inventoryTitle, "Inventory: " + h.name, "inventory_title");
        set(m_hud.inventoryHint, prompt("{horde.up} {horde.down} choose  ·  {horde.accept} equip  ·  {horde.back} close", h.player), "inventory_hint");
        size_t i = 0;
        while (i < here.size() && here[i] != &h) ++i;
        const khy::ViewRect r = rects[std::min(i, rects.size() - 1)];
        set(m_hud.invX, percent(r.x), "inv_x");
        set(m_hud.invY, percent(r.y), "inv_y");
        set(m_hud.invW, percent(r.w), "inv_w");
        set(m_hud.invH, percent(r.h), "inv_h");
    }
}

} // namespace horde
