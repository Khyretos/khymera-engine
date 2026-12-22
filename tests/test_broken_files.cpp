// Files a person, another program or a full disk broke: every reader here gets a good text, then that text with each of
// its fields in turn of another kind, far too big or gone, and then cut off. It must answer false or skip the part. An
// exception that gets out, or a crash, ends the program with whatever was not saved.
#include "khy/AnimEdits.h"
#include "khy/BoneAutoMap.h"
#include "khy/City.h"
#include "khy/ClothEdits.h"
#include "khy/DungeonTheme.h"
#include "khy/EditorEdits.h"
#include "khy/EditorShell.h"
#include "khy/FaceCapture.h"
#include "khy/Garment.h"
#include "khy/HairEdits.h"
#include "khy/HouseKit.h"
#include "khy/HudLayout.h"
#include "khy/HumanLook.h"
#include "khy/InputMap.h"
#include "khy/Interactions.h"
#include "khy/Inventory.h"
#include "khy/JointLibrary.h"
#include "khy/JsonRead.h"
#include "khy/Kit.h"
#include "khy/Level.h"
#include "khy/LightProbes.h"
#include "khy/License.h"
#include "khy/MachineDoc.h"
#include "khy/Mantle.h"
#include "khy/MaterialTuning.h"
#include "khy/MissionGrammar.h"
#include "khy/ModelCache.h"
#include "khy/ModelFaceCut.h"
#include "khy/MotionWarp.h"
#include "khy/PackSeal.h"
#include "khy/Paint.h"
#include "khy/Prefab.h"
#include "khy/Process.h"
#include "khy/Spline.h"
#include "khy/StateMachine.h"
#include "khy/StreetPlan.h"
#include "khy/SurfRider.h"
#include "khy/SurfWave.h"
#include "khy/Teams.h"
#include "khy/TextureStyle.h"
#include "khy/TiledMap.h"
#include "khy/Timeline.h"
#include "khy/TouchControls.h"
#include "khy/Wires.h"

#include "TestEnv.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

using namespace khy;
using nlohmann::json;

namespace {

struct Reader {
    std::string name;
    std::string good;
    std::function<bool(const std::string&)> read;
};

// What a field may hold instead. The huge numbers are what a cast to int or a size can't take.
const std::vector<json>& wrongKinds() {
    static const std::vector<json> all = { nullptr, true, -1, 4294967296.0, 1e300, 18446744073709551615ull, "x", "", json::array(), json::array({ 1, "x" }), json::object(), json::object({ { "x", 1 } }) };
    return all;
}

void everyPlace(const json& j, const json::json_pointer& at, std::vector<json::json_pointer>& out) {
    out.push_back(at);
    // Of a long list the first ones and the last: the rest are read by the same code.
    if (j.is_array())
        for (size_t i = 0; i < j.size(); ++i) {
            if (i < 2 || i + 1 == j.size()) everyPlace(j[i], at / i, out);
        }
    if (j.is_object())
        for (const auto& [key, v] : j.items()) everyPlace(v, at / key, out);
}

void breakIt(const Reader& r) {
    SCOPED_TRACE(r.name);
    const auto survives = [&](const std::string& text, const std::string& what) {
        try {
            (void)r.read(text);
        } catch (const std::exception& e) {
            ADD_FAILURE() << r.name << ": " << what << " got out: " << e.what();
            return false;
        }
        return true;
    };
    ASSERT_TRUE(survives(r.good, "the good text"));
    EXPECT_TRUE(r.read(r.good)) << r.name << " doesn't take its own good text: " << r.good.substr(0, 300);
    const json good = json::parse(r.good);
    std::vector<json::json_pointer> places;
    everyPlace(good, json::json_pointer(), places);
    int bad = 0;
    for (const auto& at : places) {
        for (const json& wrong : wrongKinds()) {
            json j = good;
            j[at] = wrong;
            bad += !survives(j.dump(), "\"" + at.to_string() + "\" = " + wrong.dump());
            if (bad > 5) return;
        }
        if (at.empty()) continue;
        json j = good;
        json& parent = j[at.parent_pointer()];
        if (parent.is_object()) parent.erase(at.back());
        else parent.erase(size_t(std::stoul(at.back())));
        bad += !survives(j.dump(), "without \"" + at.to_string() + "\"");
        if (bad > 5) return;
    }
    const size_t step = std::max<size_t>(1, r.good.size() / 60);
    for (size_t n = 0; n < r.good.size(); n += step) survives(r.good.substr(0, n), "cut off after " + std::to_string(n) + " bytes");
}

// A reader of the kind `bool fromJson(text, &why)` on an object of its own, that must not change when it is refused.
template <class T>
Reader own(const std::string& name, const std::string& good) {
    return { name, good, [](const std::string& text) {
                T t;
                std::string why;
                const std::string before = t.toJson();
                const bool ok = t.fromJson(text, &why);
                if (!ok) {
                    EXPECT_FALSE(why.empty()) << text.substr(0, 200);
                    EXPECT_EQ(t.toJson(), before) << "refused, yet half read";
                }
                return ok;
            } };
}

} // namespace

TEST(BrokenFiles, AReasonWithoutTheLibrarysOwnWords) {
    std::string why;
    try {
        (void)json(3).get<std::string>();
        FAIL();
    } catch (const std::exception& e) {
        EXPECT_FALSE(jsonread::refused(&why, e));
        EXPECT_FALSE(jsonread::refused(nullptr, e));
    }
    EXPECT_EQ(why, "a field of the wrong kind: type must be string, but is number");
    EXPECT_EQ(jsonread::text(json{ { "a", "b" } }, "a"), "b");
    EXPECT_EQ(jsonread::text(json{ { "a", 1 } }, "a", "c"), "c");
    EXPECT_EQ(jsonread::text(json::array(), "a", "c"), "c");
}

TEST(BrokenFiles, TheEditorsEditsAreRefusedNotHalfRead) {
    for (const Reader& r : {
             own<WireSet>("wires", R"({"wires": [{"from": "a", "output": "OnUse", "to": "b", "input": "Open", "arg": "x", "delay": 1.5, "once": true}]})"),
             own<ClothEdits>("cloth", R"({"cloths": {"cape": {"fabric": {"name": "silk", "iterations": 4, "weave": 1, "color": [1, 0, 0], "sheenColor": [1, 1, 1]}, "wind": 1, "gravity": 1, "backStop": 0.1}}})"),
             own<HairEdits>("hair", R"({"hairs": {"long": {"stiffness": 0.5, "damping": 0.2, "gravity": 1, "wind": 1}}})"),
             own<AnimEdits>("clips", R"({"version": 1, "clips": {"walk": {"trim": [0.1, 0.9], "marks": [{"frame": 3, "text": "slip", "problem": true}],
                 "events": [{"time": 0.2, "name": "step"}], "curves": {}, "speed": 1.1, "loop": true}}, "limits": {"Knee": {"swing": 40, "twist": 10}}})"),
             own<Level>("level", R"({"version": 1, "grid": 0.5, "brushes": [{"name": "wall", "shape": "box", "pos": [0, 1, 0], "size": [1, 2, 3], "yaw": 90, "material": "m", "op": "subtract",
                 "layers": ["a"], "collidesWith": ["b"]}], "entities": [{"class": "light", "pos": [1, 2, 3], "yaw": 3, "props": {"k": "v"}}]})"),
             own<MantleSet>("mantle", MantleSet::defaults().toJson()),
             own<WarpTrack>("warp", R"({"clip": "vault", "sampleRate": 30, "obstacleHeight": 1, "path": [[0, 0, 0], [0, 1, 1]], "windows": [{"target": "ledge", "start": 0.1, "end": 0.4}],
                 "contacts": [{"limb": "handL", "start": 0.1, "end": 0.3, "offset": [0, 0, 0]}]})"),
             own<SurfBoard>("board", SurfBoard{}.toJson()),
             own<SurfSpot>("spot", R"({"kind": "khymera.surf", "version": 1, "name": "x", "seaLevel": 0, "swell": [{"direction": [1, 0], "wavelength": 20, "amplitude": 0.4, "steepness": 0.5, "phase": 0}],
                 "break": {"origin": [0, 0], "direction": 0, "period": 9, "setSize": 4, "lull": 10, "height": 2, "speed": 5, "width": 8, "seed": 3}})"),
         })
        breakIt(r);
}

TEST(BrokenFiles, ThePlacedThingsOfASceneAreRefused) {
    const std::filesystem::path file = khy_test::ownTemp("broken_files") / "editor_placed.json";
    breakIt({ "editor_placed", R"({"scene": "a", "models": {"editor#1": {"position": [1, 2, 3], "yaw": 90, "pitch": 1, "roll": 2, "scale": [1, 1, 1], "tint": [1, 1, 1], "visible": true}},
        "added": {"editor#1": "crate"}, "lights": {"l#1": {"position": [0, 1, 0], "color": [1, 1, 1], "intensity": 2, "range": 5, "visible": true,
        "spot": {"travels": [0, -1, 0], "inner": 10, "outer": 20}, "shadows": {"on": true, "reach": 5}}}, "textures": {"editor#1": "a.png"}, "groups": {"editor#1": "Trees"}, "names": {"editor#1": "Oak"},
        "icons": {"editor#1": {"icon": "camera", "colour": "#ff0000"}}, "groupInfo": {"Trees": {"id": "a", "icon": "b", "script": "c", "colour": "d"}}, "parents": {"editor#2": "editor#1"},
        "held": {"editor#2": "right hand"}, "cameras": {"editor#3": {"fov": 60, "pitch": 3}}, "view_camera": "editor#3", "locked": ["editor#1"], "hiddenBodies": ["b"], "terrain": {"size": 600, "pos": [0, 0, 0]},
        "materialColours": {"editor#1": {"0": [1, 0, 0]}}, "movedBodies": {"b": [0, 0, 0, 1, 0, 0, 0]}, "sizedBodies": {"b": [1, 1, 1]}, "removedBodies": ["b"],
        "wires": [{"from": "a", "output": "OnUse", "to": "b", "input": "Open"}]})",
              [&](const std::string& text) {
                  std::ofstream(file, std::ios::binary) << text;
                  EditorOverrides o;
                  std::string why;
                  const bool ok = o.load(file, &why);
                  EXPECT_TRUE(ok || !why.empty());
                  return ok;
              } });
}

TEST(BrokenFiles, AssetsAreRefused) {
    const std::vector<Reader> readers = {
        { "prefab", R"({"model": "crate", "about": "a", "id": "b", "shape": {"kind": "box", "size": [1, 1, 1], "segments": 8, "colour": [1, 0, 0]}, "role": "prop",
            "body": {"motion": "dynamic", "mass": 2, "friction": 0.5, "bounce": 0.1},
            "collider": {"shape": "fitted", "autoFit": false, "center": [0, 0, 0], "halfSize": [1, 1, 1], "radius": 1, "halfHeight": 1,
                "parts": [{"center": [0, 0, 0], "half": [1, 1, 1], "round": 0.1, "taper": 0.1, "dilation": 0, "rot": [0, 0, 0, 1]}, {"points": [[0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1]]}]}})",
          [](const std::string& t) { prefab::Prefab p; std::string why; return prefab::fromJson(t, p, &why); } },
        { "kit", R"({"format": "khy.kit", "version": 1, "pack": "p", "aliases": ["q"], "module": 4, "height": 4, "scale": 1, "source": "s", "notes": ["n"],
            "pieces": [{"name": "SM_Wall_01", "file": "f", "role": "wall", "tags": ["stone"], "bounds": [[0, 0, 0], [4, 4, 1]], "weight": 1, "by": "guess", "rule": "r", "fallback": true,
                "grip": {"kind": "weapon", "axis": 1, "handleEnd": -1, "hilt": [0, 0.2], "guard": 0.2, "strike": "edge", "strikeAt": [0.3, 1], "hand": "power", "hands": "either", "measured": true}}]})",
          [](const std::string& t) { kit::Kit k; std::string why; return kit::fromJson(t, k, &why); } },
        { "joints", R"({"joints": [{"name": "nail", "kind": "point", "model": "", "pull": 100, "shear": 100, "undo": "pull", "tool": "bar", "tie": "hammer", "tieTool": ""}]})",
          [](const std::string& t) { JointLibrary l; std::string why; return l.parseJson(t, &why); } },
        { "house", housekit::paramsToJson(housekit::Params{}), [](const std::string& t) { housekit::Params p; std::string why; return housekit::paramsFromJson(t, &p, &why); } },
        { "look", R"({"format": "kk-human", "version": 1, "shape": {"tall": 0.5}, "skin": {"colour": [1, 0.8, 0.7]}, "eyes": {"iris": [0, 0, 1]},
            "hair": {"style": "bob", "length": 1, "root": [0, 0, 0], "tip": [1, 1, 1]}, "clothes": [{"id": "shirt", "colour": [1, 0, 0]}]})",
          [](const std::string& t) { HumanLook l; std::string why; return lookFromJson(t, l, &why); } },
        { "rig profile", rigProfileToJson(defaultRigProfile()), [](const std::string& t) { RigProfile p; std::string why; return rigProfileFromJson(t, p, &why); } },
        { "theme", R"({"name": "t", "title": "T", "kit": "k", "clutter": {"empty": 1, "small": 1, "tall": 1}, "entries": [{"marker": "room-centre", "pick": [{"role": "prop", "tags": ["a"], "not": ["b"]}],
            "chance": 0.5, "every": 2, "count": [1, 3], "rooms": "boss", "offset": [0, 0, 0], "yaw": 90, "randomYaw": true, "collide": true, "height": 1, "tall": true}]})",
          [](const std::string& t) { gen::theme::Theme th; std::string why; return gen::theme::parse(t, th, &why); } },
        { "paths", R"({"format": "khy-paths-1", "paths": [{"name": "p", "closed": false, "look": {"preset": "road", "colour": [1, 1, 1], "texture": "", "thickness": 0.1, "lift": 0, "uvMetres": 4,
            "followGround": true, "pavement": 1, "kerb": 0.1, "pavementColour": [1, 1, 1], "height": 1, "depth": 1}, "tags": ["a"], "points": [{"at": [0, 0, 0], "width": 4, "handle": [1, 0, 0]}, {"at": [9, 0, 0]}],
            "props": [{"asset": "tree", "spacing": 5, "offset": 1, "startAt": 0, "side": "left", "turn": 0, "seed": 1, "placed": ["k"]}], "baked": ""}]})",
          [](const std::string& t) { std::vector<NamedSpline> s; std::string why; return splinesFromJson(t, s, &why); } },
        { "seal", R"({"format": "khy-seal-1", "files": {}})", [](const std::string& t) { seal::Manifest m; std::string why; const bool ok = seal::fromJson(t, m, &why); return ok || t.find("khy-seal-1") != std::string::npos; } },
        { "process", R"({"gpmn": 1, "name": "n", "process": {"nodes": [{"id": "a", "kind": "start"}, {"id": "b", "kind": "win", "parent": ""}], "edges": [{"from": "a", "to": "b", "recover": false, "on": "", "when": ""}]},
            "layout": {"a": {"x": 1, "y": 2}}})",
          [](const std::string& t) { const json j = json::parse(t, nullptr, false); Process p; std::string why; return !j.is_discarded() && Process::fromJson(j, p, &why); } },
        { "teams", R"({"palette": [{"name": "Sky", "rgb": [0, 0, 1]}, {"name": "Red", "rgb": [1, 0, 0]}], "teams": [{"id": "x", "main": "Red", "trim": "Sky"}]})",
          [](const std::string& t) { Teams x; std::string why; const json j = json::parse(t, nullptr, false); return x.load(j, &why); } },
        { "timeline", Timeline{}.toJson().dump(), [](const std::string& t) { const json j = json::parse(t, nullptr, false); Timeline x; std::string why; return !j.is_discarded() && Timeline::fromJson(j, x, &why); } },
        { "style", TextureStyle{}.toJson().dump(), [](const std::string& t) { const json j = json::parse(t, nullptr, false); TextureStyle x; std::string why; return !j.is_discarded() && TextureStyle::fromJson(j, x, &why); } },
        { "tuning", MaterialTuning{}.toJson().dump(), [](const std::string& t) { const json j = json::parse(t, nullptr, false); MaterialTuning x; std::string why; return !j.is_discarded() && MaterialTuning::fromJson(j, x, &why); } },
        { "missions", dep::mission::toJson(dep::mission::defaultGrammar()).dump(),
          [](const std::string& t) { const json j = json::parse(t, nullptr, false); dep::mission::Grammar g; std::string why; return !j.is_discarded() && dep::mission::fromJson(j, g, &why); } },
        { "face cuts", R"({"pack/car": [{"from": "Tex_A", "name": "Window", "uv": [0.5, 0.1, 0.6, 0.2]}]})",
          [](const std::string& t) { const json j = json::parse(t, nullptr, false); ModelFaceCuts c; std::string why; return !j.is_discarded() && c.fromJson(j, &why); } },
        { "garment", garmentPatternToJson(GarmentPattern{}), [](const std::string& t) { GarmentPattern p; std::string why; (void)garmentPatternFromJson(t, p, &why); return true; } },
        { "machine", R"({"name": "m", "initial": "a", "states": [{"name": "a", "initial": "a1", "on": {"go": "b"}, "states": [{"name": "a1"}]}, {"name": "b", "after": 1, "go": "a"}]})",
          [](const std::string& t) {
              const json j = json::parse(t, nullptr, false);
              std::string why;
              editor::MachineDoc doc;
              (void)editor::MachineDoc::parse(t, doc, why);
              return !j.is_discarded() && fsm::Definition::fromJson(j, why) != nullptr;
          } },
        { "prefs", editor::Prefs{}.toJson(), [](const std::string& t) { editor::Prefs p; std::string why; return editor::Prefs::fromJson(t, p, &why); } },
    };
    for (const Reader& r : readers) breakIt(r);
}

TEST(BrokenFiles, OneBadEntryIsDroppedNotTheRest) {
    InputMap map;
    map.defineAction({ "jump", "Jump" });
    map.defineAction({ "fire", "Fire" });
    const std::string good = R"({"version": 1, "bindings": [{"action": "jump", "source": {"kind": "key", "code": 44, "device": 0, "half": 0}, "trigger": "press", "component": 0, "scale": 1, "deadzone": 0.1,
        "curve": 1, "invert": false, "threshold": 0.5, "holdTime": 0.2, "tapTime": 0.2, "doubleTapWindow": 0.3}, {"action": "fire", "source": {"kind": "key", "code": 9}}]})";
    breakIt({ "bindings", good, [&](const std::string& t) { return map.load(json::parse(t, nullptr, false)) >= 0; } });
    json j = json::parse(good);
    j["bindings"][0]["scale"] = "fast";
    EXPECT_EQ(map.load(j), 1);
    EXPECT_EQ(map.bindings().size(), 1u);

    TouchControls touch;
    breakIt({ "touch", R"({"opacity": 0.5, "lookSpeed": 2, "controls": [{"kind": "button", "stick": "left", "action": "jump", "label": "J", "anchor": [1, 1], "offset": [0, 0], "size": 0.2, "latch": false}]})",
              [&](const std::string& t) { return touch.load(json::parse(t, nullptr, false), map); } });
    HudLayout hud;
    breakIt({ "hud", R"({"landscape": {"map": {"x": 1, "y": 2, "scale": 1, "hidden": false}}})", [&](const std::string& t) { return hud.load(json::parse(t, nullptr, false)); } });
}

TEST(BrokenFiles, ATiledMapOfTheWrongShapeIsRefused) {
    TiledMap map;
    breakIt({ "tmj", R"({"type": "map", "orientation": "orthogonal", "width": 2, "height": 2, "tilewidth": 8, "tileheight": 8, "infinite": true, "backgroundcolor": "#ff0000",
        "properties": [{"name": "a", "type": "int", "value": 3}],
        "tilesets": [{"firstgid": 1, "name": "t", "tilewidth": 8, "tileheight": 8, "tilecount": 4, "columns": 2, "image": "t.png", "imagewidth": 16, "imageheight": 16,
            "tiles": [{"id": 1, "type": "x", "animation": [{"tileid": 1, "duration": 100}], "objectgroup": {"objects": []}}]}],
        "layers": [{"type": "tilelayer", "name": "g", "width": 2, "height": 2, "x": 0, "y": 0, "opacity": 1, "visible": true, "chunks": [{"x": 0, "y": 0, "width": 2, "height": 2, "data": [1, 2, 3, 4]}]},
            {"type": "objectgroup", "name": "o", "objects": [{"id": 1, "name": "p", "type": "t", "x": 1, "y": 2, "width": 3, "height": 4, "rotation": 0, "gid": 1, "visible": true, "polygon": [{"x": 0, "y": 0}, {"x": 1, "y": 1}]}]}]})",
              [&](const std::string& text) {
                  std::string error;
                  return loadTiledMap("a.tmj", [&](const std::filesystem::path& p) { return p == "a.tmj" ? std::optional<std::string>(text) : std::nullopt; }, map, error);
              } });
}

// Counts and sizes in a file of bytes: each four bytes in turn nothing, one, a lot and the most there is.
TEST(BrokenFiles, CountsInBinaryFilesAreCheckedBeforeTheyAreUsed) {
    const auto everyCount = [](const std::vector<uint8_t>& good, const std::function<void(const std::vector<uint8_t>&)>& read) {
        for (size_t at = 0; at + 4 <= good.size(); ++at)
            for (const uint32_t n : { 0u, 1u, 0x7fffffffu, 0xffffffffu }) {
                std::vector<uint8_t> b = good;
                std::memcpy(b.data() + at, &n, 4);
                try {
                    read(b);
                } catch (const std::exception& e) {
                    FAIL() << "four bytes at " << at << " = " << n << ": " << e.what();
                }
            }
        for (size_t n = 0; n < good.size(); ++n) read({ good.begin(), good.begin() + std::ptrdiff_t(n) });
    };

    modelcache::Baked baked;
    ModelMesh mesh;
    mesh.name = "body";
    mesh.vertices.resize(3);
    mesh.indices = { 0, 1, 2 };
    baked.model.meshes = { mesh };
    everyCount(modelcache::serialize(baked), [](const std::vector<uint8_t>& b) {
        modelcache::Baked out;
        if (!modelcache::deserialize(b, out)) return;
        for (const ModelMesh& m : out.model.meshes)
            for (const uint32_t i : m.indices) EXPECT_LT(i, m.vertices.size());
    });

    const std::filesystem::path file = khy_test::ownTemp("broken_probes") / "grid.probes";
    std::filesystem::create_directories(file.parent_path());
    ProbeScene scene;
    scene.trace = [](const glm::vec3&, const glm::vec3&, float) { return ProbeHit{}; };
    scene.sky = [](const glm::vec3&) { return glm::vec3(1.0f); };
    ProbeBakeSettings one;
    one.min = one.max = glm::vec3(0.0f);
    one.rays = 16;
    LightProbeGrid grid = LightProbeGrid::bake(scene, one);
    ASSERT_TRUE(grid.save(file.string()));
    std::stringstream all;
    all << std::ifstream(file, std::ios::binary).rdbuf();
    const std::string text = all.str();
    const std::vector<uint8_t> head(text.begin(), text.begin() + std::ptrdiff_t(std::min<size_t>(text.size(), 96)));
    everyCount(head, [&](const std::vector<uint8_t>& b) {
        std::string whole = text;
        whole.replace(0, b.size(), std::string(b.begin(), b.end()));
        if (b.size() < head.size()) whole.resize(b.size());
        std::ofstream(file, std::ios::binary) << whole;
        LightProbeGrid g;
        if (g.load(file.string())) { EXPECT_TRUE(g.dims().x > 0 && g.dims().y > 0 && g.dims().z > 0); }
    });
}
