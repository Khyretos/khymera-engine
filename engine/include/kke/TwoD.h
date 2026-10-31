#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <utility>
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

    int width() const { return m_w; }
    int height() const { return m_h; }
    float tileSize() const { return m_tile; }
    glm::vec2 origin() const { return m_origin; } // world position of cell (0, 0)'s lower-left corner

    uint16_t at(int x, int y) const; // 0 outside
    void set(int x, int y, uint16_t tile);
    // Rows as text, the top row first: each character a tile from `legend`
    // ('.' or ' ' = empty); unknown characters are empty. Resizes the map.
    void fromText(const std::vector<std::string>& rows, const std::string& legend);

    // Which tiles collide (by tile id). All non-empty tiles by default.
    void setSolid(uint16_t tile, bool solid);
    bool solid(uint16_t tile) const;
    bool solidAt(int x, int y) const { return solid(at(x, y)); }
    // Tiles one-way platforms: solid only from above (you jump up through them).
    void setOneWay(uint16_t tile, bool oneWay);
    bool oneWay(uint16_t tile) const;

    // World <-> cell.
    glm::ivec2 cellAt(const glm::vec2& world) const;
    glm::vec2 cellMin(int x, int y) const { return m_origin + glm::vec2(float(x), float(y)) * m_tile; }

    // The solid tiles merged into as few rectangles as possible (greedy rows
    // then down), for physics engines and debug drawing. One-way tiles apart.
    struct Box { glm::vec2 min, max; bool oneWay = false; };
    std::vector<Box> solidBoxes() const;

    // The atlas cell of a tile (0-based) and its UV rectangle (u0, v0, u1, v1; v down).
    static glm::vec4 tileUv(uint16_t tile, int columns, int rows);

private:
    int m_w = 0, m_h = 0;
    float m_tile = 1.0f;
    glm::vec2 m_origin{0.0f};
    std::vector<uint16_t> m_cells;
    std::vector<uint8_t> m_flags; // per tile id: 1 solid, 2 one-way (default: solid when non-empty)
    uint8_t flags(uint16_t tile) const;
};

// Frames of a sprite sheet played over time.
struct SpriteAnim {
    std::vector<int> frames; // atlas cells
    float fps = 10.0f;
    bool loop = true;

    // The atlas cell at `time` seconds since it started.
    int frameAt(float time) const;
    float length() const { return frames.empty() || fps <= 0.0f ? 0.0f : float(frames.size()) / fps; }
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
    // Results of the last step.
    bool onGround = false, hitCeiling = false, hitWall = false;
    int id = 0;
};

class World2D {
public:
    glm::vec2 gravity{0.0f, -30.0f};
    float maxFall = 25.0f;

    int add(const Body2D& body); // returns its id
    void remove(int id);
    Body2D* find(int id);
    const std::vector<Body2D>& bodies() const { return m_bodies; }

    // Advances every movable body by dt against the map (may be null) and
    // the solid bodies. Overlaps of a body with a non-solid one (triggers)
    // are listed in overlaps() after the step.
    void step(float dt, const Tilemap* map);
    const std::vector<std::pair<int, int>>& overlaps() const { return m_overlaps; }

    // The first thing a ray from `from` along `dir` (up to `length`) hits: a
    // solid tile or a solid body. False when nothing.
    bool raycast(const glm::vec2& from, const glm::vec2& dir, float length, const Tilemap* map, glm::vec2& hit, int* bodyId = nullptr) const;

private:
    void moveAxis(Body2D& b, int axis, float amount, const Tilemap* map);
    std::vector<Body2D> m_bodies;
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

// A point light in 2D (lit sprites take it per pixel in TwoDModule's
// shader): falls off smoothly to nothing at `radius`.
struct Light2D {
    glm::vec2 position{0.0f};
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    float radius = 6.0f;
    // What it adds at `at` (the CPU mirror of the shader).
    glm::vec3 lightAt(const glm::vec2& at) const;
};

} // namespace kke
