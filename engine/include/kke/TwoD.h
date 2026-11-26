#pragma once
// Credit: see kke/EditorShell.h.

#include <glm/glm.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <array>
#include <vector>

namespace kke {

// The 2D toolkit's pure parts (ENG-F19, docs/TWO_D.md): tilemaps, sprite
// animation, 2D physics for platformers and top-down games, and parallax.
// Units are world units (1 = one tile by default), y up. Drawn by
// TwoDModule (kke/modules/TwoDModule.h) as lit sprites in the 3D renderer;
// everything here is CPU-only and tested in tests/test_two_d.cpp.

// A grid of tiles from one tileset (an atlas image of `columns` x `rows`
// tiles). Tile 0 is empty; tile n is the atlas cell n - 1, left to right,
// top to bottom. Solid tiles collide.
class Tilemap {
public:
    Tilemap() = default;
    Tilemap(int width, int height, float tileSize = 1.0f, const glm::vec2& origin = glm::vec2(0.0f));

    // The width in tiles.
    int width() const { return m_w; }
    // The height in tiles.
    int height() const { return m_h; }
    // The size of a tile.
    float tileSize() const { return m_tile; }
    glm::vec2 origin() const { return m_origin; } // world position of cell (0, 0)'s lower-left corner

    uint16_t at(int x, int y) const; // 0 outside
    // Sets one cell's tile (0 empty); ignored outside the map.
    void set(int x, int y, uint16_t tile);
    // Rows as text, the top row first: each character a tile from `legend`
    // ('.' or ' ' = empty); unknown characters are empty. Resizes the map.
    void fromText(const std::vector<std::string>& rows, const std::string& legend);

    // Which tiles collide (by tile id). All non-empty tiles by default.
    void setSolid(uint16_t tile, bool solid);
    // Whether a tile id collides (0 never does).
    bool solid(uint16_t tile) const;
    // Whether the tile in a cell collides.
    bool solidAt(int x, int y) const { return solid(at(x, y)); }
    // Tiles one-way platforms: solid only from above (you jump up through them).
    void setOneWay(uint16_t tile, bool oneWay);
    // Whether a tile id is a one-way platform.
    bool oneWay(uint16_t tile) const;
    // Slope tiles: solid below a straight line from `left` to `right`, the
    // heights (0..1 of a tile) at the tile's left and right edges. A 45-degree
    // ramp up to the right is (0, 1); a gentle one over two tiles is (0, 0.5)
    // then (0.5, 1). Bodies walk up and down them; their high side is a wall.
    void setSlope(uint16_t tile, float left, float right);
    // Makes a tile id flat again.
    void clearSlope(uint16_t tile);
    // Whether a tile id is a slope, with its left and right heights.
    bool slope(uint16_t tile, glm::vec2* leftRight = nullptr) const;
    // Height in world units of a slope cell's surface at world x (clamped to the cell).
    float slopeSurface(int x, int y, float worldX) const;

    // An isometric map's grid is not turned: its cells stay the logical grid (x across, y up) and the picture is drawn
    // as diamonds. This says where a cell's diamond is in the world, so the collision follows the picture:
    // `cell` is the diamond's width and height in pixels, `base` the world position of the picture's top-left corner
    // (the map's pixel (0, 0)) and `unitsPerPixel` how big a pixel is. Then solidShapes() gives one diamond per solid
    // cell and solidBoxes() none (a body that moves by grid cells can't use them).
    void setIsometric(const glm::vec2& cell, const glm::vec2& base, float unitsPerPixel);
    bool isometric() const { return m_isoPx > 0.0f; } // set by setIsometric
    // The corners of cell (x, y)'s diamond in the world, counter-clockwise from the left one (isometric maps).
    std::array<glm::vec2, 4> isoDiamond(int x, int y) const;

    // World <-> cell.
    glm::ivec2 cellAt(const glm::vec2& world) const;
    // A cell's lower-left corner in the world.
    glm::vec2 cellMin(int x, int y) const { return m_origin + glm::vec2(float(x), float(y)) * m_tile; }

    // The solid tiles merged into as few rectangles as possible (greedy rows
    // then down), for physics engines and debug drawing. One-way tiles apart.
    struct Box { glm::vec2 min, max; bool oneWay = false; };
    std::vector<Box> solidBoxes() const; // slope tiles are left out (see solidShapes)
    // Everything solid as convex polygons (counter-clockwise): the merged
    // boxes, then one polygon per slope tile. What the rigid bodies collide with.
    struct Shape { std::vector<glm::vec2> points; bool oneWay = false; };
    // The shapes, in that order.
    std::vector<Shape> solidShapes() const;

    // Changes whenever a tile or a tile's kind changes (to rebuild collision built from it).
    uint32_t version() const { return m_version; }

    // Flipped tiles (as drawn): 1 mirrored left-right, 2 upside down, 4 over
    // the diagonal (Tiled's three flip bits; with 1 and 2 that turns a tile).
    void setFlip(int x, int y, uint8_t flip);
    // A cell's flip bits (0 when none).
    uint8_t flip(int x, int y) const;

    // Animated tiles: a tile shows `frames[i]` for `seconds[i]` in turn
    // (Tiled's tile animations; twod.tileAnim). shown() is the tile drawn at `time`.
    struct Animation {
        std::vector<uint16_t> frames;
        std::vector<float> seconds;
    };
    void setAnimation(uint16_t tile, Animation animation); // no frames: stops it
    // The tile drawn for `tile` at `time` seconds (its animation's frame, or itself).
    uint16_t shown(uint16_t tile, float time) const;
    // Whether any tile is animated.
    bool animated() const { return !m_anims.empty(); }

    // The atlas cell of a tile (0-based) and its UV rectangle (u0, v0, u1, v1; v down).
    static glm::vec4 tileUv(uint16_t tile, int columns, int rows);

private:
    int m_w = 0, m_h = 0;
    float m_tile = 1.0f;
    glm::vec2 m_origin{0.0f};
    std::vector<uint16_t> m_cells;
    std::vector<uint8_t> m_flags; // per tile id: 1 solid, 2 one-way, 8 slope (default: solid when non-empty)
    glm::vec2 m_isoCell{0.0f}, m_isoBase{0.0f};
    float m_isoPx = 0.0f; // isometric: world units per pixel (0: an ordinary map)
    std::vector<glm::vec2> m_slopes; // per tile id: left and right heights when a slope
    std::vector<uint8_t> m_flips;    // per cell, empty until a tile is flipped
    std::vector<std::pair<uint16_t, Animation>> m_anims;
    uint32_t m_version = 0;
    // A tile id's solid, one-way and slope bits (an unset non-empty tile: solid).
    uint8_t flags(uint16_t tile) const;
};

// Frames of a sprite sheet played over time.
struct SpriteAnim {
    std::vector<int> frames; // atlas cells
    float fps = 10.0f;
    bool loop = true;
    std::vector<float> seconds{}; // how long each frame shows (Aseprite's per-frame timing); empty: 1 / fps each

    // The atlas cell at `time` seconds since it started.
    int frameAt(float time) const;
    // Seconds the whole animation takes once.
    float length() const;
    // Whether a non-looping animation has played to the end.
    bool finished(float time) const { return !loop && time >= length(); }
};

// 2D physics for characters and things (axis-aligned boxes) against a
// tilemap and each other: move-and-slide, one axis at a time, so a box
// never ends up inside a wall at any speed (steps split to under a tile).
// Kinematic by design: games get crisp, predictable platforming rather
// than a rigid-body simulation (that is what Jolt is for in 3D).
struct Body2D {
    glm::vec2 position{0.0f}; // centre
    glm::vec2 half{0.4f, 0.45f};
    glm::vec2 velocity{0.0f};
    float gravityScale = 1.0f;
    bool solid = true;   // other bodies stop at it (a crate); false: a trigger (a coin)
    bool movable = true; // static platforms that still move by script: false
    bool snap = true;    // stays on the ground walking down slopes instead of hopping off them
    // Results of the last step.
    bool onGround = false, hitCeiling = false, hitWall = false;
    bool onSlope = false;              // standing on a slope tile
    glm::vec2 groundNormal{0.0f, 1.0f}; // of what it stands on
    int groundObstacle = 0;            // the obstacle (a rigid body) it stands on, and rides
    // Against rigid bodies (World2D::Obstacle): how hard it pushes what it walks
    // into (a force, world units), and how heavy it is standing on one (a seesaw).
    float pushForce = 40.0f;
    float mass = 1.0f;
    int id = 0;
};

// A 2D physics world of characters and obstacles.
class World2D {
public:
    glm::vec2 gravity{0.0f, -30.0f};
    float maxFall = 25.0f;

    // Something solid that is neither a tile nor a body: a convex outline in
    // the world and how it moves (a rigid body's, kke::RigidWorld2D::obstacles).
    // Bodies stop against obstacles, stand on them and ride them.
    struct Obstacle {
        std::vector<glm::vec2> points; // counter-clockwise
        int id = 0;
        glm::vec2 centre{0.0f}, velocity{0.0f}; // velocity of the centre
        float spin = 0.0f;                      // radians per second about the centre
        bool dynamic = false;                   // can be pushed
        // How fast an obstacle moves at a point.
        glm::vec2 velocityAt(const glm::vec2& p) const { return velocity + spin * glm::vec2(-(p.y - centre.y), p.x - centre.x); }
    };
    // Sets the obstacles.
    void setObstacles(std::vector<Obstacle> obstacles) { m_obstacles = std::move(obstacles); }
    // The obstacles.
    const std::vector<Obstacle>& obstacles() const { return m_obstacles; }
    // What bodies did to dynamic obstacles in the last step: walked into one
    // (a push sideways up to the speed it wanted) or stood on one (its weight).
    struct Push {
        int obstacle = 0, body = 0;
        glm::vec2 point{0.0f}, force{0.0f};
        float speed = 0.0f; // a push: no harder once the obstacle moves this fast its way
        bool standing = false;
    };
    // The pushes of the last step.
    const std::vector<Push>& pushes() const { return m_pushes; }

    int add(const Body2D& body); // returns its id: body.id if set (> 0) and free, else the next one
    // Takes the body with this id out of the world.
    void remove(int id);
    // The body with this id; null when there is none.
    Body2D* find(int id);
    // Every body.
    const std::vector<Body2D>& bodies() const { return m_bodies; }

    // Advances every movable body by dt against the map (may be null) and
    // the solid bodies. Overlaps of a body with a non-solid one (triggers)
    // are listed in overlaps() after the step.
    void step(float dt, const Tilemap* map);
    // Several tilemaps at once (a Tiled map's layers, a level plus a breakable wall).
    void step(float dt, std::span<const Tilemap* const> maps);
    // The pairs of bodies (ids) overlapping after the last step, where at least one is not solid.
    const std::vector<std::pair<int, int>>& overlaps() const { return m_overlaps; }

    // The first thing a ray from `from` along `dir` (up to `length`) hits: a
    // solid tile (slopes too) or a solid body. False when nothing.
    bool raycast(const glm::vec2& from, const glm::vec2& dir, float length, const Tilemap* map, glm::vec2& hit, int* bodyId = nullptr) const;
    bool raycast(const glm::vec2& from, const glm::vec2& dir, float length, std::span<const Tilemap* const> maps, glm::vec2& hit,
                 int* bodyId = nullptr) const;

private:
    // Moves a body along one axis (0 x, 1 y) in small steps against the tiles, climbing up to `stepUp` (a slope).
    void moveAxis(Body2D& b, int axis, float amount, std::span<const Tilemap* const> maps, float stepUp);
    std::vector<Body2D> m_bodies;
    std::vector<Obstacle> m_obstacles;
    std::vector<Push> m_pushes;
    std::vector<std::pair<int, int>> m_overlaps;
    int m_next = 1;
};

// A background layer that scrolls slower (far) or faster (near) than the
// camera: its offset is camera * (1 - factor) for factor 0 (fixed to the
// screen) .. 1 (moves with the world).
struct ParallaxLayer {
    float factor = 0.5f;
    glm::vec2 offset{0.0f};
    bool repeatX = true, repeatY = false;
    // Where to draw the layer's origin for a camera at `camera`.
    glm::vec2 positionFor(const glm::vec2& camera) const { return offset + camera * (1.0f - factor); }
};

// A point light in 2D (lit sprites take it per pixel in engine/shaders/sprite2d.frag):
// falls off smoothly to nothing at `radius`.
struct Light2D {
    glm::vec2 position{0.0f};
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    float radius = 6.0f;
    float height = 1.0f; // above the sprites: how sideways it reaches normal-mapped bumps
    // What it adds at `at` (the CPU mirror of the shader).
    glm::vec3 lightAt(const glm::vec2& at) const;
    // On a normal-mapped pixel facing `normal` (world space, z out of the
    // screen): brighter where the bump faces the light, darker facing away; a
    // flat (0, 0, 1) normal as lightAt(at) (until the light is far and low).
    glm::vec3 lightAt(const glm::vec2& at, const glm::vec3& normal) const;
    // Walls, crates and occluders cast shadows from it (ShadowMap2D).
    bool shadows = false;
    // How far light reaches into what casts the shadow: the lit face of a wall
    // or a crate (else the occluder's own art would be dark).
    float shadowDepth = 0.4f;
};

// A 2D light's shadows, as Godot's 2D lights make them: one distance per
// direction around the light (kBins of them) to the first occluder edge, or
// the light's radius. A point is lit when it is no farther than that (plus
// the light's shadowDepth), blended between the two nearest directions for
// a soft edge. Occluders are line segments: the outlines of solid tiles,
// rigid bodies and twod.occluder shapes. engine/shaders/sprite2d.frag samples the
// same table; visibility() is its CPU mirror.
struct ShadowMap2D {
    static constexpr int kBins = 512;
    std::vector<float> distance = std::vector<float>(size_t(kBins), 0.0f);
    // `segments`: pairs of points (each edge from [2k] to [2k + 1]).
    void build(const Light2D& light, std::span<const glm::vec2> segments);
    // 0 (in shadow) to 1 (lit).
    float visibility(const Light2D& light, const glm::vec2& at) const;
};

} // namespace kke
