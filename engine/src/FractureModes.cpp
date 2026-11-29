// Credit: see khy/FractureModes.h (Sellán et al. 2023, "Breaking Good: Fracture Modes for Realtime Destruction";
// Brandt and Hildebrandt 2017, "Compressed vibration modes of elastic bodies"). Written anew, idea only.
#include "khy/FractureModes.h"

#include "khy/RigidFracture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>

namespace khy {

namespace {

using Vec = std::vector<double>;

double dot(const Vec& a, const Vec& b) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); ++i) s += a[i] * b[i];
    return s;
}

// The pieces as a graph: per bond its two pieces and its weight.
struct Graph {
    size_t n = 0;
    std::vector<uint32_t> a, b;
    Vec area;  // the bond's area: the discontinuity energy's weight (§3, eq. 5)
    Vec cot;   // area / distance between the centres: the Laplacian's weight (the cotangent weight's analogue)
    Vec mass;  // the piece's volume (the density is the same for every piece's share and cancels)
};

// y = (L_w + mu M) x for a graph Laplacian with per-bond weights w.
void applyK(const Graph& g, const Vec& w, double mu, const Vec& x, Vec& y) {
    y.assign(g.n, 0.0);
    for (size_t i = 0; i < g.n; ++i) y[i] = mu * g.mass[i] * x[i];
    for (size_t e = 0; e < g.a.size(); ++e) {
        const double d = w[e] * (x[g.a[e]] - x[g.b[e]]);
        y[g.a[e]] += d;
        y[g.b[e]] -= d;
    }
}

// Solves (L_w + mu M) x = r by conjugate gradients with a Jacobi preconditioner, starting from x.
void solveK(const Graph& g, const Vec& w, double mu, const Vec& r, Vec& x, int maxIter = 400) {
    Vec diag(g.n, 0.0);
    for (size_t i = 0; i < g.n; ++i) diag[i] = mu * g.mass[i];
    for (size_t e = 0; e < g.a.size(); ++e) {
        diag[g.a[e]] += w[e];
        diag[g.b[e]] += w[e];
    }
    if (x.size() != g.n) x.assign(g.n, 0.0);
    Vec Ax, res(g.n), z(g.n), p(g.n), Ap;
    applyK(g, w, mu, x, Ax);
    for (size_t i = 0; i < g.n; ++i) res[i] = r[i] - Ax[i];
    const double r0 = std::sqrt(dot(r, r)) + 1e-300;
    for (size_t i = 0; i < g.n; ++i) z[i] = res[i] / diag[i];
    p = z;
    double rz = dot(res, z);
    for (int it = 0; it < maxIter; ++it) {
        if (std::sqrt(dot(res, res)) < 1e-9 * r0) break;
        applyK(g, w, mu, p, Ap);
        const double pAp = dot(p, Ap);
        if (!(pAp > 0.0)) break;
        const double alpha = rz / pAp;
        for (size_t i = 0; i < g.n; ++i) {
            x[i] += alpha * p[i];
            res[i] -= alpha * Ap[i];
        }
        for (size_t i = 0; i < g.n; ++i) z[i] = res[i] / diag[i];
        const double rzNew = dot(res, z);
        const double beta = rzNew / rz;
        rz = rzNew;
        for (size_t i = 0; i < g.n; ++i) p[i] = z[i] + beta * p[i];
    }
}

double mnorm(const Graph& g, const Vec& x) {
    double s = 0.0;
    for (size_t i = 0; i < g.n; ++i) s += g.mass[i] * x[i] * x[i];
    return std::sqrt(s);
}

double mdot(const Graph& g, const Vec& x, const Vec& y) {
    double s = 0.0;
    for (size_t i = 0; i < g.n; ++i) s += g.mass[i] * x[i] * y[i];
    return s;
}

// x made M-orthogonal to every vector in `basis` (each M-unit), then M-unit; false when nothing is left.
bool orthonormalise(const Graph& g, const std::vector<Vec>& basis, Vec& x) {
    for (int pass = 0; pass < 2; ++pass)
        for (const Vec& u : basis) {
            const double c = mdot(g, u, x);
            for (size_t i = 0; i < g.n; ++i) x[i] -= c * u[i];
        }
    const double len = mnorm(g, x);
    if (!(len > 1e-12)) return false;
    for (double& v : x) v /= len;
    return true;
}

// Dense r x r solve (Gaussian elimination with pivoting): S lambda = b.
bool solveSmall(std::vector<Vec> S, Vec b, Vec& out) {
    const size_t r = b.size();
    for (size_t c = 0; c < r; ++c) {
        size_t piv = c;
        for (size_t i = c + 1; i < r; ++i)
            if (std::fabs(S[i][c]) > std::fabs(S[piv][c])) piv = i;
        if (std::fabs(S[piv][c]) < 1e-300) return false;
        std::swap(S[c], S[piv]);
        std::swap(b[c], b[piv]);
        for (size_t i = c + 1; i < r; ++i) {
            const double f = S[i][c] / S[c][c];
            for (size_t j = c; j < r; ++j) S[i][j] -= f * S[c][j];
            b[i] -= f * b[c];
        }
    }
    out.assign(r, 0.0);
    for (size_t c = r; c-- > 0;) {
        double s = b[c];
        for (size_t j = c + 1; j < r; ++j) s -= S[c][j] * out[j];
        out[c] = s / S[c][c];
    }
    return true;
}

Graph graphOf(const RigidFracture& f) {
    Graph g;
    g.n = f.chunks.size();
    g.mass.resize(g.n);
    double total = 0.0;
    for (size_t i = 0; i < g.n; ++i) total += double(std::max(f.chunks[i].volume, 1e-9f));
    for (size_t i = 0; i < g.n; ++i) g.mass[i] = double(std::max(f.chunks[i].volume, 1e-9f)) / total; // sums to 1
    double areaSum = 0.0;
    for (const RigidFracture::Bond& b : f.bonds) areaSum += double(b.area);
    const double areaScale = areaSum > 0.0 ? double(f.bonds.size()) / areaSum : 1.0;
    for (const RigidFracture::Bond& b : f.bonds) {
        if (b.a >= g.n || b.b >= g.n || b.a == b.b) continue;
        g.a.push_back(b.a);
        g.b.push_back(b.b);
        const double area = std::max(double(b.area), 1e-9) * areaScale; // about 1 for a typical bond
        g.area.push_back(area);
        const double dist = std::max(double(glm::length(f.chunks[b.a].centre - f.chunks[b.b].centre)), 1e-4);
        g.cot.push_back(area / dist);
    }
    return g;
}

} // namespace

void computeFractureModes(RigidFracture& fracture, const FractureModeOptions& options) {
    fracture.modes.clear();
    const Graph g = graphOf(fracture);
    if (g.n < 3 || g.a.empty()) return;
    const int k = std::clamp(options.count, 1, int(g.n) - 1);
    // The plain shift of the whole object (the constant): every mode is M-orthogonal to it.
    std::vector<Vec> basis;
    basis.emplace_back(g.n, 1.0);
    orthonormalise(g, {}, basis[0]);
    // Starting guesses: the Laplacian's lowest eigenvectors (Sellán §3.2, after Brandt and Hildebrandt 2017), by
    // inverse subspace iteration with deterministic starts.
    double cotMean = 0.0;
    for (double c : g.cot) cotMean += c;
    cotMean /= double(g.cot.size());
    const double mu = 1e-6 * cotMean * double(g.n); // keeps L + mu M invertible; the constant is projected out anyway
    std::vector<Vec> guess(size_t(k), Vec(g.n));
    for (int m = 0; m < k; ++m)
        for (size_t i = 0; i < g.n; ++i) {
            const glm::vec3 c = fracture.chunks[i].centre;
            guess[size_t(m)][i] = std::sin(double(c.x) * (1.7 + 0.9 * m) + double(c.y) * (2.3 + 0.7 * m) + double(c.z) * (1.1 + 1.3 * m) + 0.5 * m);
        }
    for (int round = 0; round < 25; ++round) {
        std::vector<Vec> done = basis;
        for (int m = 0; m < k; ++m) {
            Vec rhs(g.n), x = guess[size_t(m)];
            for (size_t i = 0; i < g.n; ++i) rhs[i] = g.mass[i] * guess[size_t(m)][i];
            solveK(g, g.cot, mu, rhs, x, 200);
            if (!orthonormalise(g, done, x)) x = guess[size_t(m)];
            guess[size_t(m)] = x;
            done.push_back(x);
        }
    }
    // Each mode in turn (Algorithm 1): min sum_e area_e |v_a - v_b| subject to c^T M v = 1 and v M-orthogonal to the
    // modes before it, then c <- v / |v|_M, until it settles. The l1 term is reweighted least squares (one reweighting
    // per round): weight area / max(|v_a - v_b|, eta), so faults sharpen to a few bonds as the rounds go on.
    std::vector<Vec> Z; // warm starts for the constraint solves
    for (int m = 0; m < k; ++m) {
        Vec c = guess[size_t(m)];
        if (!orthonormalise(g, basis, c)) break;
        Vec w = g.cot;
        Vec v = c;
        for (int it = 0; it < std::max(1, options.iterations); ++it) {
            // Rows of the constraint matrix A: (M c)^T, then (M u)^T for every earlier mode and the constant.
            std::vector<Vec> rows;
            rows.reserve(basis.size() + 1);
            Vec mc(g.n);
            for (size_t i = 0; i < g.n; ++i) mc[i] = g.mass[i] * c[i];
            rows.push_back(mc);
            for (const Vec& u : basis) {
                Vec mu_(g.n);
                for (size_t i = 0; i < g.n; ++i) mu_[i] = g.mass[i] * u[i];
                rows.push_back(mu_);
            }
            const size_t r = rows.size();
            if (Z.size() < r) Z.resize(r);
            for (size_t j = 0; j < r; ++j) solveK(g, w, mu, rows[j], Z[j]);
            std::vector<Vec> S(r, Vec(r, 0.0));
            for (size_t i = 0; i < r; ++i)
                for (size_t j = 0; j < r; ++j) S[i][j] = dot(rows[i], Z[j]);
            Vec rhs(r, 0.0), lambda;
            rhs[0] = 1.0;
            if (!solveSmall(S, rhs, lambda)) break;
            v.assign(g.n, 0.0);
            for (size_t j = 0; j < r; ++j)
                for (size_t i = 0; i < g.n; ++i) v[i] += lambda[j] * Z[j][i];
            // Reweight for the l1 norm.
            double jumpMax = 0.0;
            for (size_t e = 0; e < g.a.size(); ++e) jumpMax = std::max(jumpMax, std::fabs(v[g.a[e]] - v[g.b[e]]));
            const double eta = 1e-4 * std::max(jumpMax, 1e-12);
            for (size_t e = 0; e < g.a.size(); ++e) w[e] = g.area[e] / std::max(std::fabs(v[g.a[e]] - v[g.b[e]]), eta);
            Vec next = v;
            const double len = mnorm(g, next);
            if (!(len > 1e-12)) break;
            for (double& x : next) x /= len;
            double change = 0.0;
            for (size_t i = 0; i < g.n; ++i) change += g.mass[i] * (next[i] - c[i]) * (next[i] - c[i]);
            c = next;
            if (it > 2 && std::sqrt(change) < double(options.tolerance)) break;
        }
        if (!orthonormalise(g, basis, c)) break;
        basis.push_back(c);
    }
    // How readily each mode breaks (ours): the area it cuts against the size of the smaller part it cuts off
    // (area / mass^(2/3), a Cheeger-like ratio: cutting a thin shaft in two is easy, chipping a sliver off or
    // splitting a thick block is not). Each mode is stored times (cheapest ratio / its ratio), so a projected hit
    // gives the soft modes most of it (squared: the mode is on both sides of the projection).
    std::vector<double> ratio;
    for (size_t m = 1; m < basis.size(); ++m) {
        const Vec& u = basis[m];
        double most = 0.0;
        for (size_t e = 0; e < g.a.size(); ++e) most = std::max(most, std::fabs(u[g.a[e]] - u[g.b[e]]));
        std::vector<uint32_t> root(g.n);
        for (uint32_t i = 0; i < g.n; ++i) root[i] = i;
        auto find = [&](uint32_t x) {
            while (root[x] != x) x = root[x] = root[root[x]];
            return x;
        };
        double cut = 0.0;
        for (size_t e = 0; e < g.a.size(); ++e) {
            if (std::fabs(u[g.a[e]] - u[g.b[e]]) > 0.1 * most) cut += g.area[e];
            else root[find(g.a[e])] = find(g.b[e]);
        }
        std::vector<double> part(g.n, 0.0);
        for (uint32_t i = 0; i < g.n; ++i) part[find(i)] += g.mass[i];
        std::sort(part.begin(), part.end(), std::greater<>());
        const double smaller = std::max(part.size() > 1 ? part[1] : 0.0, 1e-6);
        ratio.push_back(std::max(cut, 1e-9) / std::pow(smaller, 2.0 / 3.0));
    }
    if (ratio.empty()) return;
    const double softest = *std::min_element(ratio.begin(), ratio.end());
    for (size_t m = 0; m < ratio.size(); ++m) {
        const double scale = softest / ratio[m];
        std::vector<float> mode(g.n);
        for (size_t i = 0; i < g.n; ++i) mode[i] = float(basis[m + 1][i] * scale);
        fracture.modes.push_back(std::move(mode));
    }
}

std::vector<float> projectFractureImpact(const RigidFracture& f, const glm::vec3& point, float radius) {
    if (f.modes.empty() || f.modes[0].size() != f.chunks.size()) return {};
    const size_t n = f.chunks.size();
    double total = 0.0;
    for (const RigidFracture::Chunk& c : f.chunks) total += double(std::max(c.volume, 1e-9f));
    // The hit smeared over the pieces (eq. 19: a Gaussian round the point), weighted by mass (M g).
    const double r = std::max(double(radius), 1e-3);
    std::vector<double> mg(n);
    for (size_t i = 0; i < n; ++i) {
        const double d = double(glm::length(f.chunks[i].centre - point));
        mg[i] = double(std::max(f.chunks[i].volume, 1e-9f)) / total * std::exp(-0.5 * d * d / (r * r));
    }
    // w* = sum_i U_i (U_i^T M g) (eq. 20); the modes are stored scaled by how readily they break
    // (computeFractureModes), so the soft ones take most of the hit.
    std::vector<float> out(n, 0.0f);
    for (const std::vector<float>& u : f.modes) {
        double coeff = 0.0;
        for (size_t i = 0; i < n; ++i) coeff += double(u[i]) * mg[i];
        for (size_t i = 0; i < n; ++i) out[i] += float(coeff * double(u[i]));
    }
    return out;
}

std::vector<float> fractureModeJumps(const RigidFracture& f, const glm::vec3& point, float radius) {
    const std::vector<float> w = projectFractureImpact(f, point, radius);
    if (w.empty()) return {};
    std::vector<float> jump(f.bonds.size(), 0.0f);
    float most = 0.0f;
    for (size_t k = 0; k < f.bonds.size(); ++k) {
        const RigidFracture::Bond& b = f.bonds[k];
        if (b.a >= w.size() || b.b >= w.size()) continue;
        jump[k] = std::fabs(w[b.a] - w[b.b]);
        most = std::max(most, jump[k]);
    }
    if (!(most > 0.0f)) return jump;
    for (float& j : jump) j /= most;
    return jump;
}

} // namespace khy
