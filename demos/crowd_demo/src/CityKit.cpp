// The town's street pieces by kit tag (CityKit.h, task 171).
#include "CityKit.h"

#include "khy/Kit.h"

#include <array>
#include <mutex>

namespace khy_crowd {

namespace {

using khy::kit::Role;
using khy::kit::Want;

struct Thing {
    const char* builtIn;
    Want want;
    int nth = 0; // the nth match (trees: three kinds)
};

const std::array<Thing, static_cast<size_t>(CityThing::Count)>& things() {
    static const std::array<Thing, static_cast<size_t>(CityThing::Count)> t{ {
        { "SM_Env_Road_01", { Role::Road, {}, { "bare", "crossing", "lines", "arrow", "patch", "median", "yellowlines", "parkinglines" }, false } },
        { "SM_Env_Road_Bare_01", { Role::Road, { "bare" }, {}, false } },
        { "SM_Env_Road_Crossing_01", { Role::Road, { "crossing" }, {}, false } },
        { "SM_Env_Sidewalk_01", { Role::Sidewalk, {}, { "corner", "dip", "grate", "gutter", "merger", "construction", "panel", "straight" }, false } },
        { "SM_Env_Tree_01", { Role::Plant, { "tree" }, { "palmtree" }, false }, 0 },
        { "SM_Env_Tree_02", { Role::Plant, { "tree" }, { "palmtree" }, false }, 1 },
        { "SM_Env_Tree_03", { Role::Plant, { "tree" }, { "palmtree" }, false }, 2 },
        { "SM_Prop_LightPole_Base_01", { Role::Light, { "lightpole", "base" }, {}, false }, 0 },
        { "SM_Prop_LightPole_Base_02", { Role::Light, { "lightpole", "base" }, {}, false }, 1 },
        { "SM_Prop_LightPole_CrossLights_01", { Role::Light, { "lightpole", "cross", "lights" }, {}, false } },
        { "SM_Prop_Trashbin_01", { Role::Container, { "trashbin" }, {}, false }, 0 },
        { "SM_Prop_Trashbin_02", { Role::Container, { "trashbin" }, {}, false }, 1 },
        { "SM_Prop_Hydrant_01", { Role::Prop, { "hydrant" }, {}, false } },
        { "SM_Prop_Mailbox_01", { Role::Container, { "mailbox" }, {}, false } },
        { "SM_Prop_BusStop_01", { Role::Prop, { "busstop" }, {}, false } },
        { "SM_Prop_ParkBench_01", { Role::Furniture, { "parkbench" }, {}, false } },
        { "SM_Prop_Planter_01", { Role::Plant, { "planter" }, {}, false }, 0 },
        { "SM_Prop_Planter_02", { Role::Plant, { "planter" }, {}, false }, 1 },
        { "SM_Prop_PotPlant_01", { Role::Plant, { "potplant" }, {}, false }, 0 },
        { "SM_Prop_PotPlant_02", { Role::Plant, { "potplant" }, {}, false }, 1 },
        { "SM_Prop_HotdogStand_01", { Role::Prop, { "hotdogstand" }, {}, false } },
        { "SM_Prop_PicnicTable_01", { Role::Furniture, { "picnictable" }, {}, false } },
        { "SM_Bld_OfficeSquare_01", { Role::Building, { "officesquare" }, { "base", "roof", "glass-part" }, false } },
        { "SM_Bld_OfficeSquare_Roof_01", { Role::Roof, { "officesquare" }, {}, false } },
        { "SM_Bld_OfficeOld_Large_01", { Role::Building, { "officeold", "large" }, { "base", "floor", "roof" }, false } },
        { "SM_Bld_CityHall_01", { Role::Building, { "cityhall" }, {}, false } },
    } };
    return t;
}

struct Answers {
    std::array<std::string, static_cast<size_t>(CityThing::Count)> names;
    int picks = 0;
    std::string pack;
};

const Answers& answers() {
    static const Answers a = [] {
        Answers out;
        const khy::kit::Kit* k = khy::kit::find("POLYGON_City");
        if (k) out.pack = k->pack;
        for (size_t i = 0; i < things().size(); ++i) {
            const Thing& t = things()[i];
            out.names[i] = t.builtIn;
            if (!k) continue;
            const auto m = khy::kit::matches(*k, t.want);
            if (static_cast<size_t>(t.nth) < m.size()) {
                out.names[i] = m[static_cast<size_t>(t.nth)]->name;
                ++out.picks;
            }
        }
        return out;
    }();
    return a;
}

} // namespace

const std::string& cityPiece(CityThing thing) { return answers().names[static_cast<size_t>(thing)]; }

const char* cityBuiltIn(CityThing thing) { return things()[static_cast<size_t>(thing)].builtIn; }

std::string cityWant(CityThing thing) {
    const Thing& t = things()[static_cast<size_t>(thing)];
    std::string s = khy::kit::roleName(t.want.role);
    for (const std::string& tag : t.want.all) s += ", " + tag;
    if (t.nth > 0) s += " (match " + std::to_string(t.nth + 1) + ")";
    return s;
}

int cityKitPicks(std::string* pack) {
    if (pack) *pack = answers().pack;
    return answers().picks;
}

} // namespace khy_crowd
