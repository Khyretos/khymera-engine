#include "kke/HandheldFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace kke {

bool pointBounds(const std::vector<glm::vec3>& points, glm::vec3& lo, glm::vec3& hi) {
    if (points.empty()) return false;
    lo = glm::vec3(std::numeric_limits<float>::max());
    hi = -lo;
    for (const glm::vec3& p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return true;
}

namespace {

constexpr int kSlices = 24;

// Per slice along an axis: the lowest and highest y, and the middle of the
// other level axis, of the points in it.
struct Slice {
    float lo = std::numeric_limits<float>::max(), hi = -std::numeric_limits<float>::max();
    float acrossLo = std::numeric_limits<float>::max(), acrossHi = -std::numeric_limits<float>::max();
    int count = 0;
    float height() const { return count ? hi - lo : 0.0f; }
};

} // namespace

GunFit fitGun(const std::vector<glm::vec3>& points) {
    GunFit fit;
    glm::vec3 lo, hi;
    if (!pointBounds(points, lo, hi)) return fit;
    const glm::vec3 ext = hi - lo;
    // The barrel lies along the longest level axis.
    const int along = ext.x >= ext.z ? 0 : 2, across = along == 0 ? 2 : 0;
    const float len = ext[along];
    if (len < 1e-4f) return fit;
    std::array<Slice, kSlices> s{};
    for (const glm::vec3& p : points) {
        const int i = std::clamp(static_cast<int>((p[along] - lo[along]) / len * kSlices), 0, kSlices - 1);
        Slice& c = s[static_cast<size_t>(i)];
        c.lo = std::min(c.lo, p.y);
        c.hi = std::max(c.hi, p.y);
        c.acrossLo = std::min(c.acrossLo, p[across]);
        c.acrossHi = std::max(c.acrossHi, p[across]);
        ++c.count;
    }
    // The barrel end: the lower of the two ends (its tallest slice in the outer 15%).
    const int endSlices = std::max(1, kSlices * 15 / 100);
    float tallLo = 0.0f, tallHi = 0.0f;
    for (int i = 0; i < endSlices; ++i) {
        tallLo = std::max(tallLo, s[static_cast<size_t>(i)].height());
        tallHi = std::max(tallHi, s[static_cast<size_t>(kSlices - 1 - i)].height());
    }
    const bool muzzleHigh = tallHi <= tallLo; // the muzzle at the + end of the axis
    auto sliceAt = [&](int fromMuzzle) -> const Slice& { return s[static_cast<size_t>(muzzleHigh ? kSlices - 1 - fromMuzzle : fromMuzzle)]; };
    // Along-axis position of the middle of slice `fromMuzzle` (0 = the muzzle's).
    auto alongAt = [&](float fromMuzzle) {
        const float t = (fromMuzzle + 0.5f) / kSlices;
        return muzzleHigh ? hi[along] - t * len : lo[along] + t * len;
    };
    glm::vec3 fwd(0.0f);
    fwd[along] = muzzleHigh ? 1.0f : -1.0f;
    fit.forward = fwd;
    fit.up = glm::vec3(0.0f, 1.0f, 0.0f);
    fit.right = glm::cross(fit.forward, fit.up);
    // The receiver's bottom: the median of the slices' lowest points (most
    // of a gun is barrel, receiver and stock; the grip and a magazine hang below).
    std::vector<float> bottoms;
    for (const Slice& c : s)
        if (c.count) bottoms.push_back(c.lo);
    std::nth_element(bottoms.begin(), bottoms.begin() + static_cast<std::ptrdiff_t>(bottoms.size() / 2), bottoms.end());
    const float receiverBottom = bottoms[bottoms.size() / 2];
    const Slice& m0 = sliceAt(0);
    const float boreY = m0.count ? (m0.lo + m0.hi) * 0.5f : (lo.y + hi.y) * 0.5f;
    const float middleAcross = (lo[across] + hi[across]) * 0.5f;
    fit.muzzle = glm::vec3(0.0f);
    fit.muzzle[along] = muzzleHigh ? hi[along] : lo[along];
    fit.muzzle.y = boreY;
    fit.muzzle[across] = m0.count ? (m0.acrossLo + m0.acrossHi) * 0.5f : middleAcross;
    // The pistol grip: the rearmost slice (past the first third from the
    // muzzle) hanging well below the receiver, at least a fifth of the
    // gun's height lower; its lowest stretch is the grip, in front of the
    // stock. A magazine hangs further forward, so the rearmost wins.
    const float drop = std::max(0.2f * ext.y, 0.01f);
    int gripSlice = -1;
    for (int i = kSlices - 1; i >= kSlices / 3; --i) {
        const Slice& c = sliceAt(i);
        if (c.count && c.lo < receiverBottom - drop) {
            gripSlice = i;
            break;
        }
    }
    // Walk forward while it still hangs down: the grip's middle, not its back edge.
    // (Slices with no vertices in them, along a long flat face, don't end it.)
    int gripFront = gripSlice;
    for (int k = gripSlice - 1; gripSlice >= 0 && k > kSlices / 3; --k) {
        const Slice& c = sliceAt(k);
        if (!c.count) continue;
        if (c.lo >= receiverBottom - drop) break;
        gripFront = k;
    }
    // On a long gun the stock often hangs down behind the grip too, as
    // one run to the butt: the grip is that run's front, up to where its
    // bottom rises again (the stock's underside behind the grip).
    if (gripSlice == kSlices - 1 && len > 0.45f && gripSlice - gripFront > 3) {
        float lowest = sliceAt(gripFront).lo;
        int k = gripFront + 1;
        for (; k <= gripSlice; ++k) {
            const Slice& c = sliceAt(k);
            if (c.count && c.lo > lowest + 0.01f) break;
            if (c.count) lowest = std::min(lowest, c.lo);
        }
        gripSlice = k <= gripSlice ? k - 1 : std::min(gripFront + 1, gripSlice);
    }
    if (gripSlice < 0) gripSlice = gripFront = std::min(kSlices - 1, kSlices * 2 / 3); // no grip found: two thirds back
    const float gripMid = (static_cast<float>(gripSlice) + static_cast<float>(gripFront)) * 0.5f;
    float gripLo = std::numeric_limits<float>::max();
    for (int i = gripFront; i <= gripSlice; ++i) gripLo = std::min(gripLo, sliceAt(i).lo);
    fit.grip = glm::vec3(0.0f);
    fit.grip[along] = alongAt(gripMid);
    fit.grip.y = gripLo + (receiverBottom - gripLo) * 0.55f;
    fit.grip[across] = middleAcross;
    fit.length = len;
    fit.height = ext.y;
    fit.longGun = len > 0.45f;
    // The support hand: under the handguard, a third of the way back from
    // the muzzle on a rifle; on a pistol it cups the grip hand.
    fit.foregrip = fit.grip;
    if (fit.longGun) {
        const float at = std::min(gripMid * 0.55f, static_cast<float>(kSlices) * 0.35f);
        fit.foregrip[along] = alongAt(at);
        // The nearest slice with points (an empty one has no bottom).
        int k = static_cast<int>(at);
        for (int d = 0; d < kSlices; ++d) {
            if (k + d < kSlices && sliceAt(k + d).count) { k += d; break; }
            if (k - d >= 0 && sliceAt(k - d).count) { k -= d; break; }
        }
        if (sliceAt(k).count) fit.foregrip.y = sliceAt(k).lo + 0.01f;
    } else {
        fit.foregrip.y -= 0.01f;
    }
    fit.boreAxis = fit.muzzle;
    fit.boreAxis[along] = fit.grip[along];
    fit.ejection = fit.boreAxis + fit.right * (0.5f * (hi[across] - lo[across])) + fit.forward * (fit.longGun ? 0.06f : 0.02f);
    fit.ok = true;
    return fit;
}

BreakerFit fitBreaker(const std::vector<glm::vec3>& body, const std::vector<glm::vec3>& bit) {
    BreakerFit fit;
    glm::vec3 lo, hi;
    if (!pointBounds(body, lo, hi)) return fit;
    const float bodyHeight = hi.y - lo.y;
    std::vector<glm::vec3> placedBit = bit;
    if (!bit.empty()) {
        glm::vec3 blo, bhi;
        pointBounds(bit, blo, bhi);
        // Already under the body: its top no higher than a quarter of the
        // body up. Otherwise it is round a pivot of its own: that pivot (its
        // origin, when the origin is on it; else its top) goes to the middle
        // of the body's underside.
        if (bhi.y > lo.y + 0.25f * (hi.y - lo.y)) {
            // The middle of the body's bottom tenth (the box round it: low-poly points bunch at corners).
            glm::vec3 slo(std::numeric_limits<float>::max()), shi(-std::numeric_limits<float>::max());
            for (const glm::vec3& p : body)
                if (p.y < lo.y + 0.1f * bodyHeight) {
                    slo = glm::min(slo, p);
                    shi = glm::max(shi, p);
                }
            const glm::vec3 socket((slo.x + shi.x) * 0.5f, lo.y, (slo.z + shi.z) * 0.5f);
            const bool originOnIt = blo.y <= 0.0f && bhi.y >= 0.0f;
            const glm::vec3 pivot = originOnIt ? glm::vec3(0.0f) : glm::vec3((blo.x + bhi.x) * 0.5f, bhi.y, (blo.z + bhi.z) * 0.5f);
            fit.bitOffset = socket - pivot;
            for (glm::vec3& p : placedBit) p += fit.bitOffset;
        }
        pointBounds(placedBit, blo, bhi);
        lo = glm::min(lo, blo);
        hi = glm::max(hi, bhi);
    }
    const glm::vec3 ext = hi - lo;
    if (ext.y < 1e-3f) return fit;
    // The chisel: the lowest point (of the bit, when it's its own mesh), its x/z the middle of what's down there.
    const std::vector<glm::vec3>& tipPoints = placedBit.empty() ? body : placedBit;
    float lowest = std::numeric_limits<float>::max();
    for (const glm::vec3& p : tipPoints) lowest = std::min(lowest, p.y);
    glm::vec3 tipSum(0.0f);
    int tipN = 0;
    for (const glm::vec3& p : tipPoints)
        if (p.y < lowest + 0.02f * ext.y + 1e-4f) {
            tipSum += p;
            ++tipN;
        }
    fit.tip = tipN ? tipSum / static_cast<float>(tipN) : glm::vec3((lo.x + hi.x) * 0.5f, lowest, (lo.z + hi.z) * 0.5f);
    fit.tip.y = lowest;
    // The handles: the top fifth of the body; the bar runs along its wider level axis.
    const float top = hi.y - 0.2f * bodyHeight;
    glm::vec3 tlo(std::numeric_limits<float>::max()), thi(-std::numeric_limits<float>::max());
    for (const glm::vec3& p : body)
        if (p.y >= top) {
            tlo = glm::min(tlo, p);
            thi = glm::max(thi, p);
        }
    const glm::vec3 text = thi - tlo;
    const int bar = text.x >= text.z ? 0 : 2;
    fit.handleAxis = glm::vec3(0.0f);
    fit.handleAxis[bar] = 1.0f;
    glm::vec3 mid = (tlo + thi) * 0.5f;
    // The grips sit at the bar's height: the middle of the slice's points
    // out at its ends (the outer quarter on each side).
    float barY = 0.0f;
    int barN = 0;
    for (const glm::vec3& p : body)
        if (p.y >= top && std::fabs(p[bar] - mid[bar]) > 0.3f * text[bar]) {
            barY += p.y;
            ++barN;
        }
    mid.y = barN ? barY / static_cast<float>(barN) : thi.y - 0.3f * text.y;
    const float reach = 0.38f * text[bar];
    fit.handleLeft = mid - fit.handleAxis * reach;
    fit.handleRight = mid + fit.handleAxis * reach;
    fit.height = hi.y - lowest;
    fit.ok = true;
    return fit;
}

void edgePoints(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, float spacing, std::vector<glm::vec3>& out) {
    out.insert(out.end(), vertices.begin(), vertices.end());
    if (spacing <= 0.0f) return;
    for (size_t t = 0; t + 2 < indices.size(); t += 3)
        for (int e = 0; e < 3; ++e) {
            const uint32_t a = indices[t + size_t(e)], b = indices[t + size_t((e + 1) % 3)];
            if (a >= vertices.size() || b >= vertices.size()) continue;
            const glm::vec3 pa = vertices[a], pb = vertices[b];
            const int n = std::min(200, static_cast<int>(glm::length(pb - pa) / spacing));
            for (int k = 1; k < n; ++k) out.push_back(pa + (pb - pa) * (static_cast<float>(k) / static_cast<float>(n)));
        }
}

} // namespace kke
