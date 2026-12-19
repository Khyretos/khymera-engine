#pragma once
// Credit: see khy/ai/Perception.h.

// Hearing for enemies (task 210, docs/DUNGEON_RULES.md "Noise and stealth"): who hears a noise, how
// loud, and from where it seems to come. Kees, 2026-11-15: "stealth mechanics or listening mechanics
// are not very well implemented. Enemies aren't really aware, they just are triggered ... give them
// an area of listening, but if you make a loud sound, they are alerted towards you. But of course,
// that implies if the room is open."
//
// A noise has a loudness in dB at 1 m (a step 45, a knock 75, a thrown stone landing 70, a door bashed
// in 105). It spreads through zones (rooms, corridors) and the portals between them (doorways,
// windows): the shortest way through open portals, each closed one costing its loss (a shut wooden
// door ~35 dB, a window 6, a stone seal: never). On the way it falls 20 log10(distance) dB (the
// inverse square law) and a little per metre more (air and the walls' absorption). A listener hears
// it when the level that reaches them is over their threshold; the threshold comes from their
// listening area (a 60 dB voice is just heard at `radius` metres). What they hear is where the sound
// comes in to them: the last portal on its way, or the noise itself in the same zone, so a guard
// walks to the door you banged on, not through the wall to you.
//
// Optional `through`: the transmission (0..1) straight from the noise to the listener, from the
// sound engine's own ray-traced path (AudioModule::soundPath: walls by material, openings the room
// probe found, diffraction round edges). The louder of the two ways wins. Lua's hearing.* passes the
// audio module's when the game has one.
//
// Then Alert: how aware a listener is (0 calm, 1 alerted), rising with what it hears and falling
// slowly after, as khy/ai/Perception.h's awareness (the Thief / Splinter Cell model from their GDC
// talks: a stimulus strength, not a trigger). Pure CPU, no audio device needed.

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace khy::hearing {

// How a door or window lets sound through: open, closed, a window or sealed.
enum class PortalState : unsigned char { Open, Closed, Window, Sealed };
// The state's name.
const char* toString(PortalState state);
// Finds a state from its name; false when unknown.
[[nodiscard]] bool parsePortalState(const std::string& name, PortalState& out);

// A box of space, such as a room, that sound stays in.
struct Zone {
    glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // a box (y is ignored for "inside")
    std::string name;
};

// A link between two zones, such as a door, and where it is.
struct Portal {
    int a = -1, b = -1;      // zones
    glm::vec3 pos{ 0.0f };   // its middle
    PortalState state = PortalState::Open;
    float closedLoss = 35.0f; // dB through it when closed (a wooden door)
    float windowLoss = 6.0f;  // dB when only its window is open
};

// Someone who may hear: an id and a place.
struct Listener {
    int id = 0;
    glm::vec3 pos{ 0.0f };
    float threshold = 24.4f; // dB that must reach them (a 60 dB sound just heard 60 m off: 60 - 20 log10(60))
    // The listening area: a 60 dB sound (a voice) is just heard this far away in the open.
    static float thresholdFor(float radius);
};

// What a listener heard: how loud, how far over the threshold and where it seems to come from.
struct Heard {
    int listener = 0;
    float level = 0.0f;       // dB that reached them
    float over = 0.0f;        // dB over their threshold
    glm::vec3 from{ 0.0f };   // where it seems to come from (the last portal, or the noise)
    float path = 0.0f;        // metres the sound went
    int portals = 0;          // portals it came through
    bool direct = false;      // by the straight `through` path (the sound engine's rays)
};

// The world of zones and portals, and how loud a noise gets to each listener.
class World {
// Adds a zone; returns its number.
public:
    int addZone(Zone zone);
    // Adds a portal; returns its number.
    int addPortal(Portal portal);
    // Opens or closes a portal.
    void setState(int portal, PortalState state);
    // The zones.
    const std::vector<Zone>& zones() const { return m_zones; }
    // The portals.
    const std::vector<Portal>& portals() const { return m_portals; }
    // The zone holding pos (the smallest box; -1 none).
    int zoneAt(const glm::vec3& pos) const;
    void clear();

    float airLoss = 0.05f; // dB per metre on top of the distance law

    // Everyone who hears a noise of `loudness` dB at 1 m at `pos`, loudest first.
    std::vector<Heard> noise(const glm::vec3& pos, float loudness, const std::vector<Listener>& listeners,
                             const std::function<float(const glm::vec3& from, const glm::vec3& to)>& through = {}) const;

    // Zones and portals from a glyph grid as khy/Gen.h writes it ('#' rock; cells centred on the
    // origin, `cell` metres, rows along +z): one zone per open run between portal cells (each a box
    // round its cells), one portal per cell `portalOf` returns true for (with its state).
    static World fromGrid(const std::vector<std::string>& rows, float cell, const std::function<bool(char glyph, PortalState& state)>& portalOf);
    // Which zone each cell of the last fromGrid is in (-1 rock or portal), rows first.
    std::vector<int> cellZone;
    int gridWidth = 0, gridHeight = 0;
    float gridCell = 1.0f;
    glm::vec3 cellPos(int x, int y) const; // as Layout::cellPos

private:
    std::vector<Zone> m_zones;
    std::vector<Portal> m_portals;
};

// How aware one listener is.
struct Alert {
    float level = 0.0f;           // 0 calm .. 1 alerted
    glm::vec3 lastHeard{ 0.0f };  // where to look
    float since = 1e9f;           // seconds since it last heard something
    // How alert someone is: calm, curious or alerted.
    enum class State : unsigned char { Calm, Curious, Alerted } state = State::Calm;
    float gainPerDb = 0.05f;      // level per dB over the threshold, at once (a bash 40 dB over: alerted)
    float decay = 0.08f;          // per second after a few seconds of quiet
    float curious = 0.25f, alerted = 0.7f;
};
// Adds what was heard (nullptr: nothing this step) and ages it by dt. Returns the state.
Alert::State update(Alert& alert, const Heard* heard, float dt);
const char* toString(Alert::State state); // "calm", "curious" or "alerted"

} // namespace khy::hearing

namespace khy {
class ScriptVM;
namespace hearing {
// hearing.* and door.* for Lua (docs/api/lua/hearing.yaml, door.yaml). `through` (may be empty) is the
// sound engine's straight transmission (AudioModule::soundPath), for the direct path.
void bindLua(ScriptVM& vm, std::function<float(const glm::vec3& from, const glm::vec3& to)> through);
} // namespace hearing
} // namespace khy
