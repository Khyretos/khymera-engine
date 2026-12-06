#pragma once

#include "khy/RigidWorld2D.h"
#include "khy/TwoD.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class Application;
class ScriptVM;
struct RenderContext;

// The 2D toolkit for scripts (ENG-F19, docs/TWO_D.md): `twod.*` in Lua.
// Atlases (sprite sheets and tilesets), tilemaps from text, sprites with
// animations, 2D bodies (khy::World2D) that sprites can ride, 2D lights
// and parallax layers, drawn over the 3D view with an orthographic camera
// (a 2D game draws nothing in 3D; a 3D game can use it for a 2D layer).
// Owned by ScriptModule, like ScriptTerrain; without an app (tests)
// nothing is drawn.
class ScriptTwoD {
public:
    // The twod.* library for `app` (null: no drawing, for tests).
    explicit ScriptTwoD(Application* app);
    ~ScriptTwoD();
    ScriptTwoD(const ScriptTwoD&) = delete;
    ScriptTwoD& operator=(const ScriptTwoD&) = delete;

    // Adds the twod.* functions to a script.
    void bind(ScriptVM& vm);
    void fixedUpdate(float dt); // physics
    void update(float dt);      // animations
    // Draws the 2D layer (maps and sprites, lit by the 2D lights) through the camera.
    void render(const RenderContext& ctx);
    void release(const std::string& source); // what a script made goes when it reloads
    // Forgets every map, sprite, light, atlas and project dungeon (a fresh start).
    void clear();

    std::vector<std::filesystem::path> searchDirs; // where atlas images are looked up (the game's folders)

    // What render() would draw, for tests and the overlay: quads in order.
    struct Quad {
        glm::vec2 corners[4]; // lower-left, lower-right, upper-right, upper-left
        glm::vec4 uv;         // u0, v0, u1, v1 (v down)
        uint8_t flip = 0;     // 1 left-right, 2 upside down, 4 over the diagonal (Tilemap::setFlip)
        glm::vec4 color;
        int atlas = -1;       // -1 = flat colour
        bool lit = true;      // the 2D lights and ambient reach it
    };
    // Builds the quads to draw.
    void buildQuads(float aspect, std::vector<Quad>& out) const;
    // The view and projection matrix.
    glm::mat4 viewProj(float aspect) const;
    // A quad's texture right (xy) and up (zw) as unit world directions, from its
    // corners and their (a, b) in the cell (b down): how a normal map turns and flips.
    static glm::vec4 textureAxes(const glm::vec2 (&corners)[4], const glm::vec2 (&ab)[4]);
    // The 2D light reaching a point (ambient plus every light the shader takes), flat; the shader's mirror.
    glm::vec3 lightAt(const glm::vec2& p, bool lit) const;
    // The lights the shader gets: all, or the `most` nearest the view.
    std::vector<const Light2D*> lightsInView(float aspect, size_t most) const;
    // What casts 2D shadows, as edges (pairs of points): solid tiles of the
    // colliding tilemaps (not one-way ones), rigid bodies and twod.occluder shapes.
    void shadowSegments(std::vector<glm::vec2>& out) const;

    // A tilemap layer as the 2D editor lists it (task 67).
    struct MapInfo {
        int id = 0;
        std::string source, atlas; // the script that made it; the atlas name
        int width = 0, height = 0, columns = 1, rows = 1;
        float tileSize = 1.0f;
        glm::vec2 origin{0.0f};
        bool collides = true, visible = true;
    };
    // Every tilemap layer.
    std::vector<MapInfo> mapInfos() const;
    // The tiles of a layer, to paint on (`set` and `setSolid` bump its version, so shadows and collision follow); null for an unknown id.
    Tilemap* editableMap(int id);
    // The average colour of every cell of a layer's atlas picture, one packed RGBA (red lowest byte) per cell, cell 0 first (the editor paints tiles with them);
    // empty when the layer has no atlas or the picture cannot be read. Read once per atlas, then remembered.
    const std::vector<uint32_t>& tileColours(int mapId) const;
    // Cell `cell` of a layer's atlas as the editor's panels draw it: `texture` is a gui::TextureId (khy/Gui.h; draw with
    // gui::image or DrawList::addImage), 0 until the game has drawn the layer once or with no atlas; `uv` is the cell
    // in it (u0, v0, u1, v1).
    struct TilePicture {
        uint64_t texture = 0;
        glm::vec4 uv{ 0.0f, 0.0f, 1.0f, 1.0f };
    };
    // The atlas picture of tile `cell` of map `mapId`, for drawing it in a tool panel.
    TilePicture tilePicture(int mapId, int cell) const;
    // A light, a sprite or an occluder, for the 2D editor's overlay.
    struct Mark {
        int id = 0;
        std::string kind, source; // "light", "sprite", "occluder"
        glm::vec2 position{0.0f};
        float radius = 0.0f;      // a light's reach; a sprite's half size
        glm::vec2 home{0.0f};     // where the script put it
        bool movable = false;     // a light, or a sprite that follows no body: the editor may drag it
    };
    // Moves a light or a sprite of that kind ("light", "sprite") by id; false when it is unknown, follows a body, or is already there. Save keeps it (tilemap_edits.json "marks"),
    // the script's next run puts it there; a script that moves it every frame wins over the editor.
    bool moveMark(const std::string& kind, int id, const glm::vec2& position);
    // Every light, sprite and occluder with where it is.
    std::vector<Mark> marks() const;
    // The objects of Tiled object layers (twod.tiled), for the 2D editor: move, delete and add them. The game gets the edited list on its next run
    // (`objects` of the twod.tiled result); the running game keeps what it already made from them.
    struct ObjectMark {
        int id = 0;                  // the Tiled object id; objects added in the editor count up from 100000
        std::string name, type, layer, file, source; // file: the map's file name; source: the script that loaded it
        glm::vec2 position{0.0f}, home{0.0f}, size{0.0f}; // world centre now, where the map put it, its box
        bool point = false, ellipse = false, deleted = false, added = false;
    };
    // Every object of the loaded maps, deleted ones included (their `deleted` flag set).
    const std::vector<ObjectMark>& objects() const { return m_objects; }
    // Puts object `index` at `position` (world centre); false when there is no such object or it is there already.
    bool moveObject(size_t index, const glm::vec2& position);
    // Marks object `index` deleted (or brings it back with false); false when nothing changed.
    bool deleteObject(size_t index, bool deleted);
    // A new point object on the layer of the same map file; its index, or -1 when there is no object layer.
    int addObject(const std::string& file, const std::string& name, const std::string& type, const glm::vec2& position);
    // Static physics shapes drawn in the editor (box, circle, polygon), made again with the script's tilemaps on every run (tilemap_edits.json "shapes").
    // They are real static bodies of the 2D physics world; `points` are relative to `position`.
    struct ShapeMark {
        int id = 0;
        std::string source, type; // the script whose tilemaps carry it; "box", "circle", "polygon"
        glm::vec2 position{0.0f}, size{1.0f};
        float radius = 0.5f;
        std::vector<glm::vec2> points;
        bool deleted = false;
    };
    // Every shape drawn in the editor, deleted ones included (their `deleted` flag set).
    const std::vector<ShapeMark>& shapes() const;
    int addShape(const ShapeMark& shape); // its index, or -1 (a polygon needs 3 to 8 points that are not in a line)
    // Moves editor shape `index` (and its body); false when it is not there or did not move.
    bool moveShape(size_t index, const glm::vec2& position);
    // Deletes (or brings back) editor shape `index` and its body; false when nothing changed.
    bool deleteShape(size_t index, bool deleted);
    // Where the tile edits are written, beside the scripts: tilemap_edits.json.
    std::filesystem::path mapEditsFile() const;
    // Writes every layer's tiles to mapEditsFile(); a layer made again (same script, same order) gets them back. False with `error` set when it cannot.
    [[nodiscard]] bool saveMapEdits(std::string* where = nullptr, std::string* error = nullptr) const;


    // ---- Project tilemaps: made in the editor, kept in the project (docs/TWO_D.md "Project tilemaps"; task LESSONS, G1 and G2).
    // A beginner needs no script: the 2D panel's "New tilemap" and "Tile picture" write twod_project.json in the project folder, and every run of the game
    // makes the same atlases and tilemaps again (tiles and solid flags are kept in that file too). All of it goes through these calls.
    struct ProjectAtlas {
        std::string name, image; // image: a path inside the project folder ("assets/sprites/tiles.png")
        int tile = 0;            // the cell's size in pixels (cells touch: no margin, no spacing)
        bool smooth = true;      // blended (and mipmapped) sampling, for hand-drawn art like Kenney's; false: nearest texel, for crisp pixel art
    };
    // The project's folder: KHY_PROJECT_DIR when the editor opened it, else the scripts' folder's parent (or the scripts' folder itself when it is not called scripts).
    std::filesystem::path projectFolder() const;
    // Where the project's tilemaps are written: twod_project.json in the project's folder, beside game.json.
    std::filesystem::path projectFile() const;
    // Adds (or replaces, by name) an atlas: `image` is inside projectFolder(), `tile` the cell size in pixels. The picture's width and height must hold at least one cell.
    bool addProjectAtlas(const std::string& name, const std::string& image, int tile, std::string* error = nullptr, bool smooth = true);
    // Takes an atlas away again (undo), when no project tilemap uses it; false then.
    bool removeProjectAtlas(const std::string& name);
    // Adds an empty tilemap of width x height cells, each `tileSize` world units; its layer id, or -1 with `error` set (bad name, size 1..512, unknown atlas).
    int addProjectMap(const std::string& name, const std::string& atlas, int width, int height, float tileSize, std::string* error = nullptr);
    // Removes a project tilemap by layer id (undo); false for any other layer.
    bool removeProjectMap(int id);
    // The atlases and tilemaps made this way.
    const std::vector<ProjectAtlas>& projectAtlases() const { return m_projectAtlases; }
    // The project tilemap's name for a layer id, "" for a layer a script made.
    std::string projectMapName(int id) const;
    // Writes twod_project.json (atlases, tilemaps with their tiles and solid flags); false with `error` set when it cannot.
    [[nodiscard]] bool saveProject(std::string* where = nullptr, std::string* error = nullptr) const;
    // Reads twod_project.json when there is one (once, at the game's start; the first update does it): false with `error` set when the file is bad.
    [[nodiscard]] bool loadProject(std::string* error = nullptr);

    // ---- Project dungeons (G5): the engine's own dungeon generator (khy/Gen.h) drawn into a project tilemap, with the places a game needs.
    // Settings in, results out. `rooms` are in cells (y up from the lower left, as Tilemap); every list is the same for the same seed.
    struct ProjectDungeon {
        std::string name = "dungeon"; // also the name of the project tilemap it fills
        std::string view = "top-down"; // "top-down", "isometric" or "side-scroller" (G4): how the dungeon is laid out and how a game shows it
        bool gravity = false;          // result: true for the side-scroller (things fall); the game sets its bodies' gravity from it
        int seed = 1, rooms = 10, width = 48, height = 36;
        int enemiesPerRoom = 2, coins = 5;
        glm::vec3 floorColour{ 1.0f, 0.92f, 0.75f }, wallColour{ 0.36f, 0.27f, 0.22f }; // a light warm floor and deep brown walls: they differ in colour and brightness
        int floorTile = 1, wallTile = 7; // atlas cells + 1 (the palette's tile numbers): Kenney's dungeon sheet has a plain floor at 1 and a plank wall at 7
        // One room the generator made, in tile cells.
        struct Room { int x = 0, y = 0, w = 1, h = 1; };
        std::vector<Room> roomList;           // every room the generator made
        glm::ivec2 start{ 0 }, exit{ 0 };     // where the player starts (the entrance room) and the exit (the room furthest away)
        std::vector<glm::ivec2> enemies, coinCells; // enemiesPerRoom in each room but the first; `coins` in different rooms
    };
    // Makes the dungeon and fills (or makes) the project tilemap of that name: walls get wallTile (solid), floor floorTile (not solid). Fills the result
    // fields of `d`. False with `error` set (no tile picture yet, a size the map cannot be, the generator's own reason).
    bool makeProjectDungeon(ProjectDungeon& d, std::string* error = nullptr);
    // The project's dungeons, as made.
    const std::vector<ProjectDungeon>& projectDungeons() const { return m_projectDungeons; }
    // For undo: everything about a dungeon and its tilemap before Make dungeon, and putting it back (a dungeon that did not exist is removed).
    struct DungeonSnapshot {
        bool hadDungeon = false;
        ProjectDungeon dungeon;
        bool hadMap = false;
        int width = 0, height = 0;
        float tileSize = 1.0f;
        std::string atlas;
        std::vector<uint16_t> tiles;
        std::string solid;
    };
    // The isometric view's two-way conversion (G12): a point on the dungeon's top-down collision grid (world units) to where it is drawn in the isometric
    // picture, and back. A game moves things on the grid (where walls collide) and puts their sprites at isoScreen. False when the dungeon is not isometric.
    bool isoScreen(const std::string& dungeon, const glm::vec2& plan, glm::vec2& screen) const;
    // The other way: a point in the isometric picture back to the collision grid.
    bool isoPlan(const std::string& dungeon, const glm::vec2& screen, glm::vec2& plan) const;
    // The dungeon and tilemap of that name as they are now (for Make dungeon's undo step).
    DungeonSnapshot snapshotProjectDungeon(const std::string& name) const;
    // Puts a snapshot back; a dungeon that did not exist then is removed.
    void restoreProjectDungeon(const std::string& name, const DungeonSnapshot& before);

    // The part of the window the 2D layer's view is (fractions, top-left origin): the editor sets it to its scene view so the layer is centred and sized there instead of
    // behind the panels. A game never calls it; the whole window by default.
    struct ViewRect { float x = 0.0f, y = 0.0f, w = 1.0f, h = 1.0f; };
    // Sets the part of the window the game is seen in (the editor's scene view).
    void setViewRect(const ViewRect& r) { m_viewRect = r; }
    // Pixels a world unit is drawn as (0 = the camera's height decides): whole-number zoom, the camera on whole pixels. Kept in twod_project.json.
    void setPixelsPerUnit(float ppu) { m_pixelsPerUnit = std::max(0.0f, ppu); }
    // Pixels a world unit is drawn as (0: the camera's height decides).
    float pixelsPerUnit() const { return m_pixelsPerUnit; }
    // The frame's height in pixels (the draw sets it; a test may).
    void setFramePixels(float h) { m_framePx = h; }

    // The 2D camera now (what twod.camera returns): where it looks and how many world units tall the view is.
    glm::vec2 cameraCentre() const { return m_camera; }
    // How many world units tall the camera's view is.
    float cameraHeight() const { return m_viewHeight; }
    // Keeps the view inside a box of the world (twod.bounds): the camera stops where the view would show past an edge,
    // and a view wider or taller than the box is centred on it. min > max on either axis: no bounds.
    void setCameraBounds(const glm::vec2& min, const glm::vec2& max) { m_boundsMin = min; m_boundsMax = max; }
    // Where the camera looks once the bounds are applied, for a window `aspect` wide (width over height).
    glm::vec2 boundedCamera(float aspect) const;

    // The 2D world.
    World2D& world() { return m_world; }
    // The 2D physics world.
    RigidWorld2D& rigid() { return m_rigid; }
    // The 2D simulation (bodies and rigid bodies), bit for bit; 0 with nothing 2D (replays).
    uint64_t stateHash() const;

    std::vector<const Tilemap*> collisionMaps() const; // every tilemap that collides (what characters walk on: ordinary grids)
    std::vector<const Tilemap*> rigidMaps() const;     // those, and the isometric ones whose diamonds rigid bodies and light edges use
private:
    // A picture cut into cells: its name, file, grid, pixel look, sizes and normal map.
    struct Atlas {
        std::string name, path, source;
        int columns = 1, rows = 1;
        bool pixel = true;
        int width = 0, height = 0;               // pixels, when known (Tiled tilesets)
        int tileW = 0, tileH = 0, margin = 0, spacing = 0; // pixels: cells with gaps between them (Tiled)
        std::string normal; // a normal map laid out as the image (bumps the 2D lights pick out), or none
        // Pixels made in memory (an Aseprite sheet) instead of read from `path`; width * height RGBA.
        std::shared_ptr<const std::vector<uint8_t>> pixels, normalPixels;
        // Cell `cell`'s rectangle in the picture (u0, v0, u1, v1).
        glm::vec4 cellUv(int cell) const;
    };
    // One tilemap layer: its map, atlas, depth, parallax, tint and (an isometric view) the layer it copies.
    struct MapLayer {
        int id = 0;
        std::string source;
        Tilemap map;
        int atlas = -1;
        float z = 0.0f;
        float parallax = 1.0f; // 1 moves with the world
        bool collides = true;
        bool isoSolid = false; // an isometric layer that collides (as diamonds, for rigid bodies and shadows; not for characters)
        bool visible = true; // hidden Tiled layers still collide
        glm::vec4 tint{1.0f};
        // An isometric Tiled layer (drawn only; collision stays off): the diamond's size in pixels, the
        // world size of a pixel (0: an ordinary layer), and the world position of the map picture's top-left.
        glm::vec2 isoCell{0.0f};
        float isoPx = 0.0f;
        glm::vec2 isoBase{0.0f};
        // The isometric picture of a project dungeon (G12): this layer only draws; the top-down layer `isoOf` (hidden, still colliding) is the collision grid it copies.
        int isoOf = 0;
        std::vector<glm::vec4> tileTints; // by tile number: a colour that tile is drawn in (white = as painted); empty for most layers
        bool isoWarp = false; // draw each cell's picture warped onto its diamond (a top-down picture seen isometrically), not as a tall sprite on it
        uint32_t isoSeen = 0xFFFFFFFFu;
    };
    // A sprite: its picture cell, place, size, animation and look.
    struct Sprite {
        int id = 0;
        std::string source;
        int atlas = -1;
        int frame = 0;
        glm::vec2 position{0.0f}, size{1.0f}, anchor{0.5f};
        float rotation = 0.0f; // radians
        float z = 0.0f;
        bool flipX = false, flipY = false, visible = true, lit = true;
        glm::vec4 color{1.0f};
        int body = 0;          // follows this body (World2D id)
        int rigid = 0;         // follows this rigid body (RigidWorld2D id), turning with it
        SpriteAnim anim;
        float animTime = 0.0f;
        bool animating = false;
        glm::vec2 home{0.0f};
        bool edited = false;
    };
    // A 2D light a script placed, and where it was put.
    struct Light {
        int id = 0;
        std::string source;
        Light2D light;
        glm::vec2 home{0.0f};
        bool edited = false; // the editor moved it (a light the script moves itself is not saved)
    };
    // A shape that casts 2D shadows: its points and whether it is closed.
    struct Occluder {
        int id = 0;
        std::string source;
        std::vector<glm::vec2> points;
        bool closed = true;
    };
    std::vector<ProjectAtlas> m_projectAtlases;
    // A tilemap the project file made: its layer id, name and atlas.
    struct ProjectMap { int id = 0; std::string name, atlas; };
    std::vector<ProjectMap> m_projectMaps;
    std::vector<ProjectDungeon> m_projectDungeons;
    // A tile's own colour on top of its layer's tint (white where none was set).
    static glm::vec4 tileTint(const MapLayer& m, uint16_t tile);
    // Gives a project dungeon's map its floor and wall colours.
    void applyDungeonColours(const ProjectDungeon& d);
    ViewRect m_viewRect;
    float m_pixelsPerUnit = 0.0f; // 0: the camera's height decides the zoom
    float m_framePx = 0.0f;       // the frame's height in pixels, from the last draw
    // Width over height of one cell of atlas `atlas` (1 when unknown).
    float cellAspect(int atlas) const;
    // The camera moved so the view rectangle shows what the camera looks at (snapped to whole pixels with pixelsPerUnit).
    glm::vec2 effectiveCamera(float aspect) const;
    // The window's height in world units (by pixelsPerUnit, else the camera's height over the view's share).
    float effectiveHeight() const;
    bool m_cameraSet = false, m_backgroundSet = false; // a script chose the camera or the background: the project dungeon leaves them alone
    void fitProjectView(const ProjectDungeon& d);       // camera on the whole dungeon and a paper background, unless a script chose its own
    // Makes the isometric layer that draws top-down layer `planId`.
    void makeIsoView(int planId);
    // Removes it.
    void dropIsoView(int planId);
    // Copies each top-down layer's tiles into its isometric view.
    void syncIsoViews();
    // Fills (or makes anew at a new size) the dungeon's tilemap from `open` (true: floor), with its colours, view and camera; false with why.
    [[nodiscard]] bool applyDungeon(ProjectDungeon& d, int w, int h, const std::function<bool(int, int)>& open, std::string* error);
    // A side-view dungeon: chambers in a row with tunnels and platforms, all from the seed.
    [[nodiscard]] bool buildSideDungeon(ProjectDungeon& d, const std::vector<int>& roomWidths, std::string* error);
    bool m_projectLoaded = false;
    struct Gpu;
    void addMap(MapLayer&& m); // keeps it; a saved edit of the same layer is put back

    Application* m_app;
    std::vector<Atlas> m_atlases;
    std::vector<MapLayer> m_maps;
    mutable std::map<std::pair<std::string, std::string>, std::vector<uint32_t>> m_tileColourCache; // atlas name + path
    std::vector<Sprite> m_sprites;
    std::vector<Light> m_lights;
    std::vector<std::pair<int, std::string>> m_bodies; // body id, owner
    std::vector<std::pair<int, std::string>> m_rigids; // rigid body id, owner
    struct JointRef { int id = 0, joint = 0; std::string source; }; // our id, RigidWorld2D's, owner
    std::vector<JointRef> m_joints;
    std::vector<std::pair<int, glm::vec4>> m_rigidColors; // rigid bodies drawn as flat shapes
    std::vector<Occluder> m_occluders;
    std::vector<ObjectMark> m_objects;
    // A shape the editor added to a map, and its static body (0 when deleted).
    struct EditorShape {
        ShapeMark mark;
        int rigid = 0; // the static body, 0 when deleted
    };
    std::vector<EditorShape> m_editorShapes;
    mutable std::vector<ShapeMark> m_shapeView;
    std::set<std::string> m_shapesLoaded; // scripts whose saved shapes were made
    // Makes the static 2D body for an editor shape.
    bool makeShapeBody(EditorShape& e);
    // Makes the editor's saved shapes for a script's maps (once per script).
    void loadSavedShapes(const std::string& source);
    // A saved position for the Nth light or sprite a script made (tilemap_edits.json "marks"), or none.
    [[nodiscard]] bool savedMarkPosition(const std::string& kind, const std::string& source, size_t index, glm::vec2& out) const;
    // The tiles' shadow edges, kept until a colliding map changes.
    mutable std::vector<glm::vec2> m_tileEdges;
    mutable std::vector<std::pair<const Tilemap*, uint32_t>> m_tileEdgeVersions;
    World2D m_world;
    RigidWorld2D m_rigid;
    float m_fixedDt = 1.0f / 60.0f;
    glm::vec2 m_camera{0.0f};
    glm::vec2 m_boundsMin{1.0f}, m_boundsMax{-1.0f}; // twod.bounds; min > max: none
    float m_time = 0.0f;        // seconds, for animated tiles
    float m_viewHeight = 12.0f; // world units from the bottom of the screen to the top
    glm::vec3 m_ambient{1.0f};  // 1 = unlit (no 2D lights): sprites as painted
    glm::vec4 m_clear{0.0f};    // a = 0: draw over the 3D view
    int m_next = 1;
    bool m_active = false;      // anything to draw
    std::unique_ptr<Gpu> m_gpu;

    // The sprite with this id, or null.
    Sprite* sprite(int id);
    // The map layer with this id, or null.
    MapLayer* layer(int id);
    int tiled(lua_State* L, const std::string& source); // twod.tiled
    int ldtk(lua_State* L, const std::string& source);  // twod.ldtk
    int aseprite(lua_State* L, const std::string& source); // twod.aseprite
    int addAtlas(Atlas a); // by name: replaces one of the same name; its index
    // True when `p` is inside one of the game's own folders (R7: nothing outside is read).
    bool inGameFolder(const std::filesystem::path& p) const;
};

} // namespace khy
