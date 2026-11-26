// Credit: see kke/PlayBlocks.h.
#include "kke/PlayBlocks.h"

#include "kke/DataFile.h"
#include "kke/NodeGraph.h"
#include "kke/Picking.h"

#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace kke {

std::vector<PlayBlock> defaultPlayBlocks() {
    std::vector<PlayBlock> blocks;
    auto add = [&](std::string id, std::string label, PlayBlockKind kind, std::vector<std::string> assets) -> PlayBlock& {
        PlayBlock b;
        b.id = std::move(id);
        b.label = std::move(label);
        b.kind = kind;
        b.assets = std::move(assets);
        blocks.push_back(std::move(b));
        return blocks.back();
    };
    add("person", "Person", PlayBlockKind::Character,
        { "SK_Character_Jock", "SK_Character_Tourist", "SK_Character_FireFighter", "SK_Character_Paramedic", "SK_Character_Grandpa",
          "SK_Character_Grandma", "SK_Character_HipsterGirl", "SK_Character_PunkGuy", "SK_Character_SummerGirl", "SK_Character_Roadworker",
          "SK_Character_Hotdog", "SK_Character_Female_Druid" })
        .randomAsset = true;
    add("bat", "Bat", PlayBlockKind::Tool, { "SM_Prop_Bat_01" });
    add("crate", "Box", PlayBlockKind::Prop, { "SM_Prop_Crate_01", "SM_Prop_Crate_02" });
    add("barrel", "Barrel", PlayBlockKind::Prop, { "SM_Prop_Barrel_01" });
    add("ball", "Ball", PlayBlockKind::Prop, { "SM_Primitive_SoccerBall_01", "SM_Prop_Bowling_Ball_01" });
    add("cone", "Cone", PlayBlockKind::Prop, { "SM_Primitive_Cone_01" });
    // POLYGON Prototype's door first (the same grid look as the cone), then City's.
    add("door", "Door", PlayBlockKind::Prop, { "SM_Buildings_Door_01", "SM_Prop_Door_01" }).fixed = true;
    // Quaternius' animals are a few metres tall as made; the scales make them life size.
    const struct { const char *id, *label, *asset; float scale; } animals[] = {
        { "sheep", "Sheep", "Sheep", 0.23f }, { "cow", "Cow", "Cow", 0.3f }, { "pig", "Pig", "Pig", 0.2f }, { "horse", "Horse", "Horse", 0.28f },
    };
    for (const auto& a : animals) {
        PlayBlock& b = add(a.id, a.label, PlayBlockKind::Animal, { a.asset });
        b.scale = a.scale;
        b.species = a.id;
    }
    return blocks;
}

const char* playBlockKindName(PlayBlockKind kind) {
    switch (kind) {
    case PlayBlockKind::Character: return "character";
    case PlayBlockKind::Tool: return "tool";
    case PlayBlockKind::Animal: return "animal";
    case PlayBlockKind::Prop: break;
    }
    return "prop";
}

namespace {

PlayBlock blockFromJson(const nlohmann::json& o) {
    if (!o.is_object()) throw std::runtime_error("a block is an object");
    PlayBlock b;
    b.id = datafile::text(o, "id");
    if (b.id.empty()) throw std::runtime_error("a block needs an \"id\"");
    auto fail = [&](const std::string& what) { throw std::runtime_error("block \"" + b.id + "\": " + what); };
    b.label = datafile::text(o, "label");
    if (b.label.empty()) fail("needs a \"label\" (the word under its picture)");
    const std::string kind = datafile::text(o, "kind", "prop");
    if (kind == "character") b.kind = PlayBlockKind::Character;
    else if (kind == "tool") b.kind = PlayBlockKind::Tool;
    else if (kind == "animal") b.kind = PlayBlockKind::Animal;
    else if (kind == "prop") b.kind = PlayBlockKind::Prop;
    else fail("kind \"" + kind + "\" is not character, prop, tool or animal");
    const nlohmann::json assets = o.value("assets", nlohmann::json::array());
    if (assets.is_string()) b.assets.push_back(assets.get<std::string>());
    else if (assets.is_array())
        for (const nlohmann::json& a : assets)
            if (a.is_string() && !a.get<std::string>().empty()) b.assets.push_back(a.get<std::string>());
    if (b.assets.empty()) fail("needs \"assets\": the models that can stand for it");
    b.randomAsset = o.value("random", false);
    b.scale = datafile::number<float>(o, "scale", 1.0f); // any spelling; a bad one throws BadValue
    if (!(b.scale > 0.0f) || !std::isfinite(b.scale)) fail("scale must be more than 0");
    b.species = datafile::text(o, "species");
    b.fixed = o.value("fixed", false);
    if (auto r = o.find("recipe"); r != o.end() && !r->is_null()) {
        const std::string json = r->is_string() ? r->get<std::string>() : r->dump();
        try {
            NodeGraph g = NodeGraph::fromJson(json, b.id);
            if (g.name.empty()) g.name = b.label;
            b.recipe = g.toJson();
        } catch (const std::exception& e) {
            fail(std::string("recipe: ") + e.what());
        }
    }
    return b;
}

} // namespace

bool playBlocksFromText(const std::string& text, std::vector<PlayBlock>& out, std::string* error) {
    nlohmann::json j;
    if (!datafile::parseAny(text, j, error)) return false;
    try {
        std::vector<PlayBlock> blocks;
        if (j.is_object() && j.contains("blocks")) {
            if (!j["blocks"].is_array()) throw std::runtime_error("\"blocks\" is a list");
            for (const nlohmann::json& o : j["blocks"]) blocks.push_back(blockFromJson(o));
        } else {
            blocks.push_back(blockFromJson(j));
        }
        std::set<std::string> ids;
        for (const PlayBlock& b : blocks)
            if (!ids.insert(b.id).second) throw std::runtime_error("two blocks are called \"" + b.id + "\"");
        out = std::move(blocks);
        return true;
    } catch (const datafile::BadValue& bad) {
        if (error) *error = datafile::describe(bad, j, "", text); // names the path ("/blocks/2/scale")
        return false;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

std::string playBlocksToJson(const std::vector<PlayBlock>& blocks) {
    nlohmann::ordered_json j;
    j["blocks"] = nlohmann::ordered_json::array();
    for (const PlayBlock& b : blocks) {
        nlohmann::ordered_json o;
        o["id"] = b.id;
        o["label"] = b.label;
        o["kind"] = playBlockKindName(b.kind);
        o["assets"] = b.assets;
        if (b.randomAsset) o["random"] = true;
        if (b.scale != 1.0f) o["scale"] = b.scale;
        if (!b.species.empty()) o["species"] = b.species;
        if (b.fixed) o["fixed"] = true;
        if (!b.recipe.empty()) o["recipe"] = nlohmann::ordered_json::parse(b.recipe);
        j["blocks"].push_back(std::move(o));
    }
    return j.dump(2);
}

void mergePlayBlocks(std::vector<PlayBlock>& into, const std::vector<PlayBlock>& more) {
    for (const PlayBlock& b : more) {
        auto it = std::find_if(into.begin(), into.end(), [&](const PlayBlock& x) { return x.id == b.id; });
        if (it != into.end()) *it = b;
        else into.push_back(b);
    }
}

bool DoorSwing::update(float dt) {
    if (angle == target) return false;
    const float step = degreesPerSecond * std::max(dt, 0.0f);
    angle = angle < target ? std::min(target, angle + step) : std::max(target, angle - step);
    return true;
}

glm::mat4 doorHingeTransform(const glm::vec3& mn, const glm::vec3& mx, float angleDegrees) {
    if (angleDegrees == 0.0f) return glm::mat4(1.0f);
    const glm::vec3 size = mx - mn;
    // Hinge on the -x end of a door wide along x, the -z end of one wide
    // along z; in the middle of the other (the thickness).
    const bool alongX = size.x >= size.z;
    const glm::vec3 hinge = alongX ? glm::vec3(mn.x, 0.0f, (mn.z + mx.z) * 0.5f) : glm::vec3((mn.x + mx.x) * 0.5f, 0.0f, mn.z);
    glm::mat4 t = glm::translate(glm::mat4(1.0f), hinge);
    t = glm::rotate(t, glm::radians(alongX ? angleDegrees : -angleDegrees), glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::translate(t, -hinge);
}

std::vector<std::string> availableAssets(const PlayBlock& block, const std::function<bool(const std::string&)>& exists) {
    std::vector<std::string> out;
    for (const std::string& a : block.assets)
        if (exists && exists(a)) out.push_back(a);
    return out;
}

std::string chooseAsset(const PlayBlock& block, const std::vector<std::string>& available, uint32_t pick) {
    if (available.empty()) return {};
    return block.randomAsset ? available[pick % available.size()] : available.front();
}

float yawToFace(const glm::vec3& position, const glm::vec3& viewer) {
    const glm::vec2 d(viewer.x - position.x, viewer.z - position.z);
    if (glm::dot(d, d) < 1e-8f) return 0.0f;
    return glm::degrees(std::atan2(d.x, d.y));
}

LongAxis findLongAxis(const std::vector<glm::vec3>& points) {
    LongAxis out;
    if (points.empty()) return out;
    glm::vec3 mn(points.front()), mx(points.front());
    for (const glm::vec3& p : points) { mn = glm::min(mn, p); mx = glm::max(mx, p); }
    const glm::vec3 size = mx - mn;
    int a = 0;
    if (size.y > size[a]) a = 1;
    if (size.z > size[a]) a = 2;
    out.length = size[a];
    if (out.length <= 0.0f) {
        out.handle = mn;
        return out;
    }
    // Mean distance from the long axis over each end's fifth: the handle
    // is the thin end.
    const glm::vec3 center = (mn + mx) * 0.5f;
    double wide[2] = { 0.0, 0.0 };
    int count[2] = { 0, 0 };
    for (const glm::vec3& p : points) {
        const float u = (p[a] - mn[a]) / out.length;
        const int end = u < 0.2f ? 0 : (u > 0.8f ? 1 : -1);
        if (end < 0) continue;
        glm::vec3 off = p - center;
        off[a] = 0.0f;
        wide[end] += static_cast<double>(glm::length(off));
        ++count[end];
    }
    const double w0 = count[0] ? wide[0] / count[0] : 0.0, w1 = count[1] ? wide[1] / count[1] : 0.0;
    const bool thinAtMin = w0 <= w1;
    out.axis = glm::vec3(0.0f);
    out.axis[a] = thinAtMin ? 1.0f : -1.0f;
    out.handle = center;
    out.handle[a] = thinAtMin ? mn[a] : mx[a];
    return out;
}

glm::vec2 padPointerStep(const glm::vec2& stick, float dt, float screenHeight, const PadPointerSettings& settings) {
    const float length = glm::length(stick);
    const float tilt = std::min(length, 1.0f);
    if (tilt <= settings.deadzone || dt <= 0.0f) return glm::vec2(0.0f);
    // Rescale so movement starts from zero at the deadzone's edge.
    const float t = (tilt - settings.deadzone) / std::max(1.0f - settings.deadzone, 1e-4f);
    const float speed = settings.pixelsPerSecond * (std::max(screenHeight, 1.0f) / 720.0f) * std::pow(t, settings.curve);
    return stick / length * speed * dt;
}

int stepPaletteCell(const std::vector<glm::vec2>& centers, const glm::vec2& cursor, int direction) {
    if (centers.empty()) return -1;
    const int n = static_cast<int>(centers.size());
    // The cell the cursor is on (the nearest by x, if the cursor is on
    // the palette's row), else step in from the nearest end.
    int nearest = 0;
    for (int i = 1; i < n; ++i)
        if (std::abs(centers[static_cast<size_t>(i)].x - cursor.x) < std::abs(centers[static_cast<size_t>(nearest)].x - cursor.x)) nearest = i;
    const float cellGap = n > 1 ? std::abs(centers[1].x - centers[0].x) : 80.0f;
    const bool onRow = std::abs(centers[static_cast<size_t>(nearest)].y - cursor.y) < cellGap * 0.75f &&
                       std::abs(centers[static_cast<size_t>(nearest)].x - cursor.x) < cellGap * 0.75f;
    if (!onRow) return direction >= 0 ? 0 : n - 1;
    return ((nearest + (direction >= 0 ? 1 : -1)) % n + n) % n;
}

BatSwing::BatSwing(SwingSettings settings) : m_settings(settings) {}

glm::vec3 BatSwing::pivotFor(const glm::vec3& target, const glm::vec3& forward) const {
    glm::vec3 f(forward.x, 0.0f, forward.z);
    f = glm::dot(f, f) > 1e-8f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 p = target - f * (m_settings.reach * 0.8f);
    p.y = target.y + m_settings.pivotHeight;
    return p;
}

bool BatSwing::start(const glm::vec3& pivot, const glm::vec3& forward) {
    if (active()) return false;
    glm::vec3 f(forward.x, 0.0f, forward.z);
    m_forward = glm::dot(f, f) > 1e-8f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    m_right = glm::normalize(glm::cross(m_forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    m_pivot = pivot;
    m_phase = Phase::Swing;
    m_time = 0.0f;
    m_angle = m_prevAngle = m_settings.startDegrees;
    m_sweptFrom = m_sweptTo = 0.0f;
    m_swept = false;
    return true;
}

float BatSwing::angleAt(float t) const {
    const float d = std::max(m_settings.swingSeconds, 1e-4f);
    const float u = std::clamp(t / d, 0.0f, 1.0f);
    const float eased = u * u * (3.0f - 2.0f * u); // slow start and end, fastest through the middle
    return m_settings.startDegrees + (m_settings.endDegrees - m_settings.startDegrees) * eased;
}

float BatSwing::angularSpeedAt(float t) const {
    const float d = std::max(m_settings.swingSeconds, 1e-4f);
    const float u = std::clamp(t / d, 0.0f, 1.0f);
    return (m_settings.endDegrees - m_settings.startDegrees) * 6.0f * u * (1.0f - u) / d; // d/dt of angleAt
}

bool BatSwing::update(float dt) {
    if (m_phase == Phase::Idle) return false;
    dt = std::clamp(dt, 0.0f, std::max(m_settings.maxStepSeconds, 1e-4f));
    m_prevAngle = m_angle;
    m_swept = m_phase == Phase::Swing;
    if (m_phase == Phase::Swing) {
        m_sweptFrom = m_time;
        m_time += dt;
        m_sweptTo = std::min(m_time, m_settings.swingSeconds);
        m_angle = angleAt(m_sweptTo);
        if (m_time >= m_settings.swingSeconds) {
            // This update still hits (it covers the swing's last stretch);
            // the next one is the follow-through.
            m_phase = Phase::Hold;
            m_time -= m_settings.swingSeconds;
        }
        return true;
    }
    m_time += dt;
    if (m_time >= m_settings.holdSeconds) {
        m_phase = Phase::Idle;
        return false;
    }
    return true;
}

glm::vec3 BatSwing::direction(float degrees) const {
    const float r = glm::radians(degrees);
    return m_forward * std::cos(r) + m_right * std::sin(r);
}

BatSwing::Hit BatSwing::sweep(const glm::vec3& boxMin, const glm::vec3& boxMax) const {
    Hit out;
    // Only while swinging, and only over the angles covered since the
    // last update (a hold or a paused frame hits nothing).
    if (!m_swept) return out;
    // Sampled in time (at most 4 degrees apart), so the push is the
    // swing's own speed where it hit, however long the frame was.
    const float span = m_angle - m_prevAngle;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(span) / 4.0f)));
    const float length = m_settings.reach - m_settings.innerReach;
    for (int i = 0; i <= steps; ++i) {
        const float time = m_sweptFrom + (m_sweptTo - m_sweptFrom) * (static_cast<float>(i) / static_cast<float>(steps));
        const float deg = angleAt(time);
        const glm::vec3 dir = direction(deg);
        Ray ray{ m_pivot + dir * m_settings.innerReach, dir };
        const float t = rayAabb(ray, boxMin, boxMax);
        if (t < 0.0f || t > length) continue;
        out.hit = true;
        out.point = ray.at(t);
        const float r = glm::radians(deg);
        const glm::vec3 tangent = (span >= 0.0f ? 1.0f : -1.0f) * (-m_forward * std::sin(r) + m_right * std::cos(r));
        const float radius = m_settings.innerReach + t;
        const float speed = std::clamp(std::abs(glm::radians(angularSpeedAt(time))) * radius, m_settings.minPushSpeed,
                                       std::max(m_settings.minPushSpeed, m_settings.maxPushSpeed));
        out.degrees = deg;
        out.push = glm::normalize(tangent + m_forward * 0.5f) * speed + glm::vec3(0.0f, m_settings.lift, 0.0f);
        return out;
    }
    return out;
}

} // namespace kke
