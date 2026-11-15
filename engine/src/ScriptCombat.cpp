// combat.*: melee combat for Lua (kke/ScriptCombat.h, docs/COMBAT.md, task 175).
#include "kke/ScriptCombat.h"

#include "kke/LuaAux.h"
#include "kke/ModelAsset.h"
#include "kke/ScriptVM.h"
#include "kke/modules/ModelModule.h"

#include <lua.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <system_error>

namespace kke {

namespace {

const char* stateName(Combatant::State s) {
    switch (s) {
    case Combatant::State::Idle: return "idle";
    case Combatant::State::Windup: return "windup";
    case Combatant::State::Active: return "active";
    case Combatant::State::Recovery: return "recovery";
    case Combatant::State::Stunned: return "stunned";
    case Combatant::State::Dodging: return "dodging";
    case Combatant::State::Knockdown: return "knockdown";
    case Combatant::State::Dead: return "dead";
    }
    return "?";
}

bool sideOf(const char* s, SwingFrom& out) {
    if (!s) return false;
    const std::string t(s);
    if (t == "left") out = SwingFrom::Left;
    else if (t == "right") out = SwingFrom::Right;
    else if (t == "top" || t == "overhead") out = SwingFrom::Top;
    else if (t == "thrust") out = SwingFrom::Thrust;
    else if (t == "any") out = SwingFrom::Any;
    else return false;
    return true;
}

bool guardOf(const char* s, GuardSide& out) {
    if (!s) return false;
    const std::string t(s);
    if (t == "left") out = GuardSide::Left;
    else if (t == "right") out = GuardSide::Right;
    else if (t == "top") out = GuardSide::Top;
    else return false;
    return true;
}

bool finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

void setField(lua_State* L, const char* k, float v) {
    lua_pushnumber(L, static_cast<lua_Number>(v));
    lua_setfield(L, -2, k);
}
void setField(lua_State* L, const char* k, const char* v) {
    lua_pushstring(L, v);
    lua_setfield(L, -2, k);
}
void setBool(lua_State* L, const char* k, bool v) {
    lua_pushboolean(L, v ? 1 : 0);
    lua_setfield(L, -2, k);
}
void setVec(lua_State* L, const char* k, const glm::vec3& v) {
    ScriptVM::pushVec3(L, v);
    lua_setfield(L, -2, k);
}

void pushMove(lua_State* L, const MoveStart& s) {
    lua_createtable(L, 0, 10);
    setField(L, "move", s.move ? s.move->id.c_str() : "");
    setField(L, "input", s.move ? toString(s.move->input) : "light");
    setField(L, "clip", s.clip.c_str());
    // The clip names to try, first that exists.
    lua_createtable(L, 0, 0);
    if (s.move) {
        const std::vector<std::string> names = s.move->clipNames();
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
    }
    lua_setfield(L, -2, "clips");
    setField(L, "from", toString(s.from));
    setBool(L, "mirror", s.mirror);
    setField(L, "rate", s.rate);
    setField(L, "step", static_cast<float>(s.step));
    setField(L, "windup", s.attack.windup);
    setField(L, "active", s.attack.active);
    setField(L, "recovery", s.attack.recovery);
    setField(L, "length", s.attack.windup + s.attack.active + s.attack.recovery);
}

} // namespace

ScriptCombat::ScriptCombat() = default;
ScriptCombat::~ScriptCombat() = default;

void ScriptCombat::setFolders(std::vector<std::filesystem::path> folders) {
    m_folders = std::move(folders);
    m_weapons.clear();
}

const Weapon* ScriptCombat::weapon(const std::string& name, std::string* error) {
    if (auto it = m_weapons.find(name); it != m_weapons.end()) return &it->second;
    std::string why = "no weapon file " + name + ".combo.json in";
    for (const auto& dir : m_folders) {
        for (const char* ext : { ".combo.json", ".combo.yml", ".combo.yaml" }) {
            const std::filesystem::path p = dir / (name + ext);
            std::error_code ec;
            if (!std::filesystem::is_regular_file(p, ec)) continue;
            Weapon w;
            std::string err;
            if (!loadWeaponFile(p, w, &err)) {
                if (error) *error = err;
                return nullptr;
            }
            return &m_weapons.emplace(name, std::move(w)).first->second;
        }
        why += " " + dir.string();
    }
    if (error) *error = why;
    return nullptr;
}

void ScriptCombat::release(const std::string& source) {
    for (auto it = m_fighters.begin(); it != m_fighters.end();) {
        if (it->second.source == source) {
            m_world.remove(it->first);
            it = m_fighters.erase(it);
        } else {
            ++it;
        }
    }
}

ScriptCombat::Fighter* ScriptCombat::fighter(lua_State* L, int index, const char* fn) {
    const lua_Integer id = luaL_checkinteger(L, index);
    auto it = m_fighters.find(static_cast<CombatantId>(id));
    if (it == m_fighters.end()) {
        luaL_error(L, "%s: %d is not a fighter (combat.add)", fn, static_cast<int>(id));
        return nullptr;
    }
    return &it->second;
}

void ScriptCombat::follow(Fighter& f, float) {
    if (!f.item || !f.body || f.bone < 0 || !m_models) return;
    ModelModule* models = m_models();
    if (!models || !models->model(models->instanceModel(f.body)) || !models->model(models->instanceModel(f.item))) return;
    const std::vector<glm::mat4> bones = models->boneWorld(f.body);
    if (static_cast<size_t>(f.bone) >= bones.size()) return;
    const glm::mat4 hand = models->transform(f.body) * bones[static_cast<size_t>(f.bone)];
    const glm::mat4 held = hand * f.grip;
    models->setTransform(f.item, held);
    if (f.length > 0.0f) {
        // The blade along the weapon's own +Y, from just past the hand to its tip.
        const glm::vec3 base(held * glm::vec4(0.0f, 0.1f * f.length, 0.0f, 1.0f));
        const glm::vec3 tip(held * glm::vec4(0.0f, f.length, 0.0f, 1.0f));
        if (finite(base) && finite(tip)) m_world.get(f.id).setStrikeVolumes({ Capsule{ base, tip, f.radius } });
    }
}

void ScriptCombat::bind(ScriptVM& vm, std::function<ModelModule*()> models) {
    m_vm = &vm;
    m_models = std::move(models);

    // combat.weapons() -> {{name, title, grip, moves = {{id, input, clip, from = {...}, next = {...}}}}}
    vm.registerFunction("combat", "weapons", [this](lua_State* L) {
        std::vector<std::string> names;
        for (const auto& dir : m_folders) {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                const std::string n = e.path().filename().string();
                for (const char* ext : { ".combo.json", ".combo.yml", ".combo.yaml" })
                    if (n.ends_with(ext)) {
                        const std::string base = n.substr(0, n.size() - std::strlen(ext));
                        if (std::find(names.begin(), names.end(), base) == names.end()) names.push_back(base);
                    }
            }
        }
        std::sort(names.begin(), names.end());
        lua_createtable(L, static_cast<int>(names.size()), 0);
        int i = 0;
        for (const std::string& n : names) {
            const Weapon* w = weapon(n);
            if (!w) continue;
            lua_createtable(L, 0, 6);
            setField(L, "name", w->name.c_str());
            setField(L, "title", w->title.c_str());
            setField(L, "grip", w->grip.c_str());
            setBool(L, "shield", w->shield);
            setBool(L, "blunt", w->blunt);
            setField(L, "length", w->length);
            setField(L, "model", w->model.c_str());
            setField(L, "shieldModel", w->shieldModel.c_str());
            lua_createtable(L, static_cast<int>(w->moves.size()), 0);
            for (size_t m = 0; m < w->moves.size(); ++m) {
                const ComboMove& mv = w->moves[m];
                lua_createtable(L, 0, 5);
                setField(L, "id", mv.id.c_str());
                setField(L, "input", toString(mv.input));
                setField(L, "clip", mv.clip.c_str());
                setBool(L, "opener", mv.opener);
                lua_createtable(L, static_cast<int>(mv.from.size()), 0);
                for (size_t k = 0; k < mv.from.size(); ++k) {
                    lua_pushstring(L, toString(mv.from[k]));
                    lua_rawseti(L, -2, static_cast<lua_Integer>(k) + 1);
                }
                lua_setfield(L, -2, "from");
                lua_createtable(L, static_cast<int>(mv.next.size()), 0);
                for (size_t k = 0; k < mv.next.size(); ++k) {
                    lua_pushstring(L, mv.next[k].c_str());
                    lua_rawseti(L, -2, static_cast<lua_Integer>(k) + 1);
                }
                lua_setfield(L, -2, "next");
                lua_rawseti(L, -2, static_cast<lua_Integer>(m) + 1);
            }
            lua_setfield(L, -2, "moves");
            lua_rawseti(L, -2, ++i);
        }
        return 1;
    });

    // combat.add{team, weapon, build = "light"|"medium"|"heavy"|{mass, strength, agility}, hand, directional, health, pos, facing} -> id
    vm.registerFunction("combat", "add", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const int team = static_cast<int>(ScriptVM::fieldNumber(L, 1, "team", 0.0f));
        const std::string wname = ScriptVM::fieldString(L, 1, "weapon", "sword_shield");
        std::string why;
        const Weapon* w = weapon(wname, &why);
        if (!w) return luaL_error(L, "combat.add: %s", why.c_str());
        Build build = Build::medium();
        lua_getfield(L, 1, "build");
        if (lua_isstring(L, -1)) {
            const std::string b = lua_tostring(L, -1);
            if (b == "light") build = Build::light();
            else if (b == "heavy") build = Build::heavy();
            else if (b != "medium") return luaL_error(L, "combat.add: build must be light, medium, heavy or {mass, strength, agility}, not %s", b.c_str());
        } else if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            build.name = "custom";
            build.mass = ScriptVM::fieldNumber(L, t, "mass", build.mass);
            build.strength = ScriptVM::fieldNumber(L, t, "strength", build.strength);
            build.agility = ScriptVM::fieldNumber(L, t, "agility", build.agility);
            if (!(build.mass > 20.0f && build.mass < 400.0f && build.strength > 0.0f && build.agility > 0.0f))
                return luaL_error(L, "combat.add: build mass must be 20-400 kg and strength and agility above 0");
        }
        lua_pop(L, 1);
        const std::string hand = ScriptVM::fieldString(L, 1, "hand", "right");
        if (hand != "right" && hand != "left") return luaL_error(L, "combat.add: hand must be right or left");
        CombatStats st = CombatStats::fighter();
        st.maxHealth = ScriptVM::fieldNumber(L, 1, "health", st.maxHealth);
        if (!(st.maxHealth > 0.0f)) return luaL_error(L, "combat.add: health must be above 0");
        st.directionalGuard = ScriptVM::fieldBool(L, 1, "directional", true);
        st.parryWindow = w->parryWindow;
        st.blockAngle = w->blockAngle;
        st.parryReturn = ScriptVM::fieldNumber(L, 1, "parryReturn", st.parryReturn);
        st.parryReturn = std::clamp(st.parryReturn, 0.0f, 4.0f);
        st = build.apply(st);
        const CombatantId id = m_world.add(team, st);
        Fighter f;
        f.id = id;
        f.source = m_vm ? m_vm->currentSourceCopy() : std::string();
        f.combo = std::make_unique<ComboRunner>(*w, build, hand == "left" ? Hand::Left : Hand::Right);
        Combatant& c = m_world.get(id);
        c.place(ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f)), ScriptVM::fieldVec3(L, 1, "facing", glm::vec3(0.0f, 0.0f, -1.0f)));
        m_fighters.emplace(id, std::move(f));
        lua_pushinteger(L, static_cast<lua_Integer>(id));
        return 1;
    });

    // combat.remove(id)
    vm.registerFunction("combat", "remove", [this](lua_State* L) {
        const CombatantId id = fighter(L, 1, "combat.remove")->id;
        m_world.remove(id);
        m_fighters.erase(id);
        return 0;
    });

    // combat.place(id, feet, facing)
    vm.registerFunction("combat", "place", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.place");
        const glm::vec3 p = ScriptVM::toVec3(L, 2, glm::vec3(NAN)), d = ScriptVM::toVec3(L, 3, glm::vec3(NAN));
        if (!finite(p) || !finite(d)) return luaL_error(L, "combat.place: feet and facing must be Vecs");
        m_world.get(f->id).place(p, d);
        return 0;
    });

    // combat.press(id, "light"|"heavy" [, side]) : buffered, starts when it can
    vm.registerFunction("combat", "press", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.press");
        const std::string in = luaL_checkstring(L, 2);
        if (in != "light" && in != "heavy") return luaL_error(L, "combat.press: light or heavy, not %s", in.c_str());
        SwingFrom side = SwingFrom::Any;
        if (!lua_isnoneornil(L, 3) && !sideOf(lua_tostring(L, 3), side))
            return luaL_error(L, "combat.press: side must be left, right, top, thrust or any");
        f->combo->press(in == "heavy" ? MoveInput::Heavy : MoveInput::Light, side);
        return 0;
    });

    // combat.feint(id) -> true if the wind-up was taken back
    vm.registerFunction("combat", "feint", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.feint");
        lua_pushboolean(L, f->combo->feint(m_world.get(f->id)) ? 1 : 0);
        return 1;
    });

    // combat.block(id, on [, side]) : the guard up (to a side: left, right, top)
    vm.registerFunction("combat", "block", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.block");
        Combatant& c = m_world.get(f->id);
        if (!lua_isnoneornil(L, 3)) {
            GuardSide g = GuardSide::Right;
            if (!guardOf(lua_tostring(L, 3), g)) return luaL_error(L, "combat.block: side must be left, right or top");
            c.setGuard(g);
        }
        c.setBlocking(lua_toboolean(L, 2) != 0);
        return 0;
    });

    // combat.dodge(id) -> true if it rolled
    vm.registerFunction("combat", "dodge", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.dodge");
        lua_pushboolean(L, m_world.get(f->id).dodge() ? 1 : 0);
        return 1;
    });

    // combat.reset(id) : full health, stamina and poise (a new round)
    vm.registerFunction("combat", "reset", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.reset");
        m_world.get(f->id).reset();
        return 0;
    });

    // combat.getUp(id) : up early from a knockdown
    vm.registerFunction("combat", "getUp", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.getUp");
        m_world.get(f->id).getUp();
        return 0;
    });

    // combat.wield(id, body, item, {bone = "hand_r", length, radius, offset, turn}) : the item follows the
    // hand bone, and while a swing is active its blade is what hits. combat.wield(id, nil) lets go.
    vm.registerFunction("combat", "wield", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.wield");
        if (lua_isnoneornil(L, 2)) {
            f->body = f->item = 0;
            f->bone = -1;
            m_world.get(f->id).clearStrikeVolumes();
            return 0;
        }
        ModelModule* models = m_models ? m_models() : nullptr;
        if (!models) return luaL_error(L, "combat.wield: no model module in this game");
        const auto body = static_cast<uint32_t>(luaL_checkinteger(L, 2));
        const auto item = static_cast<uint32_t>(luaL_checkinteger(L, 3));
        const ModelData* rig = models->model(models->instanceModel(body));
        if (!rig) return luaL_error(L, "combat.wield: body %d is not a model instance", static_cast<int>(body));
        if (!models->model(models->instanceModel(item))) return luaL_error(L, "combat.wield: item %d is not a model instance", static_cast<int>(item));
        const Weapon& w = f->combo->weapon();
        std::string boneName = "hand_r";
        float length = w.length, radius = w.radius;
        glm::vec3 offset(0.0f), turn(0.0f);
        if (lua_istable(L, 4)) {
            boneName = ScriptVM::fieldString(L, 4, "bone", boneName);
            length = ScriptVM::fieldNumber(L, 4, "length", length);
            radius = ScriptVM::fieldNumber(L, 4, "radius", radius);
            offset = ScriptVM::fieldVec3(L, 4, "offset", offset);
            turn = ScriptVM::fieldVec3(L, 4, "turn", turn);
        }
        if (!finite(offset) || !finite(turn) || !std::isfinite(length) || !std::isfinite(radius))
            return luaL_error(L, "combat.wield: offset, turn, length and radius must be numbers");
        const int bone = rig->findBone(boneName);
        if (bone < 0) return luaL_error(L, "combat.wield: the body has no bone %s (models.boneNames lists them)", boneName.c_str());
        glm::mat4 g = glm::translate(glm::mat4(1.0f), offset);
        g = glm::rotate(g, glm::radians(turn.y), glm::vec3(0, 1, 0));
        g = glm::rotate(g, glm::radians(turn.x), glm::vec3(1, 0, 0));
        g = glm::rotate(g, glm::radians(turn.z), glm::vec3(0, 0, 1));
        f->body = body;
        f->item = item;
        f->bone = bone;
        f->grip = g;
        f->length = std::max(0.0f, length);
        f->radius = std::clamp(radius, 0.005f, 0.5f);
        return 0;
    });

    // combat.info(id) -> {state, phase, move, step, from, health, stamina, poise, ..., blocking, guard}
    vm.registerFunction("combat", "info", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.info");
        const Combatant& c = m_world.get(f->id);
        const ComboRunner& r = *f->combo;
        lua_createtable(L, 0, 24);
        setField(L, "state", stateName(c.state()));
        const float len = c.stateLength();
        setField(L, "phase", len > 0.0f ? std::clamp(c.stateTime() / len, 0.0f, 1.0f) : 0.0f);
        setField(L, "move", r.current() ? r.current()->id.c_str() : "");
        setField(L, "step", static_cast<float>(r.step()));
        setField(L, "from", toString(c.currentAttack().from));
        setField(L, "health", c.health());
        setField(L, "maxHealth", c.stats().maxHealth);
        setField(L, "stamina", c.stamina());
        setField(L, "maxStamina", c.stats().maxStamina);
        setField(L, "poise", c.poise());
        setField(L, "maxPoise", c.stats().maxPoise);
        setBool(L, "blocking", c.blocking());
        setField(L, "guard", toString(c.guard()));
        setBool(L, "canAttack", c.canAttack());
        setBool(L, "canFeint", c.canFeint());
        setBool(L, "held", c.held());
        setField(L, "windupLeft", c.windupLeft());
        setBool(L, "alive", c.alive());
        setField(L, "team", static_cast<float>(c.team()));
        setVec(L, "feet", c.feet());
        setVec(L, "facing", c.facing());
        setField(L, "weapon", r.weapon().name.c_str());
        setField(L, "build", r.build().name.c_str());
        setField(L, "hand", r.hand() == Hand::Left ? "left" : "right");
        setField(L, "speed", r.build().speed() * r.weapon().moveSpeed);
        return 1;
    });

    // combat.started(id) -> the move that began in the last combat.step (clip, mirror, rate...) or nil
    vm.registerFunction("combat", "started", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.started");
        if (!f->started) {
            lua_pushnil(L);
            return 1;
        }
        pushMove(L, f->start);
        return 1;
    });

    // combat.shot(id) -> the arrow's speed (m/s) if a bow let go in the last combat.step, else nil
    vm.registerFunction("combat", "shot", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.shot");
        if (f->shot > 0.0f) lua_pushnumber(L, static_cast<lua_Number>(f->shot));
        else lua_pushnil(L);
        return 1;
    });

    // combat.step(dt) -> {{attacker, target, outcome, damage, point, push, returned, attack, from, wrongGuard, hitStop, height}}
    vm.registerFunction("combat", "step", [this](lua_State* L) {
        const float dt = static_cast<float>(luaL_checknumber(L, 1));
        if (!(dt >= 0.0f && dt < 1.0f)) return luaL_error(L, "combat.step: dt must be 0 to 1 s");
        for (auto& [id, f] : m_fighters) {
            Combatant& c = m_world.get(id);
            f.combo->update(c, dt);
            f.started = f.combo->started() != nullptr;
            if (f.started) f.start = *f.combo->started();
            f.shot = f.combo->shot();
            follow(f, dt);
        }
        const std::vector<HitEvent>& events = m_world.step(dt);
        lua_createtable(L, static_cast<int>(events.size()), 0);
        for (size_t i = 0; i < events.size(); ++i) {
            const HitEvent& e = events[i];
            lua_createtable(L, 0, 13);
            setField(L, "attacker", static_cast<float>(e.attacker));
            setField(L, "target", static_cast<float>(e.target));
            setField(L, "outcome", toString(e.outcome));
            setField(L, "damage", e.damage);
            setVec(L, "point", e.point);
            setVec(L, "push", e.push);
            setVec(L, "returned", e.returned);
            setField(L, "attack", e.attack.c_str());
            setField(L, "from", toString(e.from));
            setBool(L, "wrongGuard", e.wrongGuard);
            setField(L, "hitStop", e.hitStop);
            setField(L, "height", e.heightFraction);
            setBool(L, "armored", e.armored);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
}

} // namespace kke
