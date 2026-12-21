// Credit: see khy/StressSolver.h.
#include "khy/StressSolver.h"
#include "khy/Index.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace khy {

namespace {

// [r]x [r]x as a matrix (r x (r x v) = this * v).
glm::mat3 crossSquared(const glm::vec3& r) {
    const glm::mat3 c(glm::vec3(0.0f, r.z, -r.y), glm::vec3(-r.z, 0.0f, r.x), glm::vec3(r.y, -r.x, 0.0f)); // columns
    return c * c;
}

double dot1(const glm::vec3& a, const glm::vec3& b) { return double(a.x) * double(b.x) + double(a.y) * double(b.y) + double(a.z) * double(b.z); }

// Adds s B(rs)^T P B(rt) to a 6x6 block at out (rows `stride` apart), P = diag(L, a I), B(r) = [[I, -[r]x], [0, I]]
// (a node's move and turn as the motion at a point r from it and the turn there):
// [[L, -L Rt], [Rs L, a I - Rs L Rt]] with R = [r]x, worked out in 3x3 parts (G616: a sixth of the full product).
void addBondBlock(const double L[9], double a, const glm::vec3& rs, const glm::vec3& rt, double s, double* out, size_t stride) {
    auto crossMatrix = [](const glm::vec3& r, double m[9]) {
        m[0] = 0.0;   m[1] = double(-r.z); m[2] = double(r.y);
        m[3] = double(r.z);   m[4] = 0.0;  m[5] = double(-r.x);
        m[6] = double(-r.y);  m[7] = double(r.x);  m[8] = 0.0;
    };
    double Rs[9], Rt[9], LRt[9], RsL[9];
    crossMatrix(rs, Rs);
    crossMatrix(rt, Rt);
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            double lrt = 0.0, rsl = 0.0;
            for (int q = 0; q < 3; ++q) {
                lrt += L[r * 3 + q] * Rt[q * 3 + c];
                rsl += Rs[r * 3 + q] * L[q * 3 + c];
            }
            LRt[r * 3 + c] = lrt;
            RsL[r * 3 + c] = rsl;
        }
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            double rslrt = 0.0;
            for (int q = 0; q < 3; ++q) rslrt += Rs[r * 3 + q] * LRt[q * 3 + c];
            out[size_t(r) * stride + size_t(c)] += s * L[r * 3 + c];
            out[size_t(r) * stride + size_t(c + 3)] -= s * LRt[r * 3 + c];
            out[size_t(r + 3) * stride + size_t(c)] += s * RsL[r * 3 + c];
            out[size_t(r + 3) * stride + size_t(c + 3)] += s * ((r == c ? a : 0.0) - rslrt);
        }
}

// The inverse of a symmetric positive 6x6 (Gauss-Jordan with pivoting); false if it is singular.
bool invert6(std::array<double, 36>& m) {
    double a[6][12];
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 12; ++j) a[i][j] = j < 6 ? m[khy::toIndex(i * 6 + j)] : (j - 6 == i ? 1.0 : 0.0);
    for (int c = 0; c < 6; ++c) {
        int piv = c;
        for (int r = c + 1; r < 6; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[piv][c])) piv = r;
        if (!(std::fabs(a[piv][c]) > 1e-300)) return false;
        if (piv != c)
            for (int j = 0; j < 12; ++j) std::swap(a[c][j], a[piv][j]);
        const double d = 1.0 / a[c][c];
        for (int j = 0; j < 12; ++j) a[c][j] *= d;
        for (int r = 0; r < 6; ++r) {
            if (r == c || a[r][c] == 0.0) continue;
            const double f = a[r][c];
            for (int j = 0; j < 12; ++j) a[r][j] -= f * a[c][j];
        }
    }
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) m[khy::toIndex(i * 6 + j)] = a[i][j + 6];
    return true;
}

} // namespace

void StressSolver::prepare() {
    m_resume = false;
    m_nresume = false;
    const size_t n = nodes.size();
    m_invMass.assign(n, 0.0f);
    m_invInertia.assign(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const Node& nd = nodes[i];
        if (nd.anchor) continue;
        const float m = std::max(nd.mass, 1e-3f);
        const float s = std::max(nd.size, 1e-3f);
        m_invMass[i] = 1.0f / m;
        m_invInertia[i] = 6.0f / (m * s * s); // a cube: I = m s^2 / 6
    }
    m_prep.assign(bonds.size(), Prepared{});
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Bond& b = bonds[k];
        Prepared& p = m_prep[k];
        if (b.broken || b.a == b.b || b.a >= n || b.b >= n) continue;
        const float ima = m_invMass[b.a], imb = m_invMass[b.b];
        if (ima == 0.0f && imb == 0.0f) continue; // anchor to anchor: nothing to carry
        p.active = true;
        p.ra = b.centre - nodes[b.a].position;
        p.rb = b.centre - nodes[b.b].position;
        const glm::mat3 k3 = glm::mat3(ima + imb) - m_invInertia[b.a] * crossSquared(p.ra) - m_invInertia[b.b] * crossSquared(p.rb);
        const float ka = m_invInertia[b.a] + m_invInertia[b.b];
        p.linearInverse = glm::inverse(k3);
        p.angularInverse = ka > 0.0f ? 1.0f / ka : 0.0f;
        p.wl = std::max(b.area * std::max(b.stiffness, 1e-3f), 1e-6f);
    }
}

void StressSolver::loadsChanged() {
    m_resume = false;
    m_nresume = false;
}

void StressSolver::resetForces() {
    m_resume = false;
    m_nresume = false;
    m_u.clear();
    m_meanArea = 0.0f;
    for (Bond& b : bonds) b.force = b.torque = glm::vec3(0.0f);
}

double StressSolver::apply(const std::vector<glm::vec3>& x, std::vector<glm::vec3>& y) {
    const size_t n = nodes.size();
    m_dv.assign(n, glm::vec3(0.0f));
    m_dw.assign(n, glm::vec3(0.0f));
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) continue;
        const Bond& b = bonds[k];
        const glm::vec3& f = x[2 * k];
        const glm::vec3& t = x[2 * k + 1];
        m_dv[b.b] += m_invMass[b.b] * f;
        m_dw[b.b] += m_invInertia[b.b] * (glm::cross(p.rb, f) + t);
        m_dv[b.a] -= m_invMass[b.a] * f;
        m_dw[b.a] -= m_invInertia[b.a] * (glm::cross(p.ra, f) + t);
    }
    double xy = 0.0;
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) {
            y[2 * k] = y[2 * k + 1] = glm::vec3(0.0f);
            xy += dot1(x[2 * k], y[2 * k]);
            xy += dot1(x[2 * k + 1], y[2 * k + 1]);
            continue;
        }
        const Bond& b = bonds[k];
        y[2 * k] = (m_dv[b.b] + glm::cross(m_dw[b.b], p.rb)) - (m_dv[b.a] + glm::cross(m_dw[b.a], p.ra));
        y[2 * k + 1] = m_dw[b.b] - m_dw[b.a];
        xy += dot1(x[2 * k], y[2 * k]);
        xy += dot1(x[2 * k + 1], y[2 * k + 1]);
    }
    return xy;
}

StressSolver::Result StressSolver::solve(int maxIterations, float tolerance) {
    if (nodeSpace) return solveNodes(maxIterations, tolerance);
    Result res;
    if (m_prep.size() != bonds.size() || m_invMass.size() != nodes.size()) prepare();
    const size_t m = bonds.size() * 2;
    const float g = std::max(glm::length(gravity), 1e-6f);
    float meanArea = 0.0f;
    size_t active = 0;
    for (size_t k = 0; k < bonds.size(); ++k)
        if (m_prep[k].active) {
            meanArea += m_prep[k].wl;
            ++active;
        }
    meanArea = active ? meanArea / float(active) : 1.0f;
    // The turning left is measured as motion at the edge of the joint.
    m_lever.resize(bonds.size());
    for (size_t k = 0; k < bonds.size(); ++k) m_lever[k] = std::sqrt(std::max(bonds[k].area, 1e-8f));
    auto residualOf = [&](const std::vector<glm::vec3>& r) {
        float worst = 0.0f;
        for (size_t k = 0; k < bonds.size(); ++k) {
            if (!m_prep[k].active) continue;
            worst = std::max({ worst, glm::length(r[2 * k]), glm::length(r[2 * k + 1]) * m_lever[k] });
        }
        return worst / g;
    };
    // z = P r, returning r . z (summed in order).
    auto precondition = [&](const std::vector<glm::vec3>& r, std::vector<glm::vec3>& z) {
        double rz = 0.0;
        for (size_t k = 0; k < bonds.size(); ++k) {
            const Prepared& p = m_prep[k];
            // Scaled by stiffness: conjugate gradients only ever add
            // multiples of these, so stiff joints end up carrying more.
            const float wl = p.wl / meanArea;
            z[2 * k] = p.active ? (wl * p.linearInverse) * r[2 * k] : glm::vec3(0.0f);
            z[2 * k + 1] = p.active ? (wl * wl * p.angularInverse) * r[2 * k + 1] : glm::vec3(0.0f);
            rz += dot1(r[2 * k], z[2 * k]);
            rz += dot1(r[2 * k + 1], z[2 * k + 1]);
        }
        return rz;
    };
    auto store = [&] {
        for (size_t k = 0; k < bonds.size(); ++k) {
            Bond& b = bonds[k];
            if (!m_prep[k].active) {
                b.force = b.torque = glm::vec3(0.0f);
                continue;
            }
            b.force = m_x[2 * k];
            b.torque = m_x[2 * k + 1];
        }
    };
    if (!m_resume || m_x.size() != m) {
        m_x.assign(m, glm::vec3(0.0f));
        m_rhs.assign(m, glm::vec3(0.0f));
        m_r.resize(m);
        m_z.resize(m);
        m_p.resize(m);
        m_ap.resize(m);
        // One second of gravity on every node that can move: the bonds must undo it.
        for (size_t k = 0; k < bonds.size(); ++k) {
            if (!m_prep[k].active) continue;
            const Bond& b = bonds[k];
            const glm::vec3 va = nodes[b.a].anchor ? glm::vec3(0.0f) : gravity + loadOf(b.a) * m_invMass[b.a];
            const glm::vec3 vb = nodes[b.b].anchor ? glm::vec3(0.0f) : gravity + loadOf(b.b) * m_invMass[b.b];
            m_rhs[2 * k] = -(vb - va);
            m_x[2 * k] = warmStart ? b.force : glm::vec3(0.0f);
            m_x[2 * k + 1] = warmStart ? b.torque : glm::vec3(0.0f);
        }
        apply(m_x, m_ap);
        for (size_t i = 0; i < m; ++i) m_r[i] = m_rhs[i] - m_ap[i];
        res.residual = residualOf(m_r);
        if (res.residual <= tolerance) {
            res.converged = true;
            store();
            return res;
        }
        m_rz = precondition(m_r, m_z);
        m_p = m_z;
        m_resume = true;
    }
    res.residual = residualOf(m_r);
    for (int it = 0; it < maxIterations && res.residual > tolerance; ++it) {
        const double pap = apply(m_p, m_ap);
        if (!(pap > 1e-30)) break;
        const float alpha = float(m_rz / pap);
        // The step and the residual in one pass over the bonds.
        float worst = 0.0f;
        for (size_t k = 0; k < bonds.size(); ++k) {
            for (size_t i = 2 * k; i < 2 * k + 2; ++i) {
                m_x[i] += alpha * m_p[i];
                m_r[i] -= alpha * m_ap[i];
            }
            if (m_prep[k].active) worst = std::max({ worst, glm::length(m_r[2 * k]), glm::length(m_r[2 * k + 1]) * m_lever[k] });
        }
        res.iterations = it + 1;
        res.residual = worst / g;
        if (res.residual <= tolerance) break;
        const double rzNew = precondition(m_r, m_z);
        const float beta = float(rzNew / std::max(m_rz, 1e-300));
        m_rz = rzNew;
        for (size_t i = 0; i < m; ++i) m_p[i] = m_z[i] + beta * m_p[i];
    }
    res.converged = res.residual <= tolerance;
    if (res.converged) m_resume = false; // the next call starts from these forces
    store();
    return res;
}

// The node form (Credit: the displacement method of structural analysis; with the bonds' stiffness weighting P it
// gives the forces the bond form converges to, the least P^-1-weighted ones that balance every node's weight).
void StressSolver::prepareNodes() {
    const size_t n = nodes.size();
    float meanArea = 0.0f;
    size_t active = 0;
    for (const Prepared& p : m_prep)
        if (p.active) {
            meanArea += p.wl;
            ++active;
        }
    meanArea = active ? meanArea / float(active) : 1.0f;
    if (m_meanArea > 0.0f && m_u.size() == 2 * n)
        meanArea = m_meanArea; // the moves from the last solve stay in the same measure
    else
        m_meanArea = meanArea;
    m_scale.assign(bonds.size(), 0.0f);
    for (size_t k = 0; k < bonds.size(); ++k)
        if (m_prep[k].active) m_scale[k] = m_prep[k].wl / meanArea;
    // Free: not an anchor and joined to one through unbroken bonds (a piece on its own falls and carries nothing).
    const std::vector<uint8_t> on = supported();
    m_free.assign(n, 0);
    for (size_t i = 0; i < n; ++i) m_free[i] = on[i] && !nodes[i].anchor && m_invMass[i] > 0.0f;
    // Each free node's block of K = sum over its bonds of B^T P B.
    std::vector<std::array<double, 36>> block(n);
    for (auto& b : block) b.fill(0.0);
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) continue;
        const Bond& bd = bonds[k];
        if (!m_free[bd.a] && !m_free[bd.b]) continue;
        const double sc = double(m_scale[k]);
        double L[9]; // P's linear part, sc L (row-major)
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) L[r * 3 + c] = sc * double(p.linearInverse[c][r]);
        const double ang = sc * sc * double(p.angularInverse);
        if (m_free[bd.a]) addBondBlock(L, ang, p.ra, p.ra, 1.0, block[bd.a].data(), 6);
        if (m_free[bd.b]) addBondBlock(L, ang, p.rb, p.rb, 1.0, block[bd.b].data(), 6);
    }
    m_blockInv.assign(n, {});
    for (size_t i = 0; i < n; ++i) {
        if (!m_free[i]) continue;
        m_blockInv[i] = block[i];
        if (!invert6(m_blockInv[i])) m_free[i] = 0; // held by nothing that can carry it
    }
    if (m_u.size() != 2 * n) m_u.assign(2 * n, glm::vec3(0.0f));
    for (size_t i = 0; i < n; ++i)
        if (!m_free[i]) m_u[2 * i] = m_u[2 * i + 1] = glm::vec3(0.0f);
    // The bonds the passes below walk: only those that move a free node, with what they need side by side (G616).
    m_nb.clear();
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) continue;
        const Bond& bd = bonds[k];
        if (!m_free[bd.a] && !m_free[bd.b]) continue;
        NodeBond nb;
        nb.linear = m_scale[k] * p.linearInverse;
        nb.angular = m_scale[k] * m_scale[k] * p.angularInverse;
        nb.ra = p.ra;
        nb.rb = p.rb;
        nb.a = bd.a;
        nb.b = bd.b;
        nb.area = std::max(bd.area, 1e-8f);
        nb.bond = uint32_t(k);
        nb.fa = m_free[bd.a] != 0;
        nb.fb = m_free[bd.b] != 0;
        m_nb.push_back(nb);
    }
    prepareCoarse();
}

void StressSolver::prepareCoarse() {
    m_regions = 0;
    const size_t n = nodes.size();
    m_region.assign(n, -1);
    if (coarseRegions <= 1) return;
    glm::vec3 lo(1e30f), hi(-1e30f);
    size_t freeCount = 0;
    for (size_t i = 0; i < n; ++i)
        if (m_free[i]) {
            lo = glm::min(lo, nodes[i].position);
            hi = glm::max(hi, nodes[i].position);
            ++freeCount;
        }
    if (freeCount < size_t(coarseRegions) * 4) return; // a few pieces: on their own is quick enough
    // A grid over the free pieces, its cells grown until about coarseRegions of them hold a piece (walls are thin:
    // most of the box is empty).
    const glm::vec3 ext = glm::max(hi - lo, glm::vec3(0.05f));
    float cell = std::cbrt(ext.x * ext.y * ext.z / float(coarseRegions));
    std::unordered_map<uint64_t, int32_t> ids;
    for (int tries = 0; tries < 24; ++tries) {
        ids.clear();
        for (size_t i = 0; i < n; ++i) {
            if (!m_free[i]) continue;
            const glm::vec3 c = glm::floor((nodes[i].position - lo) / cell);
            const uint64_t key = (uint64_t(uint32_t(c.x)) << 42) | (uint64_t(uint32_t(c.y)) << 21) | uint64_t(uint32_t(c.z));
            const auto it = ids.emplace(key, int32_t(ids.size())).first;
            m_region[i] = it->second;
        }
        if (ids.size() <= size_t(coarseRegions) * 3 / 2) break;
        cell *= 1.26f; // twice the volume
    }
    const size_t nc = ids.size();
    if (nc < 2) return;
    m_regionAt.assign(nc, glm::vec3(0.0f));
    std::vector<float> count(nc, 0.0f);
    for (size_t i = 0; i < n; ++i)
        if (m_region[i] >= 0) {
            m_regionAt[size_t(m_region[i])] += nodes[i].position;
            count[size_t(m_region[i])] += 1.0f;
        }
    for (size_t c = 0; c < nc; ++c) m_regionAt[c] /= count[c];
    // Each region moving as one: a bond feels it at its centre, so a bond inside one region doesn't stretch and only
    // those between regions (or to a fixed piece) add, B^T P B with B = [[I, -[e]x], [0, I]], e from the region's centre.
    const size_t d = 6 * nc;
    m_coarse.assign(d * d, 0.0);
    for (const NodeBond& nb : m_nb) {
        const int32_t ca = nb.fa ? m_region[nb.a] : -1, cb = nb.fb ? m_region[nb.b] : -1;
        if (ca == cb) continue;
        const glm::vec3 at = nodes[nb.a].position + nb.ra;
        double L[9];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) L[r * 3 + c] = double(nb.linear[c][r]);
        const int32_t side[2] = { ca, cb };
        const double sign[2] = { -1.0, 1.0 };
        for (int s2 = 0; s2 < 2; ++s2)
            for (int t2 = 0; t2 < 2; ++t2) {
                if (side[s2] < 0 || side[t2] < 0) continue;
                double* out = &m_coarse[size_t(side[s2]) * 6 * d + size_t(side[t2]) * 6];
                addBondBlock(L, double(nb.angular), at - m_regionAt[size_t(side[s2])], at - m_regionAt[size_t(side[t2])], sign[s2] * sign[t2], out, d);
            }
    }
    // Cholesky, lower triangle in place.
    for (size_t j = 0; j < d; ++j) {
        double diag = m_coarse[j * d + j];
        for (size_t k = 0; k < j; ++k) diag -= m_coarse[j * d + k] * m_coarse[j * d + k];
        if (!(diag > 1e-12 * std::fabs(m_coarse[j * d + j]) && diag > 0.0)) return; // a region that can't carry: none
        diag = std::sqrt(diag);
        m_coarse[j * d + j] = diag;
        for (size_t i = j + 1; i < d; ++i) {
            double v = m_coarse[i * d + j];
            for (size_t k = 0; k < j; ++k) v -= m_coarse[i * d + k] * m_coarse[j * d + k];
            m_coarse[i * d + j] = v / diag;
        }
    }
    m_regions = nc;
}

double StressSolver::applyNodes(const std::vector<glm::vec3>& x, std::vector<glm::vec3>& y) {
    std::fill(y.begin(), y.end(), glm::vec3(0.0f));
    for (const NodeBond& nb : m_nb) {
        glm::vec3 dl(0.0f), da(0.0f);
        if (nb.fb) {
            dl += x[2 * nb.b] + glm::cross(x[2 * nb.b + 1], nb.rb);
            da += x[2 * nb.b + 1];
        }
        if (nb.fa) {
            dl -= x[2 * nb.a] + glm::cross(x[2 * nb.a + 1], nb.ra);
            da -= x[2 * nb.a + 1];
        }
        const glm::vec3 f = nb.linear * dl;
        const glm::vec3 t = nb.angular * da;
        if (nb.fb) {
            y[2 * nb.b] += f;
            y[2 * nb.b + 1] += glm::cross(nb.rb, f) + t;
        }
        if (nb.fa) {
            y[2 * nb.a] -= f;
            y[2 * nb.a + 1] -= glm::cross(nb.ra, f) + t;
        }
    }
    double xy = 0.0;
    for (size_t i = 0; i < x.size(); ++i) xy += dot1(x[i], y[i]);
    return xy;
}

StressSolver::Result StressSolver::solveNodes(int maxIterations, float tolerance) {
    Result res;
    const size_t n = nodes.size();
    if (m_prep.size() != bonds.size() || m_invMass.size() != n) prepare();
    if (!m_nresume) prepareNodes();
    const float g = std::max(glm::length(gravity), 1e-6f);
    // The residual as the bond form measures it: the motion left at each bond, J M^-1 r, the turning as motion at
    // the edge of the joint; the worst of them as a share of g. Each node's motion (M^-1 r) is worked out once, not
    // once for each of its bonds, and the bonds compare squares: one square root for the whole pass (G616).
    auto residualOf = [&](const std::vector<glm::vec3>& r) {
        for (size_t i = 0; i < n; ++i) {
            if (!m_free[i]) {
                m_nv[2 * i] = m_nv[2 * i + 1] = glm::vec3(0.0f);
                continue;
            }
            m_nv[2 * i] = m_invMass[i] * r[2 * i];
            m_nv[2 * i + 1] = m_invInertia[i] * r[2 * i + 1];
        }
        float worst = 0.0f;
        for (const NodeBond& nb : m_nb) {
            const glm::vec3 va = m_nv[2 * nb.b + 1] - m_nv[2 * nb.a + 1];
            const glm::vec3 vl = (m_nv[2 * nb.b] + glm::cross(m_nv[2 * nb.b + 1], nb.rb)) - (m_nv[2 * nb.a] + glm::cross(m_nv[2 * nb.a + 1], nb.ra));
            worst = std::max({ worst, glm::dot(vl, vl), glm::dot(va, va) * nb.area });
        }
        return std::sqrt(worst) / g;
    };
    auto precondition = [&](const std::vector<glm::vec3>& r, std::vector<glm::vec3>& z) {
        for (size_t i = 0; i < n; ++i) {
            if (!m_free[i]) {
                z[2 * i] = z[2 * i + 1] = glm::vec3(0.0f);
                continue;
            }
            const std::array<double, 36>& m = m_blockInv[i];
            const double v[6] = { double(r[2 * i].x), double(r[2 * i].y), double(r[2 * i].z), double(r[2 * i + 1].x), double(r[2 * i + 1].y), double(r[2 * i + 1].z) };
            double o[6];
            for (int a = 0; a < 6; ++a) {
                double s = 0.0;
                for (int c = 0; c < 6; ++c) s += m[khy::toIndex(a * 6 + c)] * v[c];
                o[a] = s;
            }
            z[2 * i] = glm::vec3(float(o[0]), float(o[1]), float(o[2]));
            z[2 * i + 1] = glm::vec3(float(o[3]), float(o[4]), float(o[5]));
        }
        if (m_regions > 0) { // plus every region moved as one block: z += R^T Kc^-1 R r
            const size_t d = 6 * m_regions;
            m_rc.assign(d, 0.0);
            for (size_t i = 0; i < n; ++i) {
                const int32_t c = m_region[i];
                if (c < 0) continue;
                const glm::vec3 e = nodes[i].position - m_regionAt[size_t(c)];
                const glm::vec3 t = glm::cross(e, r[2 * i]) + r[2 * i + 1];
                double* rc = &m_rc[size_t(c) * 6];
                rc[0] += double(r[2 * i].x); rc[1] += double(r[2 * i].y); rc[2] += double(r[2 * i].z);
                rc[3] += double(t.x); rc[4] += double(t.y); rc[5] += double(t.z);
            }
            for (size_t j = 0; j < d; ++j) { // L y = rc
                double v = m_rc[j];
                for (size_t k = 0; k < j; ++k) v -= m_coarse[j * d + k] * m_rc[k];
                m_rc[j] = v / m_coarse[j * d + j];
            }
            for (size_t j = d; j-- > 0;) { // L^T x = y
                double v = m_rc[j];
                for (size_t k = j + 1; k < d; ++k) v -= m_coarse[k * d + j] * m_rc[k];
                m_rc[j] = v / m_coarse[j * d + j];
            }
            for (size_t i = 0; i < n; ++i) {
                const int32_t c = m_region[i];
                if (c < 0) continue;
                const double* yc = &m_rc[size_t(c) * 6];
                const glm::vec3 move = glm::vec3(static_cast<float>(yc[0]), static_cast<float>(yc[1]), static_cast<float>(yc[2]));
                const glm::vec3 turn = glm::vec3(static_cast<float>(yc[3]), static_cast<float>(yc[4]), static_cast<float>(yc[5]));
                z[2 * i] += move + glm::cross(turn, nodes[i].position - m_regionAt[size_t(c)]);
                z[2 * i + 1] += turn;
            }
        }
        double rz = 0.0;
        for (size_t i = 0; i < n; ++i)
            if (m_free[i]) rz += dot1(r[2 * i], z[2 * i]) + dot1(r[2 * i + 1], z[2 * i + 1]);
        return rz;
    };
    // The forces of the moves: f = P J u.
    auto store = [&] {
        for (Bond& b : bonds) b.force = b.torque = glm::vec3(0.0f);
        for (const NodeBond& nb : m_nb) {
            glm::vec3 dl(0.0f), da(0.0f);
            if (nb.fb) {
                dl += m_u[2 * nb.b] + glm::cross(m_u[2 * nb.b + 1], nb.rb);
                da += m_u[2 * nb.b + 1];
            }
            if (nb.fa) {
                dl -= m_u[2 * nb.a] + glm::cross(m_u[2 * nb.a + 1], nb.ra);
                da -= m_u[2 * nb.a + 1];
            }
            // J^T f must hold the weight up: the moves are the sag, so the force is against it.
            bonds[nb.bond].force = -(nb.linear * dl);
            bonds[nb.bond].torque = -(nb.angular * da);
        }
    };
    const size_t m = 2 * n;
    m_nv.resize(m);
    if (!m_nresume) {
        m_nr.assign(m, glm::vec3(0.0f));
        m_nz.assign(m, glm::vec3(0.0f));
        m_np.assign(m, glm::vec3(0.0f));
        m_nap.assign(m, glm::vec3(0.0f));
        // The load: each free node's weight (one second of gravity's momentum), which the sag u takes: K u = F.
        m_nf.assign(m, glm::vec3(0.0f));
        for (size_t i = 0; i < n; ++i)
            if (m_free[i]) m_nf[2 * i] = gravity / m_invMass[i] + loadOf(i);
        applyNodes(m_u, m_nap);
        for (size_t i = 0; i < m; ++i) m_nr[i] = m_nf[i] - m_nap[i];
        res.residual = residualOf(m_nr);
        if (res.residual <= tolerance) {
            res.converged = true;
            store();
            return res;
        }
        m_nrz = precondition(m_nr, m_nz);
        m_np = m_nz;
        m_nresume = true;
    }
    res.residual = residualOf(m_nr);
    for (int it = 0; it < maxIterations && res.residual > tolerance; ++it) {
        const double pap = applyNodes(m_np, m_nap);
        if (!(pap > 1e-30)) break;
        const float alpha = float(m_nrz / pap);
        for (size_t i = 0; i < m; ++i) {
            m_u[i] += alpha * m_np[i];
            m_nr[i] -= alpha * m_nap[i];
        }
        res.iterations = it + 1;
        res.residual = residualOf(m_nr);
        if (res.residual <= tolerance) break;
        const double rzNew = precondition(m_nr, m_nz);
        const float beta = float(rzNew / std::max(m_nrz, 1e-300));
        m_nrz = rzNew;
        for (size_t i = 0; i < m; ++i) m_np[i] = m_nz[i] + beta * m_np[i];
    }
    res.converged = res.residual <= tolerance;
    if (res.converged) m_nresume = false; // the next solve starts from these moves
    store();
    return res;
}

StressSolver::Load StressSolver::load(uint32_t index) const {
    Load l;
    if (index >= bonds.size()) return l;
    const Bond& b = bonds[index];
    if (b.broken) return l;
    const float area = std::max(b.area, 1e-6f);
    const float s3 = area * std::sqrt(area); // a square joint's side cubed
    const float push = glm::dot(b.force, b.normal);          // > 0: b is held up / pushed away from a
    const float slide = glm::length(b.force - push * b.normal);
    const float twist = std::fabs(glm::dot(b.torque, b.normal));
    const float bend = glm::length(b.torque - glm::dot(b.torque, b.normal) * b.normal);
    const float bending = bend / (s3 / 6.0f);                 // M / section modulus
    l.compression = std::max(push, 0.0f) / area + bending;
    l.tension = std::max(-push, 0.0f) / area + bending;
    l.shear = slide / area + twist / (0.208f * s3);
    const StressLimits& lim = b.limits;
    l.ratio = std::max({ l.compression / std::max(lim.compression, 1e-3f), l.tension / std::max(lim.tension, 1e-3f), l.shear / std::max(lim.shear, 1e-3f) });
    return l;
}

std::vector<uint32_t> StressSolver::overloaded(size_t max, float within) const {
    std::vector<std::pair<float, uint32_t>> over;
    for (uint32_t k = 0; k < bonds.size(); ++k) {
        if (bonds[k].broken || k >= m_prep.size() || !m_prep[k].active) continue;
        const float r = load(k).ratio;
        if (r > 1.0f) over.emplace_back(r, k);
    }
    std::sort(over.begin(), over.end(), [](const auto& x, const auto& y) { return x.first > y.first || (x.first == y.first && x.second < y.second); });
    std::vector<uint32_t> out;
    for (const auto& [r, k] : over) {
        if (out.size() >= max || r < over.front().first * within) break;
        out.push_back(k);
    }
    return out;
}

std::vector<uint8_t> StressSolver::supported() const {
    const size_t n = nodes.size();
    std::vector<uint8_t> on(n, 0);
    // The unbroken bonds as one list per node, packed (one allocation, not one per node: G616).
    std::vector<uint32_t> start(n + 1, 0), adj;
    for (const Bond& b : bonds) {
        if (b.broken || b.a >= n || b.b >= n) continue;
        ++start[b.a + 1];
        ++start[b.b + 1];
    }
    for (size_t i = 0; i < n; ++i) start[i + 1] += start[i];
    adj.resize(start[n]);
    std::vector<uint32_t> fill(start.begin(), start.end() - 1);
    for (const Bond& b : bonds) {
        if (b.broken || b.a >= n || b.b >= n) continue;
        adj[fill[b.a]++] = b.b;
        adj[fill[b.b]++] = b.a;
    }
    std::vector<uint32_t> stack;
    for (uint32_t i = 0; i < n; ++i)
        if (nodes[i].anchor) {
            on[i] = 1;
            stack.push_back(i);
        }
    while (!stack.empty()) {
        const uint32_t v = stack.back();
        stack.pop_back();
        for (uint32_t k = start[v]; k < start[v + 1]; ++k)
            if (!on[adj[k]]) {
                on[adj[k]] = 1;
                stack.push_back(adj[k]);
            }
    }
    return on;
}

} // namespace khy
