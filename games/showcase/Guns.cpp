// Guns, grenades and explosions in kke_demo (Kees, 2026-10-03: "a gun to
// shoot things and see destruction", "guns, explosions"). Equip the rifle
// or the pistol in your right hand (the bag, or picking one up with the
// hand empty) and the trigger (RT, left click) fires it where the
// crosshair is; aim (LT, right click) brings it up to the eye and the
// camera in over the shoulder. Rounds come out of the bag as the gun
// reloads: by itself when it runs dry, or with the pickup button (F, X on a
// controller) when nothing to pick up is in reach; the HUD shows the
// buttons (Kees 2026-11-15: "I don't know how to reload or shoot"). The
// magazine is kke::Magazine, the same as the destruction demo's guns.
// A grenade in the right hand is thrown instead.
//
// A bullet flies (kke::Projectiles, task 188; Kees 2026-11-15: "the bullets
// need to be physical ... they also need to touch the object they're
// hitting"): out of the muzzle along the barrel, which the arms first bring
// onto the crosshair (kke::ShotGate holds the shot until it is, kke/GunAim.h),
// dropping and slowing, through Jolt and FEMFX: whichever is in its way.
// What it hits gets its momentum there (x m_bulletPush, the panel's "Bullet
// push"): a crate jumps, a FEMFX pane takes it on the corners round the
// spot and cracks; thin wood and glass let it through, steel glances it
// off. A piece of a script's breakable (break-the-targets' blocks, Lua
// breakable.box) wears and breaks the way the destruction demo's walls do
// (kke/BulletDamage.h). Where it stops it stays (kke::StuckRounds, one
// small mesh for all of them) and leaves a hole on what doesn't move.
// Each one draws a streak along its flight (kke::ShotTrails).
// Red barrels (Range.cpp) and grenades explode:
// kke::physicsBlast pushes everything in both physics engines, FEMFX
// walls crack, and nearby barrels go up after them.
//
// The sounds are recordings from the sound library (task 145): the events
// gun.rifle, gun.pistol, gun.dry_fire, gun.reload and explosion.

#include "ShowcaseModule.h"
#include "Geometry.h"

#include "kke/Application.h"
#include "kke/Index.h"
#include "kke/Log.h"
#include "kke/PhysicsWorld.h"
#include "kke/WeaponSounds.h"
#include "kke/ScriptBreakables.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/RigidBodyModule.h"
#if KKE_ENABLE_FEMFX
#include "kke/modules/PhysicsModule.h"
#endif

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace kke_showcase {

using namespace layout;

namespace {

constexpr float kAimRange = 400.0f;   // m the crosshair and bullets reach
constexpr float kGunUpAfterShot = 0.8f; // s the gun stays raised after firing from the hip
constexpr uint32_t kStone = 1, kWood = 2, kMetal = 3;

uint32_t nextRandom(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float random01(uint32_t& s) { return static_cast<float>(nextRandom(s) >> 8) * (1.0f / 16777216.0f); }

// Columns made unit length (bone matrices can carry the model's scale).
glm::mat3 unscaled(const glm::mat4& m) {
    return glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])));
}

} // namespace

void ShowcaseModule::buildGuns() {
    m_fx = std::make_unique<kke::ParticleEffects>(*m_app);
    m_fxLib = std::make_unique<kke::ParticleLibrary>(*m_fx);
    m_trailMesh = std::make_unique<kke::DynamicMeshRenderer>(*m_app);
    m_roundMesh = std::make_unique<kke::DynamicMeshRenderer>(*m_app);
    m_app->prepareDecals(); // now, not on the first bullet hole
}

// The rounds in flight, made with the physics world.
void ShowcaseModule::ensureShots() {
    if (m_shots || !m_rigid) return;
    m_shots = std::make_unique<kke::Projectiles>(m_rigid->world());
    m_shots->hitsDebris = true; // loose rubble takes bullets too
    m_shots->materialAt = [this](const kke::RigidWorld::RayHit& h) { return bulletMaterial(h); };
    m_shots->onHit = [this](const kke::Projectiles::Hit& h) { onBulletHit(h); };
#if KKE_ENABLE_FEMFX
    if (m_femfx) {
        m_shots->otherCast = [this](const glm::vec3& from, const glm::vec3& dir, float reach) { return m_femfx->physicsRaycast(from, dir, reach); };
        // On the corners within 6 cm of the spot: it dents and cracks there.
        m_shots->otherPush = [this](const kke::IPhysicsWorld::Hit& o, const glm::vec3& impulse) {
            const bool took = m_femfx->physicsImpulse(o.body, o.point, impulse, 0.06f);
            if (m_demoGuns >= 0.0f && !took) kke::log::get(name())->warn("guns: the FEMFX object {} took no push", o.body);
        };
    }
#endif
}

// What a bullet meets: the scripts' breakables by their material, the
// range's things by theirs; the ground and the rest stop it.
kke::ProjectileMaterial ShowcaseModule::bulletMaterial(const kke::RigidWorld::RayHit& h) {
    using P = kke::Projectiles;
    if (kke::ScriptBreakables* sb = scriptBreakables(); sb && m_wear) {
        uint32_t object = 0, chunk = 0;
        if (kke::breakablePieceAt(sb->rigid(), h.body, h.point, object, chunk)) {
            const std::string m = m_wear->materialOf(object, chunk);
            if (m == "glass" || m == "ice") return P::glass();
            if (m == "wood") return P::wood();
            if (m == "iron" || m == "steel") return P::steel();
            return P::brick();
        }
    }
    if (h.material == kMetal) return P::steel();
    if (h.material == kWood) return P::wood();
    if (h.material == kStone) return P::concrete();
    kke::ProjectileMaterial soil = P::concrete(); // the ground, a road, a building: it stops in it
    soil.ricochetBelow = 0.0f;
    return soil;
}

// Physics time: the rounds fly one step, after the world's.
void ShowcaseModule::stepShots(float dt) {
    if (!m_shots) return;
    m_shots->pushScale = m_bulletPush;
    m_shots->step(dt);
    m_trails.flown(*m_shots);
}

// Every frame: the streaks fade, stuck rounds follow what they are in.
void ShowcaseModule::drawShots(float dt) {
    if (!m_rigid || !m_trailMesh) return;
    m_trails.update(dt);
    kke::RigidWorld& w = m_rigid->world();
    m_rounds.update(w);
    static std::vector<kke::Vertex> v;
    static std::vector<uint32_t> idx;
    v.clear();
    idx.clear();
    m_trails.build(m_app->camera().position, v, idx);
    m_trailIndices = idx.size();
    if (!idx.empty()) m_trailMesh->upload(v, idx);
    v.clear();
    idx.clear();
    m_rounds.build(w, v, idx);
    m_roundIndices = idx.size();
    if (!idx.empty()) m_roundMesh->upload(v, idx);
}

const ShowcaseModule::GunDef* ShowcaseModule::gunInHand() const {
    // Muzzles where Items.cpp builds the barrels (item space, X along the barrel).
    static const GunDef kGuns[] = {
        { "rifle", "ammo_rifle", 30, 0.11f, true, 1.6f, { 0.68f, 0.085f, 0.0f }, kke::Projectiles::rifle().mass, 850.0f },
        { "pistol", "ammo_pistol", 12, 0.16f, false, 1.1f, { 0.145f, 0.062f, 0.0f }, kke::Projectiles::pistol().mass, 380.0f },
    };
    const kke::InventoryItem* it = m_inv.equipped(kke::EquipSlot::RightHand);
    if (!it || m_held.body != kke::RigidWorld::kNoBody) return nullptr;
    for (const GunDef& g : kGuns)
        if (it->id == g.id) return &g;
    return nullptr;
}

bool ShowcaseModule::grenadeInHand() const {
    const kke::InventoryItem* it = m_inv.equipped(kke::EquipSlot::RightHand);
    return it && it->id == "grenade" && m_held.body == kke::RigidWorld::kNoBody;
}

// A sound event of the sound library (assets/sounds/sound_events.yaml):
// silent, with one log line, when this machine's library has no file for it.
void ShowcaseModule::playSound(std::string_view event, const glm::vec3& at, float gain, float range) {
    if (kke::AudioModule* audio = m_app->getModule<kke::AudioModule>()) audio->playEvent(event, at, gain, 0.5f, range);
}

// Each gun keeps its own magazine (swap guns and back: the rounds are still in it).
kke::Magazine& ShowcaseModule::magazine(const GunDef& gun) {
    auto it = m_mags.find(gun.id);
    if (it == m_mags.end()) it = m_mags.emplace(gun.id, kke::Magazine(gun.magazine, gun.reload)).first;
    return it->second;
}

// The reload button (pickup with nothing to pick up in reach): tops the
// magazine up from the bag.
bool ShowcaseModule::reloadGun() {
    const GunDef* gun = gunInHand();
    if (!gun) return false;
    kke::Magazine& mag = magazine(*gun);
    if (mag.reloading()) return true;
    if (mag.full()) {
        toast("The magazine is full");
        return true;
    }
    if (!mag.startReload(m_inv.count(gun->ammo))) {
        const kke::ItemDef* ammo = m_items.find(gun->ammo);
        toast(std::string("No ") + (ammo ? ammo->name : gun->ammo) + " in your bag");
        return true;
    }
    playSound("gun.reload", m_rigid->world().characterPosition(m_player) + glm::vec3(0, 1.2f, 0), 0.5f, 20.0f);
    return true;
}

// The scripts' rigid breakables (Lua breakable.box on Jolt), and the wear
// on their pieces that bullets add (kke/BulletDamage.h).
kke::ScriptBreakables* ShowcaseModule::scriptBreakables() {
#if KKE_ENABLE_LUA
    auto* scripts = m_app->getModule<kke::ScriptModule>();
    kke::ScriptBreakables* b = scripts ? scripts->rigidBreakables() : nullptr;
    if (b != m_wearOn) {
        m_wear = b ? std::make_unique<kke::PieceWear>(*b) : nullptr;
        m_wearOn = b;
    }
    return b;
#else
    return nullptr;
#endif
}

// From readActions: the trigger and aim, while a gun or a grenade is in hand.
void ShowcaseModule::updateGuns(float dt, bool fireHeld, bool firePressed, bool aimHeld) {
    m_gunCooldown -= dt;
    m_sinceShot += dt;
    using State = kke::Locomotion::State;
    const State st = m_loco->state();
    const bool free = st == State::Ground || st == State::Air;
    const GunDef* gun = gunInHand();
    m_aimWanted = free && armed() && (aimHeld || m_sinceShot < kGunUpAfterShot);
    // The camera in over the shoulder while aim is held.
    const float want = free && armed() && aimHeld ? 1.0f : 0.0f;
    if (m_aimBlend <= 0.001f && want == 0.0f) {
        m_armBase = m_rig.settings.armLength; // the player's own zoom
        m_fovBase = m_rig.settings.fovDegrees;
    }
    m_aimBlend += (want - m_aimBlend) * (1.0f - std::exp(-12.0f * dt));
    if (m_aimBlend > 0.001f) {
        m_rig.settings.armLength = m_armBase + (1.5f - m_armBase) * m_aimBlend;
        m_rig.settings.fovDegrees = m_fovBase + (44.0f - m_fovBase) * m_aimBlend;
    }

    // Where the crosshair is: the camera's ray (the script sets it itself).
    if (!m_demoAim) {
        const kke::Camera& cam = m_app->camera();
        const glm::vec3 dir = glm::normalize(cam.target - cam.position);
        const kke::IPhysicsWorld::Hit h = kke::physicsRaycast(m_app->findCapability<kke::IPhysicsWorld>(), cam.position, dir, kAimRange);
        m_aimPoint = h.hit ? h.point : cam.position + dir * kAimRange;
    }

    // Reloading: the rounds come out of the bag when it's done
    // (kke::Magazine; empty with rounds in the bag, it starts by itself).
    m_reloading = false;
    if (gun) {
        kke::Magazine& mag = magazine(*gun);
        if (const int taken = mag.update(dt, m_inv.count(gun->ammo)); taken > 0) {
            m_inv.removeById(gun->ammo, taken);
            m_invDirty = true;
            kke::log::get(name())->info("guns: {} reloaded, {} in it, {} left in the bag", gun->id, mag.loaded, m_inv.count(gun->ammo));
        }
        if (mag.reloadStarted()) playSound("gun.reload", m_rigid->world().characterPosition(m_player) + glm::vec3(0, 1.2f, 0), 0.5f, 20.0f);
        m_reloading = mag.reloading();
        if (m_reloading) return;
        const bool pull = gun->automatic ? fireHeld : firePressed;
        // The trigger asks for a shot; it leaves once the arms have the barrel
        // on the crosshair (from the hip that is a moment: the gun comes up,
        // the body turns), not the frame the trigger went down (task 188).
        if (m_shotGate.waiting()) {
            m_sinceShot = 0.0f; // the gun up, the body turned to the aim
            const float off = m_muzzleValid ? kke::barrelOffTarget(m_gunWorld, gun->muzzle, glm::vec3(1, 0, 0), m_aimPoint) : 0.0f;
            if (m_shotGate.update(dt, off) && mag.fire() == kke::Magazine::Shot::Fired) {
                fireGun(*gun);
                m_gunCooldown = gun->interval;
                if (m_demoGuns >= 0.0f && m_shotGate.lastWait() > 0.0f)
                    kke::log::get(name())->info("guns: the shot waited {:.0f} ms for the barrel ({:.1f} deg off when it left)", m_shotGate.lastWait() * 1000.0f, off);
            }
        } else if (pull && m_gunCooldown <= 0.0f && !mag.empty()) {
            m_shotGate.request();
            m_sinceShot = 0.0f;
            const float off = m_muzzleValid ? kke::barrelOffTarget(m_gunWorld, gun->muzzle, glm::vec3(1, 0, 0), m_aimPoint) : 0.0f;
            if (m_shotGate.update(0.0f, off) && mag.fire() == kke::Magazine::Shot::Fired) { // already on line (aiming): now
                fireGun(*gun);
                m_gunCooldown = gun->interval;
            }
        } else if (pull && m_gunCooldown <= 0.0f) {
            if (mag.fire() == kke::Magazine::Shot::Fired) { // (not reached: empty)
                fireGun(*gun);
                m_gunCooldown = gun->interval;
            } else if (firePressed) {
                playSound("gun.dry_fire", m_muzzleValid ? m_muzzle : m_aimPoint, 0.5f, 20.0f);
                if (m_inv.count(gun->ammo) == 0) {
                    const kke::ItemDef* ammo = m_items.find(gun->ammo);
                    toast(std::string("No ") + (ammo ? ammo->name : gun->ammo) + " in your bag");
                }
                m_gunCooldown = 0.3f;
            }
        }
    } else if (grenadeInHand() && firePressed && m_gunCooldown <= 0.0f) {
        throwGrenade();
        m_gunCooldown = 0.8f;
    }
}

void ShowcaseModule::fireGun(const GunDef& gun) {
    ensureShots();
    const kke::Camera& cam = m_app->camera();
    const glm::vec3 view = glm::normalize(cam.target - cam.position);
    // From the muzzle when the gun is drawn, else (first person) from just under the eye.
    const glm::vec3 right = glm::normalize(glm::cross(view, glm::vec3(0, 1, 0)));
    const glm::vec3 from = m_muzzleValid ? m_muzzle : cam.position + view * 0.6f + right * 0.15f - glm::vec3(0, 0.15f, 0);
    glm::vec3 dir = m_aimPoint - from;
    dir = glm::length(dir) > 0.5f ? glm::normalize(dir) : view;
    // From the hip it scatters a little; aimed, hardly at all.
    const float spread = glm::radians(m_aimBlend > 0.5f ? 0.25f : 1.6f);
    const glm::vec3 up = glm::normalize(glm::cross(right, dir));
    dir = glm::normalize(dir + right * ((random01(m_shotSeed) - 0.5f) * 2.0f * spread) + up * ((random01(m_shotSeed) - 0.5f) * 2.0f * spread));
    const bool rifle = std::string(gun.id) == "rifle";
    kke::Projectiles::Type type = rifle ? kke::Projectiles::rifle() : kke::Projectiles::pistol();
    type.mass = gun.bulletMass;
    // It leaves the muzzle at the speed of its round, plus the shooter's own.
    if (m_shots) m_shots->fire(from, dir * gun.bulletSpeed + m_rigid->world().characterVelocity(m_player), type);
    if (m_demoGuns >= 0.0f)
        kke::log::get(name())->info("guns: fired from {:.2f} {:.2f} {:.2f} along {:.3f} {:.3f} {:.3f} at {:.0f} m/s", from.x, from.y, from.z, dir.x, dir.y, dir.z,
                                    gun.bulletSpeed);

    m_fxLib->play("muzzle_flash", { from, dir });
    m_flash = 0.05f;
    m_flashStrength = 8.0f;
    m_flashAt = from + dir * 0.2f;
    m_flashColor = glm::vec3(1.0f, 0.75f, 0.4f);
    playSound(rifle ? "gun.rifle" : "gun.pistol", from, 1.0f, 400.0f);
    // Kick: the view climbs a little.
    m_rig.addLook((random01(m_shotSeed) - 0.5f) * 0.5f, rifle ? 0.6f : 1.2f);
    m_sinceShot = 0.0f;
}

// A bullet met something (kke::Projectiles has already pushed it with the
// round's momentum): the marks, the dust, the sound, the damage.
void ShowcaseModule::onBulletHit(const kke::Projectiles::Hit& h) {
    m_trails.hit(h); // the last stretch of its streak, up to where it struck
    kke::RigidWorld& w = m_rigid->world();
    const glm::vec3 p = h.point;
    const float speed = glm::length(h.velocity);
    const glm::vec3 dir = speed > 1e-3f ? h.velocity / speed : -h.normal;
    const float floor = groundHeight(p.x, p.z);
    const float size = std::clamp(std::sqrt(h.energy / 1500.0f), 0.35f, 1.4f);
    if (h.other) {
        // A FEMFX object: it took the momentum on its corners round the spot
        // (cracks show as its pieces break, updateEffects makes their dust).
        // It wears there too (task 188b): FEMFX forgets a hit, so the
        // piece it landed in keeps its energy and enough rounds break it.
#if KKE_ENABLE_FEMFX
        const bool wore = m_femfx && m_bulletWear > 0.0f && m_femfx->physicsWear(h.otherBody, p, h.energy * m_bulletWear, 0.12f);
#else
        const bool wore = false;
#endif
        m_fxLib->play("stone_chips", { p, h.normal, glm::vec3(0.0f), 0.5f * size, floor });
        if (kke::AudioModule* audio = m_app->getModule<kke::AudioModule>()) audio->playImpact(p, kStone, 0.6f, nextRandom(m_shotSeed), 1.0f);
        if (m_demoGuns >= 0.0f)
            kke::log::get(name())->info("guns: hit a FEMFX object at {:.2f} {:.2f} {:.2f}, {:.1f} N s into it, {:.0f} J{}", p.x, p.y, p.z, h.mass * speed * m_bulletPush,
                                        h.energy, wore ? " of wear" : "");
        return;
    }
    if (h.body == kke::RigidWorld::kNoBody) return;
    const bool moves = w.mass(h.body) > 0.0f;
    // A hole (or a crack in glass) where it went in or came out, on what
    // doesn't move: a decal stays where it is put.
    auto hole = [&](bool glass) {
        if (!m_bulletHoles || moves) return;
        kke::Decal d;
        d.texture = glass ? "crack" : "hole";
        d.position = p;
        d.normal = h.normal;
        d.size = (glass ? 0.12f : 0.035f) * std::clamp(std::sqrt(h.energy / 500.0f), 0.7f, 2.0f) * (h.exit ? 1.5f : 1.0f) * (h.ricochet ? 0.6f : 1.0f);
        d.depth = 0.04f;
        d.angle = float(m_shots ? m_shots->fired() : 0) * 2.399f;
        if (m_holes.size() >= 96) {
            m_app->removeDecal(m_holes.front());
            m_holes.erase(m_holes.begin());
        }
        if (const kke::DecalId id = m_app->placeDecal(d)) m_holes.push_back(id);
    };
    auto stick = [&] {
        // Not in steel: a round flattens and falls off it.
        if (m_bulletsStick && h.stopped && h.material != kMetal) m_rounds.add(w, h.body, p, h.velocity, h.mass > 0.009f ? 1.1f : 0.75f);
    };
    // A piece of a script's breakable: it wears and breaks as the destruction demo's walls do.
    if (kke::ScriptBreakables* sb = scriptBreakables(); sb && m_wear && !h.exit) {
        const kke::BulletHit bh = kke::bulletIntoBreakable(*sb, *m_wear, h.body, p, dir, h.normal, h.mass, speed, kke::BulletDamage{}, !h.ricochet);
        if (bh.piece) {
            const bool glass = bh.material == "glass" || bh.material == "ice";
            const bool wood = bh.material == "wood";
            const bool metal = bh.material == "iron" || bh.material == "steel";
            m_fxLib->play(metal ? "sparks" : glass ? "glass_shatter" : wood ? "wood_chips" : "stone_chips", { p, h.normal, glm::vec3(0.0f), 0.5f * size, floor });
            for (const kke::PieceWear::Broke& b : bh.broke)
                m_fxLib->play(glass ? "glass_shatter" : wood ? "wood_chips" : "stone_chips", { b.centre, h.normal, glm::vec3(0.0f), 0.8f, floor });
            if (kke::AudioModule* audio = m_app->getModule<kke::AudioModule>())
                audio->playImpact(p, metal ? kMetal : wood ? kWood : kStone, 0.7f, nextRandom(m_shotSeed), 1.0f);
            if (m_demoGuns >= 0.0f)
                kke::log::get(name())->info("guns: hit a script breakable ({}) at {:.2f} {:.2f} {:.2f}, {} joint(s) cut, {} piece(s) broke{}", bh.material, p.x, p.y, p.z,
                                            bh.jointsCut, bh.broke.size(), h.through ? ", went through" : h.stopped ? ", stuck in it" : "");
            hole(glass);
            if (bh.broke.empty()) stick();
            return;
        }
    }
    if (m_demoGuns >= 0.0f)
        kke::log::get(name())->info("guns: hit body {} (material {}) at {:.2f} {:.2f} {:.2f}{}{}", h.body, h.material, p.x, p.y, p.z, moves ? ", pushed it" : "",
                                    h.ricochet ? ", glanced off" : h.through ? (h.exit ? ", came out" : ", went through") : h.material == kMetal ? ", flattened on it" : ", stuck in it");
    // What it hit: a barrel lights (a dummy's limb, a plate, a crate: the push did it).
    if (!h.exit)
        for (RangeThing& r : m_range)
            if (r.body == h.body && r.kind == RangeKind::Barrel && r.fuse < 0.0f) r.fuse = 0.1f;
    const char* effect = h.material == kMetal ? "sparks" : h.material == kWood ? "wood_chips" : h.material == kStone ? "stone_chips" : "impact_dirt";
    m_fxLib->play(effect, { p, h.normal, glm::vec3(0.0f), (h.material == kMetal ? 0.6f : 0.5f) * size, floor });
    if (kke::AudioModule* audio = m_app->getModule<kke::AudioModule>())
        audio->playImpact(p, h.material ? h.material : kStone, h.material == kMetal ? 0.9f : 0.5f, nextRandom(m_shotSeed), h.exit ? 0.6f : 1.0f);
    hole(false);
    stick();
}

void ShowcaseModule::throwGrenade() {
    const kke::InventoryItem* it = m_inv.equipped(kke::EquipSlot::RightHand);
    if (!it) return;
    kke::RigidWorld& w = m_rigid->world();
    const glm::vec3 chest = w.characterPosition(m_player) + glm::vec3(0, 1.5f, 0);
    const glm::vec3 from = m_muzzleValid ? m_muzzle : chest;
    glm::vec3 dir = m_aimPoint - from;
    dir = glm::length(dir) > 0.5f ? glm::normalize(dir) : m_loco->facing();
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Sphere;
    d.radius = 0.05f;
    d.mass = 0.45f;
    d.restitution = 0.3f;
    d.friction = 0.8f;
    d.material = kMetal;
    d.position = from + dir * 0.3f;
    d.velocity = dir * 14.0f + glm::vec3(0.0f, 3.5f, 0.0f) + w.characterVelocity(m_player);
    d.angularVelocity = glm::vec3(4.0f, 0.0f, 2.0f);
    const kke::RigidWorld::BodyId body = w.add(d);
    if (body == kke::RigidWorld::kNoBody) return;
    m_grenades.push_back({ body, 3.0f });
    // One fewer in the hand; the next from the bag takes its place.
    m_inv.remove(it->uid, 1);
    if (!m_inv.equipped(kke::EquipSlot::RightHand))
        for (const kke::InventoryItem& next : m_inv.items())
            if (next.id == "grenade" && next.slot < 0) {
                m_inv.equip(m_items, next.uid, kke::EquipSlot::RightHand);
                break;
            }
    syncEquipment();
    m_invDirty = true;
    m_sinceShot = 0.0f;
    kke::log::get(name())->info("guns: grenade thrown from {:.1f} {:.1f} {:.1f}, {} left", from.x, from.y, from.z, m_inv.count("grenade"));
}

// A blast at `at`: everything movable in both physics engines is pushed
// away (kke::physicsBlast), FEMFX walls crack, barrels near it go up
// after it, and there's a fireball, smoke, a flash and a boom.
void ShowcaseModule::explode(const glm::vec3& at, float power) {
    const float radius = 7.0f * power, speed = 16.0f * power;
    const size_t pushed = kke::physicsBlast(m_app->findCapability<kke::IPhysicsWorld>(), at, radius, speed);
    // The scripts' breakables crack round it, as a charge cracks the destruction demo's walls
    // (physicsBlast above throws what came loose).
    if (kke::ScriptBreakables* sb = scriptBreakables()) sb->rigid().blast(at, 900.0f * power, radius * 0.6f);
    kke::RigidWorld& w = m_rigid->world();
    for (RangeThing& r : m_range) {
        if (r.kind != RangeKind::Barrel || r.fuse >= 0.0f || r.body == kke::RigidWorld::kNoBody) continue;
        const float d = glm::length(w.position(r.body) - at);
        if (d < radius * 0.75f) r.fuse = 0.15f + 0.25f * d / radius; // a chain, one after another
    }
    for (Grenade& g : m_grenades)
        if (glm::length(w.position(g.body) - at) < radius * 0.5f) g.fuse = std::min(g.fuse, 0.1f);
    const float floor = groundHeight(at.x, at.z);
    mistGust(at, glm::vec3(0.0f), 14.0f * power + 4.0f, radius * 0.9f); // the blast throws the ground mist out in a ring
    m_fxLib->play("explosion", { at, glm::vec3(0, 1, 0), glm::vec3(0.0f), 1.5f * power, floor });
    m_fxLib->play("impact_dirt", { at, glm::vec3(0, 1, 0), glm::vec3(0.0f), 2.5f * power, floor });
    m_fxLib->play("shockwave", { glm::vec3(at.x, floor + 0.1f, at.z), glm::vec3(0, 1, 0), glm::vec3(0.0f), 1.5f * power, floor });
    m_flash = 0.3f;
    m_flashStrength = 60.0f * power;
    m_flashAt = at + glm::vec3(0, 1.0f, 0);
    m_flashColor = glm::vec3(1.0f, 0.55f, 0.2f);
    playSound("explosion", at, 1.0f, 900.0f);
    const float d = glm::length(m_app->camera().position - at);
    m_shake = std::max(m_shake, std::clamp(1.0f - d / 60.0f, 0.0f, 1.0f) * power);
    kke::log::get(name())->info("guns: explosion at {:.1f} {:.1f} {:.1f}, pushed {} bodies and pieces", at.x, at.y, at.z, pushed);
}

// The aim pose: on top of the walk, the gun up in front of the eye along
// the crosshair, the left hand on the rifle's fore-end (both hands on a
// pistol); a grenade back over the shoulder. CharacterIk fades it in.
void ShowcaseModule::aimHands(const kke::Pose& pose, const glm::mat4& toWorld) {
    if (!m_aimWanted || !m_ik.arm(kke::CharacterIk::Right).valid()) return;
    using Side = kke::CharacterIk::Side;
    const std::vector<glm::mat4> bones = kke::poseToModel(m_rigData, pose);
    auto shoulder = [&](Side s) {
        const kke::HumanArm& arm = m_ik.arm(s);
        return arm.valid() ? glm::vec3(toWorld * bones[static_cast<size_t>(arm.chain.upper)][3]) : glm::vec3(toWorld[3]) + glm::vec3(0, 1.4f, 0);
    };
    const glm::vec3 sr = shoulder(Side::Right), sl = shoulder(Side::Left);
    glm::vec3 d = m_aimPoint - sr;
    if (glm::length(d) < 1.5f) d = m_app->camera().target - m_app->camera().position;
    d = glm::normalize(d);
    const glm::vec3 right = glm::normalize(glm::cross(d, glm::vec3(0, 1, 0)));
    const glm::vec3 up = glm::cross(right, d);
    const bool leftFree = !m_inv.equipped(kke::EquipSlot::LeftHand);
    if (grenadeInHand()) {
        const glm::vec3 hand = sr + up * 0.25f - d * 0.15f + right * 0.08f;
        m_ik.hand(Side::Right, hand, hand - up * 0.3f + right * 0.3f);
        return;
    }
    const GunDef* gun = gunInHand();
    if (!gun) return;
    if (std::string(gun->id) == "rifle") {
        // The stock in the shoulder, the grip a hand in front of it.
        const glm::vec3 grip = sr + d * 0.3f - up * 0.06f - right * 0.04f;
        m_ik.hand(Side::Right, grip, grip - up * 0.35f + right * 0.3f - d * 0.1f);
        if (leftFree) {
            const glm::vec3 fore = grip + d * 0.36f + up * 0.02f;
            m_ik.hand(Side::Left, fore, fore - up * 0.35f - right * 0.3f);
        }
    } else {
        // Arms out, both hands on it, in front of the chest's middle.
        const glm::vec3 mid = (sl + sr) * 0.5f;
        const glm::vec3 grip = mid + d * 0.5f - up * 0.1f + right * 0.03f;
        m_ik.hand(Side::Right, grip, grip - up * 0.35f + right * 0.3f);
        if (leftFree) {
            const glm::vec3 cup = grip - right * 0.045f - up * 0.03f;
            m_ik.hand(Side::Left, cup, cup - up * 0.35f - right * 0.3f);
        }
    }
}

// The gun in the right hand, turned to point along the crosshair as the
// aim pose fades in (the hand's own turn says little about where it aims).
glm::mat4 ShowcaseModule::aimedGun(const glm::mat4& inHand) const {
    const float wgt = m_ik.handWeight(kke::CharacterIk::Right);
    const glm::vec3 pos(inHand[3]);
    glm::vec3 d = m_aimPoint - pos;
    if (glm::length(d) < 1.0f) d = m_app->camera().target - m_app->camera().position;
    d = glm::normalize(d);
    const glm::vec3 z = glm::normalize(glm::cross(d, glm::vec3(0, 1, 0)));
    const glm::vec3 y = glm::cross(z, d);
    const glm::quat aimed = glm::quat_cast(glm::mat3(d, y, z));
    const glm::quat held = glm::quat_cast(unscaled(inHand));
    const glm::quat q = glm::slerp(held, aimed, std::clamp(wgt, 0.0f, 1.0f));
    return glm::translate(glm::mat4(1.0f), pos) * glm::mat4_cast(q);
}

// Physics time (fixedUpdate): grenades' and barrels' fuses burn as the
// world moves, so a slow frame doesn't set one off early in mid-air.
void ShowcaseModule::tickFuses(float dt) {
    kke::RigidWorld& w = m_rigid->world();
    for (size_t k = 0; k < m_grenades.size();) {
        Grenade& g = m_grenades[k];
        g.fuse -= dt;
        if (g.fuse > 0.0f) {
            ++k;
            continue;
        }
        const glm::vec3 at = w.position(g.body);
        w.remove(g.body);
        m_grenades.erase(m_grenades.begin() + static_cast<std::ptrdiff_t>(k));
        explode(at + glm::vec3(0, 0.2f, 0), 0.8f);
    }
    for (RangeThing& r : m_range) {
        if (r.kind != RangeKind::Barrel || r.fuse < 0.0f || r.body == kke::RigidWorld::kNoBody) continue;
        r.fuse -= dt;
        if (r.fuse > 0.0f) continue;
        const glm::vec3 at = w.position(r.body);
        w.remove(r.body);
        r.body = kke::RigidWorld::kNoBody;
        explode(at, 1.0f);
    }
}

// Every frame: break effects, the bullets' streaks and stuck rounds, the
// flash light, the camera shake, the particles.
void ShowcaseModule::updateEffects(float dt) {
#if KKE_ENABLE_FEMFX
    if (m_femfx) {
        // Breaking makes chips and dust the colour of what broke.
        for (const kke::PhysicsModule::BreakEvent& b : m_femfx->frameBreaks()) {
            const int tex = b.material.textureId;
            const char* fx = tex == 4 ? "glass_shatter" : tex == 0 ? "wood_chips" : tex == 2 ? nullptr : "stone_chips";
            if (fx) m_fxLib->play(fx, { b.position, glm::vec3(0, 1, 0), glm::vec3(0.0f), std::clamp(b.size, 0.4f, 1.5f), groundHeight(b.position.x, b.position.z) });
        }
    }
#endif
    // The flash: a point light for a moment (lights[1]; the sun is [0]).
    kke::Light& l = m_app->lighting().lights[1];
    if (m_flash > 0.0f) {
        m_flash -= dt;
        l.enabled = true;
        l.isDirectional = false;
        l.position = m_flashAt;
        l.color = m_flashColor;
        l.intensity = m_flashStrength * std::clamp(m_flash / 0.08f, 0.0f, 1.0f);
    } else {
        l.enabled = false;
    }
    m_shake *= std::exp(-3.5f * dt);
    m_fxLib->update(dt, glm::vec3(1.0f, 0.0f, 0.4f));
    drawShots(dt);
}

void ShowcaseModule::renderTranslucent(const kke::RenderContext& ctx) {
    if (m_fx && m_fx->count()) m_fx->draw(ctx);
}

} // namespace kke_showcase
