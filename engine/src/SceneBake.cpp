// SceneFile <-> .kkb (FlatBuffers, engine/schemas/scene.fbs; docs/BAKING_DATA.md).

#include "khy/SceneFile.h"

#include <baked/scene_generated.h> // generated from engine/schemas/scene.fbs (engine/generated/)

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

namespace khy {

namespace {

// Raise when scene.fbs changes in a way older .kkb files can't be read with:
// every older bake then counts as stale and the text is read instead.
constexpr uint32_t kSceneBakeVersion = 4; // 2 (G899): objects keep script, label, group, tint and hidden; 3: their colours and paint; 4: their pitch and roll

namespace fb = khy::baked;

fb::Vec2 v2(const glm::vec2& v) { return fb::Vec2(v.x, v.y); }
fb::Vec3 v3(const glm::vec3& v) { return fb::Vec3(v.x, v.y, v.z); }
glm::vec2 v2(const fb::Vec2* v, const glm::vec2& fallback) { return v ? glm::vec2(v->x(), v->y()) : fallback; }
glm::vec3 v3(const fb::Vec3* v, const glm::vec3& fallback) { return v ? glm::vec3(v->x(), v->y(), v->z()) : fallback; }
std::string str(const flatbuffers::String* s) { return s ? s->str() : std::string(); }

bool knownBreakable(const std::string& b) {
    return b.empty() || b == "wood" || b == "stone" || b == "glass" || b == "ceramic" || b == "metal";
}

} // namespace

std::string SceneFile::bakedPath(const std::string& sceneFile) {
    std::string base = sceneFile;
    const size_t slash = base.find_last_of("/\\");
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
        std::string ext = base.substr(dot);
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".json" || ext == ".yml" || ext == ".yaml" || ext == ".kkb") base.erase(dot);
    }
    return base + ".kkb";
}

std::string SceneFile::bake(uint64_t sourceHash) const {
    flatbuffers::FlatBufferBuilder b(4096 + objects.size() * 96);
    auto optString = [&](const std::string& s) { return s.empty() ? flatbuffers::Offset<flatbuffers::String>() : b.CreateString(s); };
    auto graphJson = [&](const NodeGraph& g) { return g.empty() ? flatbuffers::Offset<flatbuffers::String>() : b.CreateString(g.toJson()); };

    std::vector<flatbuffers::Offset<fb::SceneObject>> objs;
    objs.reserve(objects.size());
    for (const SceneObject& o : objects) {
        const auto asset = b.CreateSharedString(o.asset); // asset names repeat: stored once
        const auto pack = optString(o.pack);
        const auto texture = optString(o.texture);
        const auto breakable = optString(o.breakable);
        const auto graphRef = graphJson(o.graph);
        const auto id = optString(o.id);
        const auto script = optString(o.script);
        const auto label = optString(o.label);
        const std::string lookText = o.lookJson();
        const auto look = optString(lookText);
        const auto group = o.group.empty() ? flatbuffers::Offset<flatbuffers::String>() : b.CreateSharedString(o.group); // groups repeat ("Town1/Trees")
        const fb::Vec3 position = v3(o.position), scale = v3(o.scale), tint = v3(o.tint);
        const fb::IVec2 gridCount(o.gridCount.x, o.gridCount.y);
        const fb::Vec2 gridStep = v2(o.gridStep);
        fb::SceneObjectBuilder ob(b);
        ob.add_asset(asset);
        ob.add_position(&position);
        ob.add_yaw(o.yaw);
        if (o.pitch != 0.0f) ob.add_pitch(o.pitch);
        if (o.roll != 0.0f) ob.add_roll(o.roll);
        if (o.scale != glm::vec3(1.0f)) ob.add_scale(&scale);
        ob.add_collision(o.collision == SceneObject::Collision::Box    ? fb::Collision::Box
                         : o.collision == SceneObject::Collision::None ? fb::Collision::None
                                                                       : fb::Collision::Mesh);
        ob.add_pivot(o.pivot);
        if (o.gridCount != glm::ivec2(1, 1)) ob.add_grid_count(&gridCount);
        if (o.gridStep != glm::vec2(0.0f)) ob.add_grid_step(&gridStep);
        ob.add_pack(pack);
        ob.add_texture(texture);
        ob.add_breakable(breakable);
        ob.add_fracture_seed(o.fractureSeed);
        ob.add_graph_json(graphRef);
        ob.add_id(id);
        ob.add_script(script);
        ob.add_label(label);
        ob.add_group(group);
        if (o.tint != glm::vec3(1.0f)) ob.add_tint(&tint);
        ob.add_hidden(o.hidden);
        ob.add_look_json(look);
        objs.push_back(ob.Finish());
    }
    std::vector<flatbuffers::Offset<fb::SceneLight>> ls;
    for (const SceneLight& l : lights) {
        const fb::Vec3 p = v3(l.position), c = v3(l.color);
        ls.push_back(fb::CreateSceneLight(b, &p, &c, l.intensity));
    }
    std::vector<flatbuffers::Offset<fb::Recipe>> rs;
    rs.reserve(recipes.size());
    for (const auto& [block, g] : recipes) rs.push_back(fb::CreateRecipe(b, b.CreateString(block), b.CreateString(g.toJson())));
    std::vector<flatbuffers::Offset<flatbuffers::String>> ps;
    ps.reserve(packs.size());
    for (const std::string& p : packs) ps.push_back(b.CreateString(p));

    const auto objsV = b.CreateVector(objs);
    const auto lightsV = b.CreateVector(ls);
    const auto recipesV = b.CreateVectorOfSortedTables(&rs);
    const auto packsV = b.CreateVector(ps);
    const auto nameS = optString(name), descS = optString(description), moodS = optString(mood);
    const auto graphS = graphJson(graph);
    const fb::Vec3 spawnV = v3(spawn), groundColorV = v3(groundColor), sunDirV = v3(sunDirection), sunColorV = v3(sunColor), ambientV = v3(ambient);
    const fb::Vec2 groundSizeV = v2(groundSize);

    fb::SceneBuilder sb(b);
    sb.add_bake_version(kSceneBakeVersion);
    sb.add_source_hash(sourceHash);
    sb.add_name(nameS);
    sb.add_description(descS);
    sb.add_packs(packsV);
    sb.add_spawn(&spawnV);
    sb.add_spawn_yaw(spawnYaw);
    sb.add_ground_size(&groundSizeV);
    sb.add_ground_color(&groundColorV);
    sb.add_objects(objsV);
    sb.add_world_seed(worldSeed);
    sb.add_mood(moodS);
    sb.add_has_sun(hasSun);
    sb.add_sun_direction(&sunDirV);
    sb.add_sun_color(&sunColorV);
    sb.add_sun_intensity(sunIntensity);
    sb.add_has_ambient(hasAmbient);
    sb.add_ambient(&ambientV);
    sb.add_lights(lightsV);
    sb.add_graph_json(graphS);
    sb.add_recipes(recipesV);
    fb::FinishSceneBuffer(b, sb.Finish());
    return std::string(reinterpret_cast<const char*>(b.GetBufferPointer()), b.GetSize());
}

bool SceneFile::fromBaked(const void* data, size_t size, SceneFile& out, std::string* error, uint64_t* sourceHash) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const auto* bytes = static_cast<const uint8_t*>(data);
    if (!bytes || size < 8 || !fb::SceneBufferHasIdentifier(bytes)) return fail("not a baked scene (.kkb)");
    // Verified before anything is read: a .kkb may come from a mod, and a
    // damaged or hostile one must be refused, never read out of bounds.
    flatbuffers::Verifier::Options options;
    options.max_depth = 64;
    options.max_tables = 10'000'000;
    flatbuffers::Verifier verifier(bytes, size, options);
    if (!fb::VerifySceneBuffer(verifier)) return fail("damaged baked scene (failed verification)");
    const fb::Scene* s = fb::GetScene(bytes);
    if (s->bake_version() != kSceneBakeVersion)
        return fail("baked by another engine version (format " + std::to_string(s->bake_version()) + ", this engine reads " +
                    std::to_string(kSceneBakeVersion) + ")");

    SceneFile f;
    f.name = str(s->name());
    f.description = str(s->description());
    if (s->packs())
        for (const flatbuffers::String* p : *s->packs()) f.packs.push_back(str(p));
    f.spawn = v3(s->spawn(), glm::vec3(0.0f));
    f.spawnYaw = s->spawn_yaw();
    f.groundSize = v2(s->ground_size(), glm::vec2(0.0f));
    f.groundColor = v3(s->ground_color(), f.groundColor);
    f.worldSeed = s->world_seed();
    f.mood = str(s->mood());
    f.hasSun = s->has_sun();
    f.sunDirection = v3(s->sun_direction(), f.sunDirection);
    f.sunColor = v3(s->sun_color(), f.sunColor);
    f.sunIntensity = s->sun_intensity();
    f.hasAmbient = s->has_ambient();
    f.ambient = v3(s->ambient(), f.ambient);
    if (s->lights())
        for (const fb::SceneLight* l : *s->lights()) {
            SceneLight light;
            light.position = v3(l->position(), light.position);
            light.color = v3(l->color(), light.color);
            light.intensity = l->intensity();
            f.lights.push_back(light);
        }
    try {
        if (s->graph_json()) f.graph = NodeGraph::fromJson(s->graph_json()->str(), "graph");
        if (s->recipes())
            for (const fb::Recipe* r : *s->recipes())
                if (r->graph_json()) f.recipes[str(r->block())] = NodeGraph::fromJson(r->graph_json()->str(), "recipes." + str(r->block()));
    } catch (const std::exception& e) {
        return fail(e.what());
    }
    if (!s->objects()) return fail("no objects");
    f.objects.reserve(s->objects()->size());
    size_t index = 0;
    for (const fb::SceneObject* o : *s->objects()) {
        const std::string where = "objects[" + std::to_string(index++) + "]";
        SceneObject so;
        so.asset = str(o->asset());
        if (so.asset.empty()) return fail(where + " has no asset");
        so.position = v3(o->position(), glm::vec3(0.0f));
        so.yaw = o->yaw();
        so.pitch = o->pitch(); // absent in older files: upright
        so.roll = o->roll();
        so.scale = v3(o->scale(), glm::vec3(1.0f));
        switch (o->collision()) {
        case fb::Collision::Mesh: so.collision = SceneObject::Collision::Mesh; break;
        case fb::Collision::Box: so.collision = SceneObject::Collision::Box; break;
        case fb::Collision::None: so.collision = SceneObject::Collision::None; break;
        default: return fail(where + ": unknown collision");
        }
        so.pivot = o->pivot();
        if (const fb::IVec2* g = o->grid_count()) so.gridCount = glm::ivec2(g->x(), g->y());
        so.gridStep = v2(o->grid_step(), glm::vec2(0.0f));
        // The same limits as the text loader: a hand-edited .kkb is no way round them.
        if (so.gridCount.x < 1 || so.gridCount.y < 1 || int64_t(so.gridCount.x) * so.gridCount.y > 10000)
            return fail(where + ": grid count must be 1..10000 cells");
        so.pack = str(o->pack());
        so.texture = str(o->texture());
        so.breakable = str(o->breakable());
        if (!knownBreakable(so.breakable)) return fail(where + ": unknown breakable \"" + so.breakable + "\"");
        so.fractureSeed = o->fracture_seed();
        so.id = str(o->id());
        so.script = str(o->script());
        so.label = str(o->label());
        so.group = str(o->group());
        so.tint = v3(o->tint(), glm::vec3(1.0f));
        so.hidden = o->hidden();
        if (std::string why; o->look_json() && !so.lookFromJson(o->look_json()->str(), &why)) return fail(where + ": " + why);
        try {
            if (o->graph_json()) so.graph = NodeGraph::fromJson(o->graph_json()->str(), where + ".graph");
        } catch (const std::exception& e) {
            return fail(e.what());
        }
        f.objects.push_back(std::move(so));
    }
    if (sourceHash) *sourceHash = s->source_hash();
    out = std::move(f);
    return true;
}

} // namespace khy
