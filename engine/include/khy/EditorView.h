#pragma once
// Credit: see khy/EditorShell.h.

#include "khy/Application.h"
#include "khy/Picking.h"

#include <glm/glm.hpp>

#include <vector>

// The scene view's math (phase 2, docs/EDITOR.md "The scene view"): the
// editor's free camera, what a click picks, the sun's handle and drawing
// world lines on the screen. Plain logic, no ImGui, unit-tested
// (tests/test_editor_view.cpp); EditorViewport.cpp draws with it.
namespace khy::editor {

// A camera that flies (Godot's and Unity's: hold the right mouse button,
// look with the mouse, move with W A S D, Q and E for down and up). Yaw 0
// looks along -z (north), 90 degrees along +x; pitch up is positive.
struct FlyCamera {
    glm::vec3 position{0.0f};
    float yaw = 0.0f, pitch = 0.0f; // radians
    float speed = 6.0f;             // metres a second (the wheel while flying changes it)
    float focus = 5.0f;             // how far ahead the camera's target is put
    // G1018 (Kees 21 Dec: the editor's navigation set to taste, Prefs viewDistance, lookSpeed, zoomStep and glide):
    float lookScale = 1.0f;         // the mouse's turn, times the standard 0.0035 radians a pixel
    float zoomStep = 0.15f;         // one wheel notch zooms this share of the distance to the target
    float glide = 0.0f;             // seconds to get up to speed, to stop and to finish a wheel zoom; 0: snappy, at once
    glm::vec3 velocity{0.0f};       // metres a second, while it glides
    float zoomLeft = 0.0f;          // metres of a smooth wheel zoom still to go (forward positive)

    static constexpr float kMinSpeed = 0.25f, kMaxSpeed = 400.0f;
    // The farthest the target may be ahead: a city seen from high up (it was 500 m, and zooming out
    // past that left the steps tied to 500 m while the camera kept going, so zooming in barely moved).
    static constexpr float kMaxFocus = 20000.0f;

    // Starts where `c` is, looking where it looks.
    static FlyCamera from(const Camera& c);
    glm::vec3 forward() const;
    glm::vec3 right() const; // level: no roll
    // Mouse movement in pixels (right and down positive) turns it; pitch stops short of straight up or down.
    void look(float dx, float dy, float radiansPerPixel = 0.0035f);
    // `input` in the camera's own axes, each -1..1: x right, y up, z forward. `boost` multiplies the speed (Shift).
    void move(const glm::vec3& input, float dt, float boost = 1.0f);
    // Wheel notches: forward (positive) or back, zoomStep of the distance to the target a notch. With a glide the step is
    // added to zoomLeft and finishZoom() goes it over the next frames.
    void dolly(float notches);
    // Goes part of zoomLeft (all of it without a glide, or once under a millimetre is left). Called every frame.
    void finishZoom(float dt);
    // No movement keys held: with a glide the camera slows to a stop (velocity falls off over `glide` seconds); snappy, it
    // stands still. Called every frame nothing drives move().
    void coast(float dt);
    // Stops any glide and smooth zoom where the camera is (a jump: framing, a view cube face, a typed place).
    void stop();
    // How far the camera draws, its far plane: `viewDistance` metres, and never short of what it looks at (half again the
    // focus, so zooming far out to see a whole city still shows it). Up to kMaxViewDistance (khy/EditorShell.h).
    float farPlane(float viewDistance) const;
    // Drags the view sideways and up (middle mouse), in metres.
    void pan(float rightMetres, float upMetres);
    // The wheel while flying: faster (positive) or slower, by a fifth a notch.
    void changeSpeed(float notches);
    // Moves back along the view until the box (its sphere) just fits in the view (F: frame the selection).
    void frame(const glm::vec3& lo, const glm::vec3& hi, float fovDegrees, float aspect);
    // The same, but as close as keeps every corner of the box inside `fill` of the view (0.8: a tenth of a margin each
    // side): a flat level or a wall seen at an angle fills the picture instead of sitting small in a sphere's frame.
    void frameTight(const glm::vec3& lo, const glm::vec3& hi, float fovDegrees, float aspect, float fill = 0.8f);
    // Looks straight down (as near as the pitch goes; north, -z, at the top of the view) from above
    // the box, high enough that its whole ground plan fits the view (a level's plan: task 162f).
    void lookDown(const glm::vec3& lo, const glm::vec3& hi, float fovDegrees, float aspect);
    // Turns about what it looks at (focus ahead stays put) until it looks along `dir` (the view cube's faces: -x for
    // the view from the right). Straight up or down goes as near as the pitch allows, north (-z) at the top.
    void lookAlong(const glm::vec3& dir);
    // Stands at `from` and looks at `at` (editor.camera{pos, look}, for proof pictures of a spot): the target is `at`, so a
    // wheel step after it zooms toward that spot. Pitch stops short of straight up or down. Nothing happens when they are
    // the same point.
    void lookFrom(const glm::vec3& from, const glm::vec3& at);
    // How much farther back a "flat" view (a long lens: fovDegrees narrowed to flatDegrees) stands so what it looks at
    // fills the picture as before: focus * (tan(fov/2) / tan(flat/2) - 1). Near orthographic for small flatDegrees.
    static float flatBack(float focus, float fovDegrees, float flatDegrees);
    // Writes position, target (focus ahead) and up; leaves field of view and planes as they are.
    void applyTo(Camera& c) const;
};

// What a click in the scene picks: the box the ray enters first. A box the
// ray starts inside (a floor under the camera, a room it is in) only counts
// when nothing else is hit, and then the smallest such box wins. -1: none.
int pickNearest(const Ray& ray, const std::vector<std::pair<glm::vec3, glm::vec3>>& boxes);

// The sun's handle: a frame at `at` whose -z axis is the way the light
// travels, and back from such a frame to the mood's angles (degrees: from,
// as azimuthOf; height above the horizon).
glm::mat4 directionFrame(const glm::vec3& travels, const glm::vec3& at);
glm::vec2 sunAnglesOf(const glm::mat4& frame);
// The sun's ray grabbed by its far end, the sun's side (G932: only the rings turned it): the way the light travels when
// that end follows a mouse ray (`rayOrigin`, normalized `rayDir`), kept `reach` metres from `at`: where the ray meets
// that sphere nearest the camera, or, when it passes by, towards the ray's closest point. `rayDir` when it can't tell.
glm::vec3 sunTravelsFromGrab(const glm::vec3& rayOrigin, const glm::vec3& rayDir, const glm::vec3& at, float reach);
// A turn made with the gizmo's screen ring (or its free ball) about an axis within `degrees` of a world axis, made about
// that world axis exactly (G901-a: the Flat top view looks about a degree off straight down, so a 90 degree screen turn
// saved pitch -1 and roll 1). `before` and `after` are the frames of one drag step; a turn about one of `before`'s own axes
// (one of its rings) is kept as it is, and so are place and scale.
glm::mat4 squareScreenTurn(const glm::mat4& before, const glm::mat4& after, float degrees);

// A picked spot's cone in the scene view (G837 step 3): its rim, and two knobs to drag, one at the end of its axis (which
// way it points) and one on its rim (how wide). How far down the axis they stand: its range, kept between 1 and 8 m so a
// long lamp's handles stay in view; 3 m when it reaches everywhere (range 0).
float spotHandleLength(float range);
// The way a spot points when the end of its axis, `length` metres from `at`, follows the mouse ray (as the sun's knob,
// the other way round: the light goes towards the knob).
glm::vec3 spotAimFromGrab(const glm::vec3& rayOrigin, const glm::vec3& rayDir, const glm::vec3& at, float length);
// The cone grabbed by its rim: its half angle in degrees from `axis` (unit), from where the mouse ray meets the cone's
// side. Seen from the side, the ray meets the plane through the axis that faces the camera, and the angle is that point's
// from the axis at `at`; seen along the axis (within about 45 degrees), the ray meets the plane across the axis
// `length` metres down it, and the angle is the rim's through that point. Kept between 0.5 and kSpotMaxDegrees.
float spotOuterFromGrab(const glm::vec3& rayOrigin, const glm::vec3& rayDir, const glm::vec3& at, const glm::vec3& axis, float length);
// `steps` + 1 points round a spot's rim (the first and last the same): the circle `length` metres down `axis` (unit)
// from `at`, `degrees` from the axis.
std::vector<glm::vec3> spotRim(const glm::vec3& at, const glm::vec3& axis, float length, float degrees, int steps);

// A world line on the screen: clipped at the near plane, then to pixels in
// `rect` (top-left origin). `viewProj` is what the engine renders with
// (Vulkan's flipped Y). False when the whole line is behind the camera.
bool projectSegment(const glm::mat4& viewProj, const glm::vec4& rect, const glm::vec3& a, const glm::vec3& b, glm::vec2& outA, glm::vec2& outB);
// The same for a point: false when it is behind the camera.
bool projectPoint(const glm::mat4& viewProj, const glm::vec4& rect, const glm::vec3& p, glm::vec2& out);

// How strongly a marker (a light's bulb, an effect, a sound) shows at
// `metres` from the camera: 1 up to kMarkerNear, fading to 0 at
// kMarkerFar, so a town's hundred lamps don't bury the view (task 158). A
// picked one always shows. Clicks reach only markers that show.
inline constexpr float kMarkerNear = 25.0f, kMarkerFar = 45.0f;
// How strongly a marker shows at a distance.
inline float markerFade(float metres) {
    if (metres <= kMarkerNear) return 1.0f;
    if (metres >= kMarkerFar) return 0.0f;
    return 1.0f - (metres - kMarkerNear) / (kMarkerFar - kMarkerNear);
}
// The 12 edges of a box, as corner index pairs into the 8 corners (x, y, z bits of the index pick hi over lo).
const int (&boxEdges())[12][2];
glm::vec3 boxCorner(const glm::vec3& lo, const glm::vec3& hi, int index);

// The grid's spacing for a camera this high above it: 1 m near the ground,
// 10 m from 50 m up, 100 m from 500 m (so the lines never crowd together).
float gridStep(float heightAbove);

constexpr int kViewCubePlaces = 8; // the corners and the edge middles viewCubeCorner tries
// G704: the corner of the scene view the view cube goes in, so it covers none of the game's own HUD. `rect` is the
// view (x, y, width, height), `size` what the cube takes with its buttons, `hud` the boxes the game draws (x, y,
// width, height, the same space). Corners: 0 top right, 1 top left, 2 bottom right, 3 bottom left, `margin` in from
// the edges; then the middles of the edges, 4 left, 5 bottom, 6 right, 7 top (G704 on f6489df32: character_creator's
// HUD took all four corners and the cube was never drawn, with the left and bottom middles clear). `keep` is tried
// first so the cube doesn't hop while its place stays clear. -1: every place covers HUD.
int viewCubeCorner(const glm::vec4& rect, const glm::vec2& size, float margin, const std::vector<glm::vec4>& hud, int keep = 0);
// The box (x, y, width, height) the cube takes in that place (a corner 0-3 or an edge middle 4-7).
glm::vec4 viewCubeBox(const glm::vec4& rect, const glm::vec2& size, float margin, int corner);

} // namespace khy::editor
