// Spots for the town's people from the furniture's own interactions (khy/LifeSpots.h, row 31 step 2).
#include "khy/LifeSpots.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace khy {

namespace {

bool hasTag(const std::vector<std::string>& tags, const char* tag) {
    return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

// The way a shape faces in the world, as CrowdSpot::yaw (its +z to (sin yaw, cos yaw)); flat.
float facing(const glm::mat4& world) {
    const glm::vec3 z(world * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));
    if (z.x * z.x + z.z * z.z < 1e-10f) return 0.0f; // facing straight up or down: no way along the floor
    return std::atan2(z.x, z.z);
}

CrowdSpot insideSpot() {
    CrowdSpot c;
    c.minStay = c.maxStay = 1.0f; // a claimed spot is kept until it is let go (khy::LifeSim)
    c.staffOnly = true;
    c.inside = true;
    return c;
}

} // namespace

const char* lifeSpotUseName(LifeSpot::Use use) {
    switch (use) {
    case LifeSpot::Use::Bed: return "bed";
    case LifeSpot::Use::Post: return "post";
    case LifeSpot::Use::Browse: return "browse";
    case LifeSpot::Use::Seat: break;
    }
    return "seat";
}

std::vector<LifeSpot> lifeSpots(const interact::Table& table, const std::vector<LifeThing>& things) {
    std::vector<LifeSpot> out;
    for (size_t t = 0; t < things.size(); ++t) {
        const LifeThing& thing = things[t];
        const interact::Entry* entry = table.get(thing.asset);
        if (!entry) continue;
        const std::vector<std::string> tags = interact::tagsFor(table, thing.asset, thing.copyKey);
        const bool bed = hasTag(tags, "bed"), counter = hasTag(tags, "counter"), browse = hasTag(tags, "browse");
        // The floor under a point of the thing: its lowest point's height, where the point is across it.
        auto onFloor = [&](const glm::vec3& local) { return glm::vec3(thing.transform * glm::vec4(local.x, thing.floor, local.z, 1.0f)); };
        bool posted = false; // a counter's first Use shape is its staff's, any more its customers'
        for (const interact::Shape& s : entry->shapes) {
            const glm::mat4 world = interact::shapeWorld(thing.transform, s);
            LifeSpot l;
            l.thing = t;
            l.spot = insideSpot();
            l.spot.yaw = facing(world);
            if (s.kind == interact::ShapeKind::Sit && bed) {
                // On the mattress: the shape's top (a plane is its own top).
                l.use = LifeSpot::Use::Bed;
                l.spot.pos = glm::vec3(world * glm::vec4(0.0f, std::max(0.0f, s.halfSize.y), 0.0f, 1.0f));
                l.spot.action = CrowdAction::Sleep;
            } else if (s.kind == interact::ShapeKind::Sit) {
                // The crowd's sitting clip sits at a chair's height: the spot is on the floor under the seat.
                l.use = LifeSpot::Use::Seat;
                l.spot.pos = onFloor(s.position);
                l.spot.action = CrowdAction::Sit;
            } else if (s.kind == interact::ShapeKind::Use && counter && !posted) {
                posted = true;
                l.use = LifeSpot::Use::Post;
                l.spot.pos = onFloor(s.position);
                l.spot.action = CrowdAction::Idle;
                // As many as stand across it (the shape's width in the world: the thing may be scaled).
                const float width = 2.0f * s.halfSize.x * glm::length(glm::vec3(world[0]));
                l.spot.capacity = std::max(1, static_cast<int>(std::floor(width / kLifeStaffApart + 1e-4f)));
                l.spot.row = l.spot.capacity > 1 ? kLifeStaffApart : 0.0f;
            } else if (s.kind == interact::ShapeKind::Use && (browse || counter)) {
                l.use = LifeSpot::Use::Browse;
                l.spot.pos = onFloor(s.position);
                l.spot.action = CrowdAction::Idle;
                l.spot.spread = std::max(0.0f, std::min(s.halfSize.x, s.halfSize.z));
                l.spot.capacity = 2;
            } else {
                continue; // a grip, a collider, a slot, a Use shape on a door: not a place to be
            }
            out.push_back(l);
        }
    }
    return out;
}

int lifeRoomOf(const std::vector<LifeRoom>& rooms, const glm::vec3& at) {
    for (size_t r = 0; r < rooms.size(); ++r) {
        const LifeRoom& room = rooms[r];
        const glm::vec3 d = at - room.centre;
        // Into the room's own axes: its x is (cos yaw, 0, -sin yaw), its z (sin yaw, 0, cos yaw).
        const float c = std::cos(room.yaw), s = std::sin(room.yaw);
        const glm::vec3 local(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
        if (std::fabs(local.x) <= room.half.x && std::fabs(local.y) <= room.half.y && std::fabs(local.z) <= room.half.z) return static_cast<int>(r);
    }
    return -1;
}

int giveLifeSpots(std::vector<LifePlace>& places, const std::vector<LifeRoom>& rooms, const std::vector<LifeSpot>& spots,
                  const std::vector<int>& townIndex) {
    int given = 0;
    const size_t n = std::min(places.size(), rooms.size());
    const std::vector<LifeRoom> held(rooms.begin(), rooms.begin() + static_cast<std::ptrdiff_t>(n));
    for (size_t i = 0; i < spots.size() && i < townIndex.size(); ++i) {
        if (townIndex[i] < 0) continue;
        const int r = lifeRoomOf(held, spots[i].spot.pos);
        if (r < 0) continue;
        LifePlace& p = places[static_cast<size_t>(r)];
        switch (spots[i].use) {
        case LifeSpot::Use::Bed: p.beds.push_back(townIndex[i]); break;
        case LifeSpot::Use::Seat:
        case LifeSpot::Use::Browse: p.seats.push_back(townIndex[i]); break;
        case LifeSpot::Use::Post:
            if (p.post >= 0) continue; // one post a place (its staff stand side by side on it)
            p.post = townIndex[i];
            break;
        }
        p.interior = true;
        ++given;
    }
    return given;
}

} // namespace khy
