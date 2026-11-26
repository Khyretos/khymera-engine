// Credit: see kke/StressSolver.h.
#include "kke/StressSolver.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace kke {

namespace {

// [r]x [r]x as a matrix (r x (r x v) = this * v).
glm::mat3 crossSquared(const glm::vec3& r) {
    const glm::mat3 c(glm::vec3(0.0f, r.z, -r.y), glm::vec3(-r.z, 0.0f, r.x), glm::vec3(r.y, -r.x, 0.0f)); // columns
    return c * c;
}

double dot1(const glm::vec3& a, const glm::vec3& b) { return double(a.x) * double(b.x) + double(a.y) * double(b.y) + double(a.z) * double(b.z); }

// [[I, -[r]x], [0, I]]: a node's move and turn (t, w) as the motion at a point r from it and the turn there.
void pointBlock(const glm::vec3& r, double out[36]) {
    for (int i = 0; i < 36; ++i) out[i] = 0.0;
    for (int i = 0; i < 6; ++i) out[i * 6 + i] = 1.0;
    // w x r = -[r]x w: rows 0..2, columns 3..5
    const double rx = r.x, ry = r.y, rz = r.z;
    out[0 * 6 + 4] = rz;  out[0 * 6 + 5] = -ry;
    out[1 * 6 + 3] = -rz; out[1 * 6 + 5] = rx;
    out[2 * 6 + 3] = ry;  out[2 * 6 + 4] = -rx;
}

// The inverse of a symmetric positive 6x6 (Gauss-Jordan with pivoting); false if it is singular.
bool invert6(std::array<double, 36>& m) {
    double a[6][12];
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 12; ++j) a[i][j] = j < 6 ? m[size_t(i * 6 + j)] : (j - 6 == i ? 1.0 : 0.0);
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
        for (int j = 0; j < 6; ++j) m[size_t(i * 6 + j)] = a[i][j + 6];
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

void StressSolver::resetForces() {
    m_resume = false;
    m_nresume = false;
    m_u.clear();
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
            const glm::vec3 va = nodes[b.a].anchor ? glm::vec3(0.0f) : gravity;
            const glm::vec3 vb = nodes[b.b].anchor ? glm::vec3(0.0f) : gravity;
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
    double B[36], PB[36];
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) continue;
        const Bond& bd = bonds[k];
        const double sc = m_scale[k];
        for (int side = 0; side < 2; ++side) {
            const uint32_t i = side == 0 ? bd.a : bd.b;
            if (!m_free[i]) continue;
            pointBlock(side == 0 ? p.ra : p.rb, B);
            // PB = P B, P = diag(sc L, sc^2 angularInverse I)
            for (int c = 0; c < 6; ++c) {
                for (int r = 0; r < 3; ++r) {
                    double v = 0.0;
                    for (int q = 0; q < 3; ++q) v += double(p.linearInverse[q][r]) * B[q * 6 + c];
                    PB[r * 6 + c] = sc * v;
                }
                for (int r = 3; r < 6; ++r) PB[r * 6 + c] = sc * sc * double(p.angularInverse) * B[r * 6 + c];
            }
            for (int r = 0; r < 6; ++r)
                for (int c = 0; c < 6; ++c) {
                    double v = 0.0;
                    for (int q = 0; q < 6; ++q) v += B[q * 6 + r] * PB[q * 6 + c];
                    block[i][size_t(r * 6 + c)] += v;
                }
        }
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
}

double StressSolver::applyNodes(const std::vector<glm::vec3>& x, std::vector<glm::vec3>& y) {
    const size_t n = nodes.size();
    std::fill(y.begin(), y.end(), glm::vec3(0.0f));
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) continue;
        const Bond& b = bonds[k];
        const bool fa = m_free[b.a], fb = m_free[b.b];
        if (!fa && !fb) continue;
        glm::vec3 dl(0.0f), da(0.0f);
        if (fb) {
            dl += x[2 * b.b] + glm::cross(x[2 * b.b + 1], p.rb);
            da += x[2 * b.b + 1];
        }
        if (fa) {
            dl -= x[2 * b.a] + glm::cross(x[2 * b.a + 1], p.ra);
            da -= x[2 * b.a + 1];
        }
        const float sc = m_scale[k];
        const glm::vec3 f = sc * (p.linearInverse * dl);
        const glm::vec3 t = (sc * sc * p.angularInverse) * da;
        if (fb) {
            y[2 * b.b] += f;
            y[2 * b.b + 1] += glm::cross(p.rb, f) + t;
        }
        if (fa) {
            y[2 * b.a] -= f;
            y[2 * b.a + 1] -= glm::cross(p.ra, f) + t;
        }
    }
    double xy = 0.0;
    for (size_t i = 0; i < 2 * n; ++i) xy += dot1(x[i], y[i]);
    return xy;
}

StressSolver::Result StressSolver::solveNodes(int maxIterations, float tolerance) {
    Result res;
    const size_t n = nodes.size();
    if (m_prep.size() != bonds.size() || m_invMass.size() != n) prepare();
    if (!m_nresume) prepareNodes();
    const float g = std::max(glm::length(gravity), 1e-6f);
    // The residual as the bond form measures it: the motion left at each bond, J M^-1 r, the turning as motion at
    // the edge of the joint; the worst of them as a share of g.
    auto residualOf = [&](const std::vector<glm::vec3>& r) {
        float worst = 0.0f;
        for (size_t k = 0; k < bonds.size(); ++k) {
            const Prepared& p = m_prep[k];
            if (!p.active) continue;
            const Bond& b = bonds[k];
            if (!m_free[b.a] && !m_free[b.b]) continue;
            glm::vec3 vl(0.0f), va(0.0f);
            if (m_free[b.b]) {
                const glm::vec3 w = m_invInertia[b.b] * r[2 * b.b + 1];
                vl += m_invMass[b.b] * r[2 * b.b] + glm::cross(w, p.rb);
                va += w;
            }
            if (m_free[b.a]) {
                const glm::vec3 w = m_invInertia[b.a] * r[2 * b.a + 1];
                vl -= m_invMass[b.a] * r[2 * b.a] + glm::cross(w, p.ra);
                va -= w;
            }
            worst = std::max({ worst, glm::length(vl), glm::length(va) * std::sqrt(std::max(b.area, 1e-8f)) });
        }
        return worst / g;
    };
    auto precondition = [&](const std::vector<glm::vec3>& r, std::vector<glm::vec3>& z) {
        double rz = 0.0;
        for (size_t i = 0; i < n; ++i) {
            if (!m_free[i]) {
                z[2 * i] = z[2 * i + 1] = glm::vec3(0.0f);
                continue;
            }
            const std::array<double, 36>& m = m_blockInv[i];
            const double v[6] = { r[2 * i].x, r[2 * i].y, r[2 * i].z, r[2 * i + 1].x, r[2 * i + 1].y, r[2 * i + 1].z };
            double o[6];
            for (int a = 0; a < 6; ++a) {
                double s = 0.0;
                for (int c = 0; c < 6; ++c) s += m[size_t(a * 6 + c)] * v[c];
                o[a] = s;
            }
            z[2 * i] = glm::vec3(float(o[0]), float(o[1]), float(o[2]));
            z[2 * i + 1] = glm::vec3(float(o[3]), float(o[4]), float(o[5]));
            rz += dot1(r[2 * i], z[2 * i]) + dot1(r[2 * i + 1], z[2 * i + 1]);
        }
        return rz;
    };
    // The forces of the moves: f = P J u.
    auto store = [&] {
        for (size_t k = 0; k < bonds.size(); ++k) {
            Bond& b = bonds[k];
            const Prepared& p = m_prep[k];
            b.force = b.torque = glm::vec3(0.0f);
            if (!p.active || (!m_free[b.a] && !m_free[b.b])) continue;
            glm::vec3 dl(0.0f), da(0.0f);
            if (m_free[b.b]) {
                dl += m_u[2 * b.b] + glm::cross(m_u[2 * b.b + 1], p.rb);
                da += m_u[2 * b.b + 1];
            }
            if (m_free[b.a]) {
                dl -= m_u[2 * b.a] + glm::cross(m_u[2 * b.a + 1], p.ra);
                da -= m_u[2 * b.a + 1];
            }
            // J^T f must hold the weight up: the moves are the sag, so the force is against it.
            b.force = -(m_scale[k] * (p.linearInverse * dl));
            b.torque = -((m_scale[k] * m_scale[k] * p.angularInverse) * da);
        }
    };
    const size_t m = 2 * n;
    if (!m_nresume) {
        m_nr.assign(m, glm::vec3(0.0f));
        m_nz.assign(m, glm::vec3(0.0f));
        m_np.assign(m, glm::vec3(0.0f));
        m_nap.assign(m, glm::vec3(0.0f));
        // The load: each free node's weight (one second of gravity's momentum), which the sag u takes: K u = F.
        m_nf.assign(m, glm::vec3(0.0f));
        for (size_t i = 0; i < n; ++i)
            if (m_free[i]) m_nf[2 * i] = gravity / m_invMass[i];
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
    std::vector<uint8_t> on(nodes.size(), 0);
    std::vector<std::vector<uint32_t>> adj(nodes.size());
    for (const Bond& b : bonds) {
        if (b.broken || b.a >= nodes.size() || b.b >= nodes.size()) continue;
        adj[b.a].push_back(b.b);
        adj[b.b].push_back(b.a);
    }
    std::vector<uint32_t> stack;
    for (uint32_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].anchor) {
            on[i] = 1;
            stack.push_back(i);
        }
    while (!stack.empty()) {
        const uint32_t v = stack.back();
        stack.pop_back();
        for (uint32_t u : adj[v])
            if (!on[u]) {
                on[u] = 1;
                stack.push_back(u);
            }
    }
    return on;
}

} // namespace kke
