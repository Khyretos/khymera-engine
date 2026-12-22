// The editor's scene view math (khy/EditorView.h) and its inspector
// properties (khy/EditorProps.h): plain logic, no window.
#include "khy/EditorProps.h"
#include "khy/EditorView.h"
#include "khy/Mood.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace khy;
using namespace khy::editor;

namespace {

void expectNear(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) {
    EXPECT_NEAR(a.x, b.x, eps);
    EXPECT_NEAR(a.y, b.y, eps);
    EXPECT_NEAR(a.z, b.z, eps);
}

} // namespace

TEST(EditorView, MarkersFadeOutBetweenNearAndFar) {
    EXPECT_FLOAT_EQ(markerFade(0.0f), 1.0f);
    EXPECT_FLOAT_EQ(markerFade(kMarkerNear), 1.0f);
    EXPECT_FLOAT_EQ(markerFade((kMarkerNear + kMarkerFar) * 0.5f), 0.5f);
    EXPECT_FLOAT_EQ(markerFade(kMarkerFar), 0.0f);
    EXPECT_FLOAT_EQ(markerFade(1000.0f), 0.0f);
    float last = 1.0f; // never brighter further away
    for (int mStep = 0; float(mStep) * 0.5f < 60.0f; ++mStep) {
        const float m = float(mStep) * 0.5f;
        EXPECT_LE(markerFade(m), last);
        last = markerFade(m);
    }
}

TEST(EditorView, FlyCameraStartsWhereTheCameraLooks) {
    Camera c;
    c.position = { 1.0f, 2.0f, 3.0f };
    c.target = { 1.0f, 2.0f, -7.0f }; // straight north, 10 m away
    FlyCamera f = FlyCamera::from(c);
    expectNear(f.forward(), { 0.0f, 0.0f, -1.0f });
    expectNear(f.right(), { 1.0f, 0.0f, 0.0f });
    EXPECT_NEAR(f.focus, 10.0f, 1e-4f);
    Camera out;
    f.applyTo(out);
    expectNear(out.position, c.position);
    expectNear(out.target, c.target);

    // Looking east, and down a little.
    c.target = c.position + glm::normalize(glm::vec3(1.0f, -0.5f, 0.0f));
    f = FlyCamera::from(c);
    expectNear(f.forward(), glm::normalize(glm::vec3(1.0f, -0.5f, 0.0f)));
}

TEST(EditorView, FlyCameraLooksMovesAndNeverFlipsOver) {
    FlyCamera f;
    f.look(1000.0f, 0.0f, glm::radians(90.0f) / 1000.0f); // a quarter turn right: now east
    expectNear(f.forward(), { 1.0f, 0.0f, 0.0f });
    f.look(0.0f, -1e6f); // the mouse far up: stops just short of straight up
    EXPECT_LT(f.pitch, glm::radians(89.5f));
    EXPECT_GT(f.forward().y, 0.99f);
    f.look(0.0f, 2e6f);
    EXPECT_LT(f.forward().y, -0.99f);

    FlyCamera g;
    g.speed = 2.0f;
    g.move({ 0.0f, 0.0f, 1.0f }, 0.25f); // forward (north) a quarter second at 2 m/s
    expectNear(g.position, { 0.0f, 0.0f, -0.5f });
    g.move({ 1.0f, 1.0f, 0.0f }, 0.25f, 2.0f); // right and up, boosted
    expectNear(g.position, { 1.0f, 1.0f, -0.5f });
    g.move({ 0.0f, 0.0f, 1.0f }, 10.0f); // a long hitch moves at most a quarter second's worth
    expectNear(g.position, { 1.0f, 1.0f, -1.0f });
    g.move({ 5.0f, 0.0f, 0.0f }, 0.25f); // input past 1 counts as 1
    expectNear(g.position, { 1.5f, 1.0f, -1.0f });
}

TEST(EditorView, FlyCameraSpeedDollyAndPan) {
    FlyCamera f;
    f.changeSpeed(1.0f);
    EXPECT_NEAR(f.speed, 7.2f, 1e-4f);
    f.changeSpeed(-1000.0f);
    EXPECT_FLOAT_EQ(f.speed, FlyCamera::kMinSpeed);
    f.changeSpeed(1000.0f);
    EXPECT_FLOAT_EQ(f.speed, FlyCamera::kMaxSpeed);

    f.focus = 10.0f;
    f.dolly(1.0f); // forward 15% of the way to the target
    expectNear(f.position, { 0.0f, 0.0f, -1.5f });
    EXPECT_NEAR(f.focus, 8.5f, 1e-4f);
    f.pan(1.0f, 2.0f);
    expectNear(f.position, { 1.0f, 2.0f, -1.5f });
}

// G1018 (Kees 21 Dec: the editor's navigation set to taste): snappy stops at once, smooth eases up to speed and glides to
// a stop; a wheel notch goes zoomStep of the way, at once or over a few frames, never through the target; the mouse
// turns lookScale times as far; the view distance is the far plane, never short of what is looked at.
TEST(EditorView, CameraSettingsGlideZoomStepTurnAndViewDistance) {
    const float dt = 1.0f / 60.0f;
    FlyCamera snappy;
    snappy.speed = 6.0f;
    snappy.move({ 0.0f, 0.0f, 1.0f }, dt);
    EXPECT_NEAR(-snappy.position.z, 6.0f * dt, 1e-5f); // full speed on the first frame
    const glm::vec3 at = snappy.position;
    snappy.coast(dt);
    expectNear(snappy.position, at); // let go: it stands still

    FlyCamera smooth;
    smooth.speed = 6.0f;
    smooth.glide = 0.25f;
    smooth.move({ 0.0f, 0.0f, 1.0f }, dt);
    EXPECT_GT(-smooth.position.z, 0.0f);
    EXPECT_LT(-smooth.position.z, 6.0f * dt * 0.2f); // eases in
    for (int i = 0; i < 120; ++i) smooth.move({ 0.0f, 0.0f, 1.0f }, dt);
    EXPECT_NEAR(glm::length(smooth.velocity), 6.0f, 0.01f); // up to speed after 2 s (8 glides)
    const float held = -smooth.position.z;
    for (int i = 0; i < 120; ++i) smooth.coast(dt);
    const float coasted = -smooth.position.z - held;
    EXPECT_NEAR(coasted, 6.0f * 0.25f, 0.1f); // glides on about speed x glide metres
    EXPECT_LT(glm::length(smooth.velocity), 0.01f); // and stops

    // The wheel: 5% of the way a notch is precise, 30% is quick.
    FlyCamera fine, quick;
    fine.focus = quick.focus = 100.0f;
    fine.zoomStep = 0.05f;
    quick.zoomStep = 0.3f;
    fine.dolly(1.0f);
    quick.dolly(1.0f);
    EXPECT_NEAR(-fine.position.z, 5.0f, 1e-4f);
    EXPECT_NEAR(-quick.position.z, 30.0f, 1e-4f);
    // Smooth, the same notch goes the same way over a few frames.
    FlyCamera glider;
    glider.focus = 100.0f;
    glider.glide = 0.1f;
    glider.dolly(1.0f);
    EXPECT_FLOAT_EQ(glider.position.z, 0.0f);
    glider.finishZoom(dt);
    EXPECT_GT(-glider.position.z, 0.0f);
    EXPECT_LT(-glider.position.z, 15.0f);
    for (int i = 0; i < 120; ++i) glider.finishZoom(dt);
    EXPECT_NEAR(-glider.position.z, 15.0f, 0.01f);
    EXPECT_NEAR(glider.focus, 85.0f, 0.01f);
    EXPECT_FLOAT_EQ(glider.zoomLeft, 0.0f);
    // Many quick notches never take it through what it looks at.
    FlyCamera rush;
    rush.focus = 10.0f;
    rush.glide = 0.1f;
    for (int i = 0; i < 40; ++i) rush.dolly(1.0f);
    for (int i = 0; i < 200; ++i) rush.finishZoom(dt);
    EXPECT_GE(rush.focus, 0.5f);
    EXPECT_LE(-rush.position.z, 9.5f + 1e-3f);
    // A jump (framing) drops what was still gliding.
    FlyCamera jump;
    jump.glide = 0.25f;
    jump.move({ 1.0f, 0.0f, 0.0f }, dt);
    jump.dolly(3.0f);
    jump.frame(glm::vec3(-1.0f), glm::vec3(1.0f), 60.0f, 1.5f);
    EXPECT_FLOAT_EQ(glm::length(jump.velocity), 0.0f);
    EXPECT_FLOAT_EQ(jump.zoomLeft, 0.0f);

    // Turning: twice the turning speed, twice the turn.
    FlyCamera one, two;
    two.lookScale = 2.0f;
    one.look(100.0f, 0.0f);
    two.look(100.0f, 0.0f);
    EXPECT_NEAR(two.yaw, one.yaw * 2.0f, 1e-5f);

    // The view distance is the far plane; looking at something farther still draws it, within the limit.
    FlyCamera view;
    view.focus = 10.0f;
    EXPECT_FLOAT_EQ(view.farPlane(1000.0f), 1000.0f);
    EXPECT_FLOAT_EQ(view.farPlane(300.0f), 300.0f);
    EXPECT_FLOAT_EQ(view.farPlane(1.0f), 50.0f); // kMinViewDistance
    view.focus = 3000.0f;
    EXPECT_FLOAT_EQ(view.farPlane(1000.0f), 4500.0f);
    view.focus = FlyCamera::kMaxFocus;
    EXPECT_FLOAT_EQ(view.farPlane(1000.0f), FlyCamera::kMaxFocus * 1.5f);
    EXPECT_FLOAT_EQ(view.farPlane(1e9f), 40000.0f); // kMaxViewDistance
}

TEST(EditorView, FrameFitsTheBox) {
    FlyCamera f; // looking north
    f.frame({ -1.0f, -1.0f, -11.0f }, { 1.0f, 1.0f, -9.0f }, 60.0f, 16.0f / 9.0f);
    // Straight back from the centre, far enough that the box's sphere fits the 60 degree height.
    const float radius = std::sqrt(3.0f), want = radius / std::sin(glm::radians(30.0f)) * 1.15f;
    expectNear(f.position, { 0.0f, 0.0f, -10.0f + want });
    EXPECT_NEAR(f.focus, want, 1e-3f);
    // A tall view: the narrower width decides, so it goes farther back.
    FlyCamera tall;
    tall.frame({ -1.0f, -1.0f, -11.0f }, { 1.0f, 1.0f, -9.0f }, 60.0f, 0.5f);
    EXPECT_GT(tall.focus, f.focus);
}

TEST(EditorView, FrameTightFillsTheViewWithTheBox) {
    // A flat level 40 x 30 m seen from 50 degrees above: the sphere fit leaves it small, the tight one fills 80%.
    const glm::vec3 lo{ -20.0f, 0.0f, -15.0f }, hi{ 20.0f, 3.0f, 15.0f };
    FlyCamera loose, tight;
    loose.pitch = tight.pitch = glm::radians(-50.0f);
    loose.frame(lo, hi, 60.0f, 16.0f / 9.0f);
    tight.frameTight(lo, hi, 60.0f, 16.0f / 9.0f, 0.8f);
    EXPECT_LT(tight.focus, loose.focus * 0.9f);
    // Every corner in view, and one of them on the 80% line (no closer would fit).
    const float tanV = std::tan(glm::radians(30.0f)), tanH = tanV * 16.0f / 9.0f;
    const glm::vec3 fwd = tight.forward(), r = tight.right(), u = glm::cross(r, fwd);
    float most = 0.0f;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c = glm::vec3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z) - tight.position;
        const float z = glm::dot(c, fwd);
        ASSERT_GT(z, 0.0f);
        most = std::max({ most, std::fabs(glm::dot(c, r)) / (z * tanH), std::fabs(glm::dot(c, u)) / (z * tanV) });
    }
    EXPECT_NEAR(most, 0.8f, 0.01f);
}

TEST(EditorView, LookDownSeesTheWholeGroundPlan) {
    // A level 40 m wide (x) and 20 m deep (z), walls 4 m high, off the origin.
    const glm::vec3 lo{ 10.0f, 0.0f, -30.0f }, hi{ 50.0f, 4.0f, -10.0f };
    FlyCamera f;
    f.yaw = 1.0f;
    f.lookDown(lo, hi, 60.0f, 16.0f / 9.0f);
    EXPECT_NEAR(f.yaw, 0.0f, 1e-6f);    // north at the top of the picture
    EXPECT_LT(f.forward().y, -0.999f);  // straight down, as near as the pitch goes
    Camera c;
    f.applyTo(c);
    // It aims at the middle of the plan, from above the walls.
    EXPECT_NEAR(c.target.x, 30.0f, 1e-3f);
    EXPECT_NEAR(c.target.z, -20.0f, 1e-3f);
    EXPECT_NEAR(c.target.y, 0.0f, 1e-3f);
    EXPECT_GT(c.position.y, hi.y);
    // Every corner of the plan, at the top of the walls (the nearest it gets), is inside the view.
    const float halfV = glm::radians(30.0f), halfH = std::atan(std::tan(halfV) * 16.0f / 9.0f);
    for (float x : { lo.x, hi.x })
        for (float z : { lo.z, hi.z }) {
            const float down = c.position.y - hi.y;
            EXPECT_LE(std::fabs(x - c.position.x), down * std::tan(halfH) + 1e-3f);
            EXPECT_LE(std::fabs(z - c.position.z), down * std::tan(halfV) + 0.05f * down); // the 1 degree short of straight down
        }
    // A narrow view (a phone held upright) goes higher for the same plan.
    FlyCamera tall;
    tall.lookDown(lo, hi, 60.0f, 0.5f);
    EXPECT_GT(tall.focus, f.focus);
}

TEST(EditorView, LookAlongTurnsAboutTheTarget) {
    FlyCamera f;
    f.position = { 1.0f, 2.0f, 3.0f };
    f.yaw = 0.7f;
    f.pitch = -0.3f;
    f.focus = 4.0f;
    Camera before;
    f.applyTo(before);
    f.lookAlong({ -1.0f, 0.0f, 0.0f }); // the view from the right (+x)
    Camera c;
    f.applyTo(c);
    EXPECT_NEAR(glm::length(c.target - before.target), 0.0f, 1e-4f); // what it looked at stays in the middle
    EXPECT_NEAR(f.forward().x, -1.0f, 1e-5f);
    EXPECT_NEAR(c.position.x, before.target.x + 4.0f, 1e-4f);
    f.lookAlong({ 0.0f, -1.0f, 0.0f }); // top
    EXPECT_NEAR(f.yaw, 0.0f, 1e-6f);
    EXPECT_LT(f.forward().y, -0.999f);
    f.applyTo(c);
    EXPECT_NEAR(glm::length(c.target - before.target), 0.0f, 1e-4f);
    f.lookAlong({ 0.0f, 0.0f, 0.0f }); // no direction: nothing changes
    EXPECT_LT(f.forward().y, -0.999f);
    // A flat view: the same width at the target with a 6 degree lens.
    const float back = FlyCamera::flatBack(4.0f, 60.0f, 6.0f);
    EXPECT_NEAR((4.0f + back) * std::tan(glm::radians(3.0f)), 4.0f * std::tan(glm::radians(30.0f)), 1e-3f);
    EXPECT_EQ(FlyCamera::flatBack(4.0f, 6.0f, 60.0f), 0.0f); // never nearer
}

TEST(EditorView, PickTakesTheFirstBoxAndInsideOnesLast) {
    const Ray ray{ { 0.0f, 0.5f, 10.0f }, { 0.0f, 0.0f, -1.0f } };
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes = {
        { { -1.0f, 0.0f, -6.0f }, { 1.0f, 1.0f, -4.0f } }, // 14 m away
        { { -1.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 2.0f } },   // 8 m away: first
        { { 5.0f, 0.0f, 0.0f }, { 6.0f, 1.0f, 1.0f } },    // off to the side
    };
    EXPECT_EQ(pickNearest(ray, boxes), 1);
    // A floor the camera stands in counts only when nothing else is hit.
    boxes.push_back({ { -100.0f, -1.0f, -100.0f }, { 100.0f, 1.0f, 100.0f } });
    EXPECT_EQ(pickNearest(ray, boxes), 1);
    const Ray away{ { 0.0f, 0.5f, 10.0f }, { 0.0f, 0.0f, 1.0f } };
    EXPECT_EQ(pickNearest(away, boxes), 3);
    // Of two boxes around the camera, the smaller (the room, not the house).
    boxes.push_back({ { -2.0f, -1.0f, 8.0f }, { 2.0f, 2.0f, 12.0f } });
    EXPECT_EQ(pickNearest(away, boxes), 4);
    EXPECT_EQ(pickNearest(away, {}), -1);
}

TEST(EditorView, SunHandleRoundTripsTheMoodAngles) {
    for (const auto& [az, el] : { std::pair{ 130.0f, 50.0f }, std::pair{ 0.0f, 10.0f }, std::pair{ 270.0f, 80.0f }, std::pair{ 45.0f, 1.0f } }) {
        const glm::vec3 travels = -sunDirectionFrom(az, el);
        const glm::mat4 m = directionFrame(travels, { 3.0f, 4.0f, 5.0f });
        expectNear(-glm::vec3(m[2]), travels);
        expectNear(glm::vec3(m[3]), { 3.0f, 4.0f, 5.0f });
        // An orthonormal frame, so the rings turn it without skewing.
        EXPECT_NEAR(glm::dot(glm::vec3(m[0]), glm::vec3(m[1])), 0.0f, 1e-5f);
        EXPECT_NEAR(glm::length(glm::vec3(m[0])), 1.0f, 1e-5f);
        const glm::vec2 a = sunAnglesOf(m);
        EXPECT_NEAR(a.x, az, 1e-2f);
        EXPECT_NEAR(a.y, el, 1e-2f);
    }
    // Straight down still makes a frame.
    const glm::mat4 down = directionFrame({ 0.0f, -1.0f, 0.0f }, glm::vec3(0.0f));
    EXPECT_NEAR(sunAnglesOf(down).y, 90.0f, 1e-3f);
}

TEST(EditorView, LinesAreClippedAtTheCamera) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 vp = engineProjection(90.0f, 1.0f, 0.1f, 100.0f) * view;
    const glm::vec4 rect(100.0f, 50.0f, 200.0f, 200.0f);
    glm::vec2 p;
    ASSERT_TRUE(projectPoint(vp, rect, { 0.0f, 0.0f, -5.0f }, p));
    EXPECT_NEAR(p.x, 200.0f, 1e-3f); // the middle of the rect
    EXPECT_NEAR(p.y, 150.0f, 1e-3f);
    ASSERT_TRUE(projectPoint(vp, rect, { 0.0f, 5.0f, -5.0f }, p)); // up is up on the screen (smaller y)
    EXPECT_NEAR(p.y, 50.0f, 1e-2f);
    EXPECT_FALSE(projectPoint(vp, rect, { 0.0f, 0.0f, 5.0f }, p)); // behind

    glm::vec2 a, b;
    EXPECT_FALSE(projectSegment(vp, rect, { 0.0f, 0.0f, 5.0f }, { 1.0f, 0.0f, 3.0f }, a, b));
    // Half behind: the visible half still draws, ending far out toward the edge.
    ASSERT_TRUE(projectSegment(vp, rect, { 0.0f, -1.0f, -5.0f }, { 0.0f, -1.0f, 5.0f }, a, b));
    EXPECT_NEAR(a.y, 170.0f, 1e-2f);
    EXPECT_TRUE(std::isfinite(b.y));
    EXPECT_GT(b.y, 250.0f);
}

TEST(EditorView, BoxEdgesAndGridSteps) {
    int uses[8] = {};
    for (const auto& e : boxEdges()) {
        ++uses[e[0]];
        ++uses[e[1]];
        // Each edge joins corners one axis apart.
        const int d = e[0] ^ e[1];
        EXPECT_TRUE(d == 1 || d == 2 || d == 4);
    }
    for (int u : uses) EXPECT_EQ(u, 3);
    expectNear(boxCorner({ 0.0f, 1.0f, 2.0f }, { 3.0f, 4.0f, 5.0f }, 5), { 3.0f, 1.0f, 5.0f });
    EXPECT_FLOAT_EQ(gridStep(1.7f), 1.0f);
    EXPECT_FLOAT_EQ(gridStep(-60.0f), 10.0f);
    EXPECT_FLOAT_EQ(gridStep(700.0f), 100.0f);
    EXPECT_FLOAT_EQ(gridStep(NAN), 1.0f);
}

// ---------------------------------------------------------------- the inspector's properties

TEST(EditorProps, ValuesCompareFormatAndClamp) {
    EXPECT_TRUE(sameValue(PropValue(1.0f), PropValue(1.00001f)));
    EXPECT_FALSE(sameValue(PropValue(1.0f), PropValue(1.1f)));
    EXPECT_FALSE(sameValue(PropValue(1.0f), PropValue(1))); // different kinds
    EXPECT_TRUE(sameValue(PropValue(glm::vec3(1.0f)), PropValue(glm::vec3(1.0f, 1.00001f, 1.0f))));
    EXPECT_TRUE(sameValue(PropValue(std::string("a")), PropValue(std::string("a"))));

    Prop metres;
    metres.unit = "m";
    EXPECT_EQ(formatValue(metres, PropValue(2.4f)), "2.40 m");
    EXPECT_EQ(formatValue(metres, PropValue(0.005f)), "0.0050 m");
    EXPECT_EQ(formatValue(metres, PropValue(250.0f)), "250.0 m");
    Prop angle;
    angle.kind = PropKind::Angle;
    EXPECT_EQ(formatValue(angle, PropValue(45.0f)), "45.00 deg");
    Prop choice;
    choice.kind = PropKind::Choice;
    choice.choices = { "ACES", "AgX" };
    EXPECT_EQ(formatValue(choice, PropValue(1)), "AgX");
    EXPECT_EQ(formatValue(choice, PropValue(7)), "7");
    EXPECT_EQ(formatValue(Prop{}, PropValue(true)), "on");
    EXPECT_EQ(formatValue(Prop{}, PropValue(glm::vec3(1.0f, 0.5f, 0.25f))), "1.00, 0.50, 0.25");

    Prop ranged;
    ranged.min = 0.0f;
    ranged.max = 10.0f;
    EXPECT_FLOAT_EQ(std::get<float>(clampValue(ranged, PropValue(12.0f))), 10.0f);
    EXPECT_FLOAT_EQ(std::get<float>(clampValue(ranged, PropValue(NAN))), 0.0f);
    EXPECT_EQ(std::get<int>(clampValue(choice, PropValue(9))), 1);
    Prop dir;
    dir.kind = PropKind::Direction;
    expectNear(std::get<glm::vec3>(clampValue(dir, PropValue(glm::vec3(0.0f, 0.0f, 3.0f)))), { 0.0f, 0.0f, 1.0f });
    expectNear(std::get<glm::vec3>(clampValue(dir, PropValue(glm::vec3(0.0f)))), { 0.0f, -1.0f, 0.0f });
    Prop colour;
    colour.kind = PropKind::Colour;
    expectNear(std::get<glm::vec3>(clampValue(colour, PropValue(glm::vec3(-1.0f, 0.5f, 2.0f)))), { 0.0f, 0.5f, 1.0f });
    Prop hdr;
    hdr.kind = PropKind::ColourHdr;
    hdr.max = 4.0f;
    expectNear(std::get<glm::vec3>(clampValue(hdr, PropValue(glm::vec3(-1.0f, 3.0f, 9.0f)))), { 0.0f, 3.0f, 4.0f });
}

TEST(EditorProps, SectionsKeepOrderAndApplyClampsThroughTheSetter) {
    std::vector<Prop> props(4);
    props[0].section = "Sun";
    props[1].section = "Fog";
    props[2].section = "Sun";
    props[3].section = "Look";
    const auto s = sections(props);
    ASSERT_EQ(s.size(), 3u);
    EXPECT_EQ(s[0].first, "Sun");
    EXPECT_EQ(s[0].second, (std::vector<size_t>{ 0, 2 }));
    EXPECT_EQ(s[1].first, "Fog");
    EXPECT_EQ(s[2].first, "Look");

    float stored = 0.0f;
    Prop p;
    p.min = 0.0f;
    p.max = 1.0f;
    p.get = [&] { return PropValue(stored); };
    EXPECT_FALSE(p.editable());
    EXPECT_FALSE(editor::apply(p, PropValue(0.5f))); // read only
    p.set = [&](const PropValue& v) { stored = std::get<float>(v); };
    EXPECT_TRUE(p.editable());
    EXPECT_TRUE(editor::apply(p, PropValue(3.0f)));
    EXPECT_FLOAT_EQ(stored, 1.0f);
}

TEST(EditorView, TheViewCubeGoesToACornerTheGamesHudLeavesClear) {
    using khy::editor::viewCubeBox;
    using khy::editor::viewCubeCorner;
    const glm::vec4 view(100.0f, 50.0f, 1000.0f, 600.0f); // x, y, width, height
    const glm::vec2 cube(110.0f, 150.0f);
    // Nothing of the game's: top right, as before.
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, {}), 0);
    const glm::vec4 topRight = viewCubeBox(view, cube, 8.0f, 0);
    EXPECT_FLOAT_EQ(topRight.x, 100.0f + 1000.0f - 8.0f - 110.0f);
    EXPECT_FLOAT_EQ(topRight.y, 58.0f);
    // rollback_fight on 49e3e11e1: the bot's health bar runs into the top right corner -> the cube leaves it.
    const std::vector<glm::vec4> botBar = { { 700.0f, 70.0f, 390.0f, 40.0f } };
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, botBar), 1);
    // duel: a card in each top corner -> bottom right.
    const std::vector<glm::vec4> cards = { { 120.0f, 60.0f, 400.0f, 100.0f }, { 680.0f, 60.0f, 400.0f, 100.0f } };
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, cards), 2);
    const glm::vec4 bottomRight = viewCubeBox(view, cube, 8.0f, 2);
    EXPECT_FLOAT_EQ(bottomRight.y + bottomRight.w, 50.0f + 600.0f - 8.0f);
    // A corner it is in stays while it is clear, even when an earlier one clears up.
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, {}, 3), 3);
    // HUD in every corner and along the top and bottom: the left edge's middle (G704 on f6489df32, character_creator:
    // no cube at all while the left and bottom middles were clear).
    const std::vector<glm::vec4> everyCorner = { { 100.0f, 50.0f, 1000.0f, 170.0f }, { 100.0f, 480.0f, 1000.0f, 170.0f } };
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, everyCorner), 4);
    const glm::vec4 leftMiddle = viewCubeBox(view, cube, 8.0f, 4);
    EXPECT_FLOAT_EQ(leftMiddle.x, 108.0f);
    EXPECT_FLOAT_EQ(leftMiddle.y, 50.0f + (600.0f - 150.0f) * 0.5f);
    // character_creator's shape: buttons top left and bottom left, the panel down the right: the bottom edge's middle.
    const std::vector<glm::vec4> creator = { { 100.0f, 50.0f, 300.0f, 300.0f }, { 100.0f, 400.0f, 300.0f, 250.0f }, { 800.0f, 50.0f, 300.0f, 600.0f } };
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, creator), 5);
    // HUD everywhere: none.
    const std::vector<glm::vec4> everywhere = { { 100.0f, 50.0f, 1000.0f, 600.0f } };
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, everywhere), -1);
    // Touching edges is not covering: a bar that ends where the cube starts leaves it be.
    const std::vector<glm::vec4> beside = { { 100.0f, 50.0f, topRight.x - 100.0f, 200.0f } };
    EXPECT_EQ(viewCubeCorner(view, cube, 8.0f, beside), 0);
}

// G901-a: a 90 degree turn on the screen ring in the Flat top view (about a degree off straight down) saved pitch -1 and
// roll 1. A turn about an axis that close to up is made about up exactly; the rings' own turns are kept.
TEST(EditorView, AScreenRingTurnNearlyAboutUpIsAboutUpExactly) {
    const glm::mat4 before = glm::translate(glm::mat4(1.0f), glm::vec3(2.0f, 0.5f, -3.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(2.0f));
    const glm::vec3 nearlyUp = glm::normalize(glm::vec3(0.017f, 1.0f, 0.017f));
    const glm::mat4 after = before * glm::mat4_cast(glm::angleAxis(glm::radians(90.0f), nearlyUp));
    const glm::mat4 got = squareScreenTurn(before, after, 2.5f);
    const glm::mat4 want = before * glm::mat4_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(got[c][r], want[c][r], 1e-4f) << c << "," << r;
    // A ring of a piece already tilted 10 degrees: its own up, kept as it is.
    const glm::mat4 tilted = glm::mat4_cast(glm::angleAxis(glm::radians(10.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
    const glm::mat4 ring = tilted * glm::mat4_cast(glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::mat4 kept = squareScreenTurn(tilted, ring, 2.5f);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(kept[c][r], ring[c][r], 1e-5f);
    // A screen turn far from every world axis (a view at an angle): kept too.
    const glm::mat4 slanted = glm::mat4_cast(glm::angleAxis(glm::radians(40.0f), glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f))));
    const glm::mat4 same = squareScreenTurn(glm::mat4(1.0f), slanted, 2.5f);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(same[c][r], slanted[c][r], 1e-5f);
}

// G932: the sun's ray grabbed by its sun end and dragged aims the sun: the light travels from where the end is put,
// through the handle's middle.
TEST(EditorView, DraggingTheSunRaysEndAimsTheSun) {
    const glm::vec3 at(0.0f, 0.0f, -10.0f);
    // A mouse ray straight at the middle: the end lands on the sphere's front, so the light travels away from the camera.
    glm::vec3 t = sunTravelsFromGrab(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), at, 1.5f);
    EXPECT_NEAR(t.z, -1.0f, 1e-4f);
    // A ray passing over the top: the end goes up, so the light comes down.
    t = sunTravelsFromGrab(glm::vec3(0.0f), glm::normalize(glm::vec3(0.0f, 5.0f, -10.0f)), at, 1.5f);
    EXPECT_LT(t.y, -0.8f); // end at (0, 1.34, -9.33): travels (0, -0.89, -0.45)
    // A ray through the sphere just above the middle: the sun's end is above and in front, the light goes down and away.
    t = sunTravelsFromGrab(glm::vec3(0.0f), glm::normalize(glm::vec3(0.0f, 1.0f, -10.0f)), at, 1.5f);
    EXPECT_LT(t.y, 0.0f);
    EXPECT_LT(t.z, 0.0f);
    EXPECT_NEAR(glm::length(t), 1.0f, 1e-4f);
}

// G837 step 3: a picked spot's cone has two knobs in the scene view, one at the end of its axis (aim), one on its rim (width).
TEST(EditorView, DraggingASpotsKnobsAimsItAndSetsItsCone) {
    // The handles stand the lamp's range down its axis, kept between 1 and 8 m; 3 m for a lamp that reaches everywhere.
    EXPECT_FLOAT_EQ(spotHandleLength(0.0f), 3.0f);
    EXPECT_FLOAT_EQ(spotHandleLength(0.2f), 1.0f);
    EXPECT_FLOAT_EQ(spotHandleLength(5.0f), 5.0f);
    EXPECT_FLOAT_EQ(spotHandleLength(40.0f), 8.0f);

    // Aim: the light goes towards the knob, the other way round from the sun's.
    const glm::vec3 lamp(0.0f, 0.0f, -10.0f);
    glm::vec3 aim = spotAimFromGrab(glm::vec3(0.0f), glm::normalize(glm::vec3(0.0f, -1.0f, -10.0f)), lamp, 1.5f);
    EXPECT_LT(aim.y, 0.0f) << "the knob grabbed below the middle on the near side: the spot points down, towards the camera";
    EXPECT_GT(aim.z, 0.0f);
    EXPECT_NEAR(glm::length(aim), 1.0f, 1e-4f);
    EXPECT_NEAR(glm::dot(aim, -sunTravelsFromGrab(glm::vec3(0.0f), glm::normalize(glm::vec3(0.0f, -1.0f, -10.0f)), lamp, 1.5f)), 1.0f, 1e-5f);

    // Width, seen from the side: a spot at the origin pointing down, the mouse 2 m out and 2 m down: 45 degrees.
    const glm::vec3 at(0.0f), down(0.0f, -1.0f, 0.0f);
    EXPECT_NEAR(spotOuterFromGrab(glm::vec3(2.0f, -2.0f, 10.0f), glm::vec3(0.0f, 0.0f, -1.0f), at, down, 2.0f), 45.0f, 1e-3f);
    // ... on the axis: as narrow as a spot goes; above the lamp (behind it): as wide as a spot goes.
    EXPECT_FLOAT_EQ(spotOuterFromGrab(glm::vec3(0.0f, -2.0f, 10.0f), glm::vec3(0.0f, 0.0f, -1.0f), at, down, 2.0f), 0.5f);
    EXPECT_FLOAT_EQ(spotOuterFromGrab(glm::vec3(2.0f, 3.0f, 10.0f), glm::vec3(0.0f, 0.0f, -1.0f), at, down, 2.0f), kSpotMaxDegrees);
    // Seen from straight above: the plane across the axis at the rim, 1 m out at 2 m down: atan(1/2).
    EXPECT_NEAR(spotOuterFromGrab(glm::vec3(1.0f, 10.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), at, down, 2.0f), 26.565f, 1e-2f);

    // The rim it draws: a closed circle len down the axis, len * tan(cone) round it.
    const std::vector<glm::vec3> rim = spotRim(at, down, 2.0f, 45.0f, 16);
    ASSERT_EQ(rim.size(), 17u);
    EXPECT_NEAR(glm::length(rim.front() - rim.back()), 0.0f, 1e-5f);
    for (const glm::vec3& p : rim) {
        EXPECT_NEAR(p.y, -2.0f, 1e-5f);
        EXPECT_NEAR(glm::length(glm::vec2(p.x, p.z)), 2.0f, 1e-4f);
        // and the width knob put back on it reads the same cone
        const glm::vec3 eye = p + glm::normalize(glm::vec3(-p.z, 0.0f, p.x)) * 10.0f; // from the side, square to the rim
        EXPECT_NEAR(spotOuterFromGrab(eye, glm::normalize(p - eye), at, down, 2.0f), 45.0f, 0.05f);
    }
}

// BUILD 19 Dec (proof 47-C3): a terrain cut hole could not be framed for its picture. editor.camera{pos, look} stands the
// camera at pos looking at the spot, and the spot is its target.
TEST(EditorView, TheCameraLooksFromAPointAtAnother) {
    FlyCamera f;
    f.lookFrom(glm::vec3(10.0f, 20.0f, 10.0f), glm::vec3(0.0f, 0.0f, 0.0f));
    EXPECT_EQ(f.position, glm::vec3(10.0f, 20.0f, 10.0f));
    const glm::vec3 want = glm::normalize(glm::vec3(-10.0f, -20.0f, -10.0f));
    EXPECT_NEAR(glm::dot(f.forward(), want), 1.0f, 1e-4f);
    const glm::vec3 target = f.position + f.forward() * f.focus;
    EXPECT_NEAR(glm::length(target), 0.0f, 1e-3f) << "what it looks at is the spot itself";
    // straight down: as near as the pitch goes, north at the top
    f.lookFrom(glm::vec3(0.0f, 30.0f, 0.0f), glm::vec3(0.0f, 0.0f, 0.0f));
    EXPECT_FLOAT_EQ(f.yaw, 0.0f);
    EXPECT_LT(f.forward().y, -0.99f);
    // the same point: nothing changes
    const FlyCamera before = f;
    f.lookFrom(glm::vec3(1.0f), glm::vec3(1.0f));
    EXPECT_EQ(f.position, before.position);
}
