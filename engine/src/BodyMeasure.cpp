#include "khy/BodyMeasure.h"
#include "khy/Steps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string_view>

namespace khy {

namespace {

constexpr float kBand = 0.010f; // half the thickness of a level, metres
constexpr float kStep = 0.005f; // how far apart the levels are scanned

// The convex hull's perimeter and x extent of the points' (x, z).
struct Ring {
    float perimeter = 0.0f, width = 0.0f;
    int count = 0;
};

float cross(const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

Ring hullOf(std::vector<glm::vec2>& pts) {
    Ring r;
    r.count = static_cast<int>(pts.size());
    if (pts.size() < 3) return r;
    std::sort(pts.begin(), pts.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    r.width = pts.back().x - pts.front().x;
    std::vector<glm::vec2> hull(pts.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0.0f) --k;
        hull[k++] = pts[i];
    }
    for (size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i - 1]) <= 0.0f) --k;
        hull[k++] = pts[i - 1];
    }
    hull.resize(k - 1);
    for (size_t i = 0; i < hull.size(); ++i) r.perimeter += glm::length(hull[(i + 1) % hull.size()] - hull[i]);
    return r;
}

Ring ringAt(const std::vector<glm::vec3>& skin, const std::vector<uint8_t>& isArm, float y) {
    std::vector<glm::vec2> pts;
    for (size_t i = 0; i < skin.size(); ++i)
        if (std::abs(skin[i].y - y) <= kBand && !isArm[i]) pts.emplace_back(skin[i].x, skin[i].z);
    return hullOf(pts);
}

// The level in [y0, y1] with the largest (or smallest) perimeter.
Ring scan(const std::vector<glm::vec3>& skin, const std::vector<uint8_t>& isArm, float y0, float y1, bool widest) {
    std::vector<Ring> rings;
    for (const float y : khy::steps<float>(y0, y1, kStep)) {
        const Ring r = ringAt(skin, isArm, y);
        if (r.count >= 3 && r.perimeter > 0.0f) rings.push_back(r);
    }
    if (rings.empty()) return {};
    // A level with far fewer points than its neighbours (a gap in a coarse
    // mesh) has a hull too small to be a body: leave it out.
    std::vector<int> counts;
    counts.reserve(rings.size());
    for (const Ring& r : rings) counts.push_back(r.count);
    std::sort(counts.begin(), counts.end());
    const int floor = counts[counts.size() / 2] * 6 / 10;
    Ring best;
    bool have = false;
    for (const Ring& r : rings) {
        if (r.count < floor) continue;
        if (!have || (widest ? r.perimeter > best.perimeter : r.perimeter < best.perimeter)) {
            best = r;
            have = true;
        }
    }
    return best;
}

} // namespace

std::string describe(const BodyMeasure& m) {
    if (!m.valid) return "no body";
    char buf[320];
    std::snprintf(buf, sizeof buf,
                  "height %.2f m, %.1f heads, legs %.3f | bust %.0f waist %.0f hip %.0f cm | waist:hip %.3f waist:bust %.3f | "
                  "shoulder %.1f hip %.1f cm, hip:shoulder %.3f hip:bust %.3f",
                  double(m.height), double(m.headsTall), double(m.legToHeight), double(m.bustCirc * 100.0f), double(m.waistCirc * 100.0f), double(m.hipCirc * 100.0f),
                  double(m.waistToHip), double(m.waistToBust), double(m.shoulderWidth * 100.0f), double(m.hipWidth * 100.0f), double(m.hipToShoulder), double(m.hipToBust));
    return buf;
}

BodyMeasure measurePoints(const std::vector<glm::vec3>& skin, const std::vector<uint8_t>& isArm,
                          const BodyLandmarks& lm) {
    BodyMeasure out;
    if (skin.empty() || skin.size() != isArm.size()) return out;
    float minY = skin[0].y, maxY = skin[0].y;
    for (const glm::vec3& p : skin) {
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    const float h = maxY - minY;
    if (h < 0.3f) return out;
    out.height = h;

    // Hips: the widest level around the hip joints. Waist: the narrowest
    // level between the hips and the bust. Bust: the widest level over the
    // lower chest.
    const Ring hip = scan(skin, isArm, lm.hipJointY - 0.10f * h, lm.hipJointY + 0.02f * h, true);
    const Ring waist = scan(skin, isArm, lm.hipJointY + 0.03f * h, lm.hipJointY + 0.16f * h, false);
    const Ring bust = scan(skin, isArm, lm.shoulderY - 0.16f * h, lm.shoulderY - 0.05f * h, true);
    if (hip.count < 3 || waist.count < 3 || bust.count < 3) return out;
    out.hipCirc = hip.perimeter;
    out.hipWidth = hip.width;
    out.waistCirc = waist.perimeter;
    out.waistWidth = waist.width;
    out.bustCirc = bust.perimeter;
    out.bustWidth = bust.width;

    // Shoulders: how far the arms reach side to side around the joint.
    float lo = 1e9f, hi = -1e9f;
    for (size_t i = 0; i < skin.size(); ++i) {
        if (!isArm[i] || skin[i].y < lm.shoulderY - 0.03f * h || skin[i].y > lm.shoulderY + 0.04f * h) continue;
        lo = std::min(lo, skin[i].x);
        hi = std::max(hi, skin[i].x);
    }
    out.shoulderWidth = hi > lo ? hi - lo : lm.shoulderJointWidth;
    if (out.shoulderWidth <= 0.0f) return out;

    out.waistToHip = out.waistCirc / out.hipCirc;
    out.hipToShoulder = out.hipWidth / out.shoulderWidth;
    out.waistToBust = out.waistCirc / out.bustCirc;
    out.hipToBust = out.hipCirc / out.bustCirc;
    out.legToHeight = (lm.hipJointY - minY) / h;
    // Eyes sit at 46% of the head's height below the crown: a rough head
    // height, good for comparing bodies, not for anatomy.
    const float head = (maxY - lm.eyeY) / 0.46f;
    out.headsTall = head > 0.05f ? h / head : 0.0f;
    out.valid = true;
    return out;
}

BodyMeasurer::BodyMeasurer(const HumanPack& pack) {
    const int g = pack.findGroup("body");
    if (g < 0) return;
    const HumanGroup& group = pack.groups()[static_cast<size_t>(g)];
    std::vector<uint8_t> inSkin(pack.positions().size(), 0);
    for (uint32_t f = group.firstFace; f < group.firstFace + group.faceCount && f < pack.quads().size(); ++f)
        for (uint32_t v : pack.quads()[f].verts)
            if (v < inSkin.size()) inSkin[v] = 1;
    // Each vertex's strongest bone: an arm bone makes it an arm vertex.
    std::vector<float> best(pack.positions().size(), 0.0f);
    std::vector<uint8_t> arm(pack.positions().size(), 0);
    constexpr std::string_view armBones[] = { "clavicle", "shoulder", "upperarm", "lowerarm", "wrist", "metacarpal", "finger" };
    for (const auto& entry : pack.weights()) {
        const auto& bone = entry.first;
        const auto& w = entry.second;
        const bool isArmBone = std::any_of(std::begin(armBones), std::end(armBones),
                                           [&](std::string_view p) { return bone.compare(0, p.size(), p) == 0; });
        for (size_t i = 0; i < w.verts.size(); ++i) {
            const uint32_t v = w.verts[i];
            if (v < best.size() && w.weights[i] > best[v]) {
                best[v] = w.weights[i];
                arm[v] = isArmBone ? 1 : 0;
            }
        }
    }
    for (uint32_t v = 0; v < inSkin.size(); ++v)
        if (inSkin[v]) {
            m_skin.push_back(v);
            m_isArm.push_back(arm[v]);
        }
}

BodyMeasure BodyMeasurer::measure(const Human& human) const {
    if (m_skin.empty()) return {};
    const std::vector<glm::vec3> shaped = human.shapedPositions();
    std::vector<glm::vec3> skin;
    skin.reserve(m_skin.size());
    for (uint32_t v : m_skin)
        if (v < shaped.size()) skin.push_back(shaped[v]);
    if (skin.size() != m_skin.size()) return {};
    BodyLandmarks lm;
    const glm::vec3 hipL = human.jointPosition("upperleg01.L____head", shaped), hipR = human.jointPosition("upperleg01.R____head", shaped);
    const glm::vec3 armL = human.jointPosition("upperarm01.L____head", shaped), armR = human.jointPosition("upperarm01.R____head", shaped);
    const glm::vec3 eyeL = human.jointPosition("eye.L____head", shaped), eyeR = human.jointPosition("eye.R____head", shaped);
    lm.hipJointY = 0.5f * (hipL.y + hipR.y);
    lm.shoulderY = 0.5f * (armL.y + armR.y);
    lm.eyeY = 0.5f * (eyeL.y + eyeR.y);
    lm.shoulderJointWidth = std::abs(armL.x - armR.x);
    if (lm.hipJointY <= 0.0f || lm.shoulderY <= lm.hipJointY || lm.eyeY <= lm.shoulderY) return {};
    return measurePoints(skin, m_isArm, lm);
}

BodyMeasure measureBody(const Human& human) { return BodyMeasurer(human.pack()).measure(human); }

BodyFit fitProportions(Human& human, const BodyTargets& t) {
    const BodyMeasurer measurer(human.pack());
    BodyFit fit;
    auto measure = [&] {
        ++fit.measurements;
        return measurer.measure(human);
    };
    fit.before = measure();
    fit.after = fit.before;
    if (!fit.before.valid) return fit;

    // Moves `slider` from where it is towards `limit` as little as it takes
    // for `ok(measure)` to hold. Bisection: the slider is assumed to act
    // monotonically on the ratio. Returns whether it holds at the end.
    auto solve = [&](const char* slider, float limit, const std::function<bool(const BodyMeasure&)>& ok) {
        const float start = human.get(slider);
        if (ok(fit.after)) return true;
        human.set(slider, limit);
        BodyMeasure atLimit = measure();
        if (!ok(atLimit)) {
            fit.after = atLimit; // the best the slider can do
            return false;
        }
        float bad = start, good = limit; // `bad` fails, `good` holds
        BodyMeasure goodMeasure = atLimit;
        for (int i = 0; i < 7; ++i) {
            const float mid = 0.5f * (bad + good);
            human.set(slider, mid);
            const BodyMeasure m = measure();
            if (ok(m)) {
                good = mid;
                goodMeasure = m;
            } else {
                bad = mid;
            }
        }
        human.set(slider, good);
        fit.after = goodMeasure;
        return true;
    };

    static constexpr const char* kHips = "measure/measure-hips-circ-decr|incr";
    static constexpr const char* kButt = "buttocks/buttocks-volume-decr|incr";
    static constexpr const char* kWaist = "measure/measure-waist-circ-decr|incr";
    auto hipsOk = [&](const BodyMeasure& m) { return m.hipToShoulder <= t.hipToShoulderMax && m.hipToBust <= t.hipToBustMax; };
    if (!solve(kHips, -1.0f, hipsOk)) solve(kButt, -1.0f, hipsOk);
    if (fit.after.waistToHip > t.waistToHipMax)
        solve(kWaist, -1.0f, [&](const BodyMeasure& m) { return m.waistToHip <= t.waistToHipMax; });
    else if (fit.after.waistToHip < t.waistToHipMin)
        solve(kWaist, 1.0f, [&](const BodyMeasure& m) { return m.waistToHip >= t.waistToHipMin; });
    fit.met = fit.after.hipToShoulder <= t.hipToShoulderMax && fit.after.hipToBust <= t.hipToBustMax && fit.after.waistToHip <= t.waistToHipMax &&
              fit.after.waistToHip >= t.waistToHipMin;
    return fit;
}

} // namespace khy
