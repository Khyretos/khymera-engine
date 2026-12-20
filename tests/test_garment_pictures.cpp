#include "khy/AnimRig.h"
#include "khy/BodyProxies.h"
#include "khy/Garment.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// The proof pictures of the garment rows on a UBC body (G712 posed and measured, G714 waistband held, G715 layers,
// G717 sewn again all at once, G729 covered triangles left out): each row's old way and new way side by side, sewn on
// one build, drawn by a small software rasteriser (no GPU, no window). Written only when asked:
//
//   KHY_WRITE_GARMENT_PICTURES=<folder> khy_tests --gtest_filter=GarmentPictures.*
//   KHY_GARMENT_BODY=<a UBC body .fbx>   (default: the UBC woman in assets/bodies/ubc_female; the man comes from the
//                                          Universal Base Characters pack, which is not in the repository)
//
// One PNG per row, <row>-<body>.png: the left column is the old way (reddish background), the right the new way
// (greenish); the top row seen from the front, the bottom from the body's left side (G729: the shirt alone, front).
// The numbers each row is judged by are printed.

namespace {

namespace fs = std::filesystem;

struct Mesh {
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    glm::vec3 colour{ 0.8f };
};

struct Scene {
    std::vector<Mesh> meshes;
    std::vector<std::pair<glm::vec3, glm::vec3>> redLines; // open stitches, drawn over everything
};

// view 0: from the front (+Z), the body's left on the right of the picture. view 1: from the body's left (+X).
glm::vec3 viewOf(const glm::vec3& v, int view) { return view == 0 ? v : glm::vec3(-v.z, v.y, v.x); }

struct Frame {
    glm::vec2 centre{ 0.0f };
    float pixelsPerMetre = 100.0f;
};

struct Canvas {
    int w, h;
    std::vector<float> depth;
    std::vector<glm::vec3> colour;
    Canvas(int width, int height, const glm::vec3& background)
        : w(width), h(height), depth(size_t(width) * size_t(height), -1e9f), colour(depth.size(), background) {}
    glm::vec3 screen(const glm::vec3& v, int view, const Frame& f) const {
        const glm::vec3 s = viewOf(v, view);
        return { 0.5f * float(w) + (s.x - f.centre.x) * f.pixelsPerMetre, 0.5f * float(h) - (s.y - f.centre.y) * f.pixelsPerMetre, s.z };
    }
};

void triangle(Canvas& c, const glm::vec3 p[3], const glm::vec3 n[3], const glm::vec3& base) {
    const float minX = std::min({ p[0].x, p[1].x, p[2].x }), maxX = std::max({ p[0].x, p[1].x, p[2].x });
    const float minY = std::min({ p[0].y, p[1].y, p[2].y }), maxY = std::max({ p[0].y, p[1].y, p[2].y });
    const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
    if (std::abs(area) < 1e-9f) return;
    const glm::vec3 light = glm::normalize(glm::vec3(-0.45f, 0.55f, 0.7f));
    for (int y = std::max(0, int(std::floor(minY))); y <= std::min(c.h - 1, int(std::ceil(maxY))); ++y)
        for (int x = std::max(0, int(std::floor(minX))); x <= std::min(c.w - 1, int(std::ceil(maxX))); ++x) {
            const float fx = float(x) + 0.5f, fy = float(y) + 0.5f;
            const float w0 = ((p[1].x - fx) * (p[2].y - fy) - (p[2].x - fx) * (p[1].y - fy)) / area;
            const float w1 = ((p[2].x - fx) * (p[0].y - fy) - (p[0].x - fx) * (p[2].y - fy)) / area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            const float z = w0 * p[0].z + w1 * p[1].z + w2 * p[2].z;
            float& d = c.depth[size_t(y) * size_t(c.w) + size_t(x)];
            if (z <= d) continue;
            d = z;
            glm::vec3 nrm = w0 * n[0] + w1 * n[1] + w2 * n[2];
            nrm = glm::length(nrm) > 1e-8f ? glm::normalize(nrm) : glm::vec3(0, 0, 1);
            if (nrm.z < 0.0f) nrm = -nrm; // the inside of a garment, seen through an opening
            const float lit = 0.38f + 0.62f * std::max(0.0f, glm::dot(nrm, light));
            c.colour[size_t(y) * size_t(c.w) + size_t(x)] = glm::min(base * lit, glm::vec3(1.0f));
        }
}

void draw(Canvas& c, const Mesh& m, int view, const Frame& f) {
    std::vector<glm::vec3> normals(m.positions.size(), glm::vec3(0.0f));
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const glm::vec3 &a = m.positions[m.indices[t]], &b = m.positions[m.indices[t + 1]], &d = m.positions[m.indices[t + 2]];
        const glm::vec3 n = glm::cross(b - a, d - a);
        for (int k = 0; k < 3; ++k) normals[m.indices[t + size_t(k)]] += n;
    }
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        glm::vec3 p[3], n[3];
        for (int k = 0; k < 3; ++k) {
            const uint32_t v = m.indices[t + size_t(k)];
            p[k] = c.screen(m.positions[v], view, f);
            n[k] = viewOf(normals[v], view);
        }
        triangle(c, p, n, m.colour);
    }
}

void redLine(Canvas& c, const glm::vec3& a, const glm::vec3& b, int view, const Frame& f, float radius) {
    const glm::vec3 sa = c.screen(a, view, f), sb = c.screen(b, view, f);
    const int steps = std::max(1, int(glm::length(glm::vec2(sb - sa)) / 0.5f));
    for (int i = 0; i <= steps; ++i) {
        const glm::vec2 s = glm::mix(glm::vec2(sa), glm::vec2(sb), float(i) / float(steps));
        for (int y = int(s.y - radius); y <= int(s.y + radius); ++y)
            for (int x = int(s.x - radius); x <= int(s.x + radius); ++x)
                if (x >= 0 && y >= 0 && x < c.w && y < c.h && glm::length(glm::vec2(float(x), float(y)) - s) <= radius)
                    c.colour[size_t(y) * size_t(c.w) + size_t(x)] = glm::vec3(0.9f, 0.05f, 0.05f);
    }
}

// The frame that shows every mesh of every scene in a cell, the same for both columns.
Frame frameFor(const std::vector<const Scene*>& scenes, int view, int cellW, int cellH) {
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const Scene* s : scenes)
        for (const Mesh& m : s->meshes)
            for (const glm::vec3& v : m.positions) {
                const glm::vec3 p = viewOf(v, view);
                lo = glm::min(lo, glm::vec2(p));
                hi = glm::max(hi, glm::vec2(p));
            }
    Frame f;
    f.centre = 0.5f * (lo + hi);
    const glm::vec2 size = glm::max(hi - lo, glm::vec2(0.1f));
    f.pixelsPerMetre = 0.92f * std::min(float(cellW) / size.x, float(cellH) / size.y);
    return f;
}

constexpr int kCellW = 300, kCellH = 450, kSuper = 2, kGap = 4;

// Two columns (old, new), two rows (`views`): one PNG.
bool writeRow(const fs::path& file, const Scene& before, const Scene& after, const int views[2], const Scene* bottomBefore = nullptr,
              const Scene* bottomAfter = nullptr) {
    const int W = 2 * kCellW + kGap, H = 2 * kCellH + kGap;
    std::vector<unsigned char> rgba(size_t(W) * size_t(H) * 4, 255);
    for (int row = 0; row < 2; ++row) {
        const Scene& b = row == 1 && bottomBefore ? *bottomBefore : before;
        const Scene& a = row == 1 && bottomAfter ? *bottomAfter : after;
        const Frame f = frameFor({ &b, &a }, views[row], kCellW * kSuper, kCellH * kSuper);
        for (int col = 0; col < 2; ++col) {
            const Scene& s = col == 0 ? b : a;
            Canvas c(kCellW * kSuper, kCellH * kSuper, col == 0 ? glm::vec3(0.94f, 0.88f, 0.88f) : glm::vec3(0.88f, 0.94f, 0.88f));
            for (const Mesh& m : s.meshes) draw(c, m, views[row], f);
            for (const auto& [p, q] : s.redLines) redLine(c, p, q, views[row], f, 1.5f * float(kSuper));
            for (int y = 0; y < kCellH; ++y)
                for (int x = 0; x < kCellW; ++x) {
                    glm::vec3 sum(0.0f);
                    for (int sy = 0; sy < kSuper; ++sy)
                        for (int sx = 0; sx < kSuper; ++sx) sum += c.colour[size_t(y * kSuper + sy) * size_t(c.w) + size_t(x * kSuper + sx)];
                    sum /= float(kSuper * kSuper);
                    unsigned char* px = &rgba[(size_t(row * (kCellH + kGap) + y) * size_t(W) + size_t(col * (kCellW + kGap) + x)) * 4];
                    for (int k = 0; k < 3; ++k) px[k] = static_cast<unsigned char>(std::lround(255.0f * std::clamp(sum[k], 0.0f, 1.0f)));
                }
        }
    }
    return stbi_write_png(file.string().c_str(), W, H, 4, rgba.data(), W * 4) != 0;
}

// A body in a pose, turned to face +Z (the garments' frame: khy::BodyMeasures).
struct Posed {
    const khy::ModelData* model = nullptr;
    glm::mat4 toWorld{ 1.0f };
    std::vector<glm::mat4> skin;
    khy::BodyMeasures measures;
    std::vector<khy::BodyProxy> proxies;
    Mesh mesh;
};

// dressed: the dressing pose, the body's own measures and the way it faces (G712); false: what the code did before G712
// with UAL/UBC bones it could not read: the rest pose, the default measures, and the body left facing -Z while the
// garment is cut facing +Z (the shirt goes on back to front).
Posed pose(const khy::ModelData& model, bool dressed) {
    Posed p;
    p.model = &model;
    const glm::vec3 f = khy::modelForward(model);
    if (dressed) p.toWorld = glm::rotate(glm::mat4(1.0f), -std::atan2(f.x, f.z), glm::vec3(0, 1, 0));
    std::vector<glm::mat4> locals;
    if (dressed) {
        locals = khy::dressingPose(model);
    } else {
        for (const khy::ModelBone& b : model.bones) locals.push_back(b.localRest);
    }
    p.skin = khy::computeSkinMatrices(model, locals);
    p.measures = dressed ? khy::measureBody(model, p.skin) : khy::BodyMeasures{};
    p.proxies = khy::fitBodyProxies(model);
    p.mesh.colour = glm::vec3(0.82f, 0.72f, 0.64f);
    for (const khy::ModelMesh& mm : model.meshes) {
        const uint32_t first = uint32_t(p.mesh.positions.size());
        for (const khy::ModelVertex& v : mm.vertices) {
            glm::vec4 at(v.position, 1.0f);
            if (mm.skinned) {
                glm::mat4 s(0.0f);
                for (int k = 0; k < 4; ++k)
                    if (v.weights[k] > 0.0f && v.joints[k] < p.skin.size()) s += v.weights[k] * p.skin[v.joints[k]];
                at = s * at;
            }
            p.mesh.positions.push_back(glm::vec3(p.toWorld * at));
        }
        for (uint32_t i : mm.indices) p.mesh.indices.push_back(first + i);
    }
    return p;
}

struct Sewn {
    khy::GarmentBuild build;
    std::vector<glm::vec3> positions;
    bool allAtOnce = false, held = false;
    float widest = 0.0f;
    std::vector<std::string> open;
    Mesh mesh(const glm::vec3& colour) const { return { positions, build.mesh.indices, colour }; }
};

// `inner`: garments already sewn on (inner layers first, khy::dressingOrder), there as cloth-only meshes for this one
// to lie over.
Sewn sew(const Posed& body, const khy::GarmentPattern& pattern, khy::SewOptions o, const std::vector<const Sewn*>& inner = {}) {
    Sewn s;
    s.build = khy::buildGarment(pattern, 0.02f);
    EXPECT_TRUE(s.build.problems.empty()) << pattern.name;
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    khy::BodyProxyColliders colliders;
    colliders.create(w, body.proxies, body.toWorld, body.skin);
    std::vector<khy::RigidWorld::BodyId> layers;
    for (const Sewn* under : inner) {
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Mesh;
        d.motion = khy::RigidWorld::Motion::Kinematic;
        d.clothOnly = true;
        d.points = under->positions;
        d.indices = under->build.mesh.indices;
        layers.push_back(w.add(d));
    }
    o.sewnAllAtOnce = &s.allAtOnce;
    o.heldTop = &s.held;
    o.problems = &s.open;
    s.positions = khy::sewGarment(w, s.build, o);
    s.widest = khy::widestStitch(s.build, s.positions);
    for (khy::RigidWorld::BodyId b : layers) w.remove(b);
    colliders.remove(w);
    return s;
}

std::vector<std::pair<glm::vec3, glm::vec3>> openStitchLines(const Sewn& s, float maxGap) {
    std::vector<std::pair<glm::vec3, glm::vec3>> out;
    for (const auto& [a, b] : s.build.stitches)
        if (glm::distance(s.positions[a], s.positions[b]) > maxGap) out.emplace_back(s.positions[a], s.positions[b]);
    return out;
}

float topOf(const std::vector<glm::vec3>& p) {
    float y = -1e30f;
    for (const glm::vec3& v : p) y = std::max(y, v.y);
    return y;
}

float bottomOf(const std::vector<glm::vec3>& p) {
    float y = 1e30f;
    for (const glm::vec3& v : p) y = std::min(y, v.y);
    return y;
}

const glm::vec3 kShirt(0.25f, 0.45f, 0.85f), kSkirt(0.25f, 0.65f, 0.35f), kJacket(0.95f, 0.55f, 0.15f);

} // namespace

TEST(GarmentPictures, BeforeAndAfterOnAUbcBody) {
    const char* dirEnv = std::getenv("KHY_WRITE_GARMENT_PICTURES");
    if (!dirEnv || !*dirEnv) GTEST_SKIP() << "set KHY_WRITE_GARMENT_PICTURES=<folder> to write the garment rows' pictures";
    const char* bodyEnv = std::getenv("KHY_GARMENT_BODY");
    const fs::path bodyFile = bodyEnv && *bodyEnv ? fs::path(bodyEnv) : fs::path(KHY_SOURCE_DIR) / "assets/bodies/ubc_female/Superhero_Female_FullBody.fbx";
    ASSERT_TRUE(fs::exists(bodyFile)) << bodyFile;
    const fs::path dir(dirEnv);
    fs::create_directories(dir);
    std::string tag = bodyFile.stem().string();
    for (char& ch : tag) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    const khy::ModelData model = khy::loadModel(bodyFile.string());
    ASSERT_TRUE(model.isSkinned()) << bodyFile;
    const Posed rest = pose(model, false), dressed = pose(model, true);
    const khy::BodyMeasures& m = dressed.measures;
    std::printf("body %s: %.2f m, shoulders %.2f m up, chest %.2f wide, hips at %.2f\n", bodyFile.filename().string().c_str(), double(m.height), double(m.shoulder.y),
                double(2.0f * m.chestHalfWidth), double(m.hipY));
    const int frontSide[2] = { 0, 1 };
    auto file = [&](const char* row) { return dir / (std::string(row) + "-" + tag + ".png"); };
    std::vector<fs::path> written;
    auto write = [&](const char* row, const Scene& b, const Scene& a, const int views[2], const Scene* bb = nullptr, const Scene* ba = nullptr) {
        const fs::path f = file(row);
        EXPECT_TRUE(writeRow(f, b, a, views, bb, ba)) << f;
        written.push_back(f);
    };

    // G712: the old way dressed the rest pose to the default measures; now the arms are turned out (dressingPose) and
    // the shirt and skirt are cut to this body (measureBody).
    {
        const khy::SewOptions o;
        const Sewn shirtB = sew(rest, khy::garmentTemplate("tshirt", rest.measures), o), skirtB = sew(rest, khy::garmentTemplate("skirt", rest.measures), o);
        const Sewn shirtA = sew(dressed, khy::garmentTemplate("tshirt", m), o), skirtA = sew(dressed, khy::garmentTemplate("skirt", m), o);
        std::printf("G712 before: rest pose, default measures: shirt hem %.2f m, skirt top %.2f m; after: dressing pose, measured: shirt hem %.2f m, skirt top %.2f m (hips %.2f)\n",
                    double(bottomOf(shirtB.positions)), double(topOf(skirtB.positions)), double(bottomOf(shirtA.positions)), double(topOf(skirtA.positions)), double(m.hipY));
        write("g712", { { rest.mesh, skirtB.mesh(kSkirt), shirtB.mesh(kShirt) }, {} }, { { dressed.mesh, skirtA.mesh(kSkirt), shirtA.mesh(kShirt) }, {} }, frontSide);
    }
    // G717: a shirt sewn shoulders first can leave a sleeve's seam open under a thin arm; now it is sewn again with every
    // seam at once and the tighter kept. No settle, so an open seam still shows: red lines join stitches over 20 mm apart.
    float widestBefore = 0.0f, widestAfter = 0.0f;
    {
        khy::SewOptions o;
        o.settle = 0.0f;
        o.retryAllAtOnce = false;
        const Sewn b = sew(dressed, khy::garmentTemplate("tshirt", m), o);
        o.retryAllAtOnce = true;
        const Sewn a = sew(dressed, khy::garmentTemplate("tshirt", m), o);
        widestBefore = b.widest;
        widestAfter = a.widest;
        std::printf("G717 before: top-down only, widest stitch %.1f mm, %zu open seam(s); after: widest %.1f mm (%s), %zu open seam(s)\n", double(1000.0f * b.widest),
                    b.open.size(), double(1000.0f * a.widest), a.allAtOnce ? "sewn again all at once" : "top-down was shut", a.open.size());
        for (const std::string& s : b.open) std::printf("  before: %s\n", s.c_str());
        for (const std::string& s : a.open) std::printf("  after: %s\n", s.c_str());
        write("g717", { { dressed.mesh, b.mesh(kShirt) }, openStitchLines(b, 0.02f) }, { { dressed.mesh, a.mesh(kShirt) }, openStitchLines(a, 0.02f) }, frontSide);
    }
    // G714: a skirt (nothing holds it up) settles for a second: the old way it may slide down; now its waistband is
    // held where it was sewn when it drops.
    {
        khy::SewOptions o;
        o.settle = 1.0f;
        o.holdIfFalls = false;
        const Sewn b = sew(dressed, khy::garmentTemplate("skirt", m), o);
        o.holdIfFalls = true;
        const Sewn a = sew(dressed, khy::garmentTemplate("skirt", m), o);
        std::printf("G714 before: waistband top after the settle %.3f m (free); after: %.3f m (%s); hips at %.2f m\n", double(topOf(b.positions)),
                    double(topOf(a.positions)), a.held ? "held" : "did not drop, not held", double(m.hipY));
        write("g714", { { dressed.mesh, b.mesh(kSkirt) }, {} }, { { dressed.mesh, a.mesh(kSkirt) }, {} }, frontSide);
    }
    // G715 and G729: a jacket over the shirt, the shirt sewn first and the jacket over it. The old way the jacket was cut
    // with a shirt's wear (its room and back); now with layer 2's.
    {
        const khy::SewOptions o;
        const khy::GarmentPattern shirtPattern = khy::garmentTemplate("tshirt", m);
        khy::GarmentPattern jacketOld = khy::garmentTemplate("tshirt", m), jacketNew = khy::garmentTemplate("tshirt", m, khy::garmentStyleForLayer(2));
        jacketOld.name = "jacket (a shirt's wear)";
        jacketNew.name = "jacket (layer 2 wear)";
        const std::vector<size_t> order = khy::dressingOrder({ jacketNew, shirtPattern });
        std::printf("G715 dressing order: %s first\n", order.front() == 1 ? "the shirt" : "the jacket");
        const Sewn shirt = sew(dressed, shirtPattern, o);
        const Sewn jb = sew(dressed, jacketOld, o, { &shirt }), ja = sew(dressed, jacketNew, o, { &shirt });
        const std::vector<uint8_t> coveredB = khy::coveredTriangles(shirt.positions, shirt.build.mesh.indices, jb.positions, jb.build.mesh.indices);
        const std::vector<uint8_t> coveredA = khy::coveredTriangles(shirt.positions, shirt.build.mesh.indices, ja.positions, ja.build.mesh.indices);
        const long nB = std::count(coveredB.begin(), coveredB.end(), 1), nA = std::count(coveredA.begin(), coveredA.end(), 1);
        std::printf("G715 before: jacket ease %.2f m, back %.2f m (a shirt's); after: ease %.2f m, back %.2f m (layer %d); shirt triangles under the jacket: %ld vs %ld of %zu\n",
                    double(jacketOld.wear.ease), double(jacketOld.wear.backDepth), double(jacketNew.wear.ease), double(jacketNew.wear.backDepth), jacketNew.wear.layer, nB, nA,
                    coveredA.size());
        write("g715", { { dressed.mesh, shirt.mesh(kShirt), jb.mesh(kJacket) }, {} }, { { dressed.mesh, shirt.mesh(kShirt), ja.mesh(kJacket) }, {} }, frontSide);
        // G729: the shirt's triangles the layer-2 jacket covers are left out of its drawing. Top: the outfit; bottom: the
        // shirt alone, from the front (the holes are what the jacket hides).
        Mesh shirtHidden = shirt.mesh(kShirt);
        shirtHidden.indices = khy::withoutTriangles(shirt.build.mesh.indices, coveredA);
        std::printf("G729 before: the shirt draws all %zu triangles under the jacket; after: %zu (%ld hidden)\n", shirt.build.mesh.indices.size() / 3,
                    shirtHidden.indices.size() / 3, nA);
        const Scene outfitB{ { dressed.mesh, shirt.mesh(kShirt), ja.mesh(kJacket) }, {} }, outfitA{ { dressed.mesh, shirtHidden, ja.mesh(kJacket) }, {} };
        const Scene aloneB{ { shirt.mesh(kShirt) }, {} }, aloneA{ { shirtHidden }, {} };
        const int frontFront[2] = { 0, 0 };
        write("g729", outfitB, outfitA, frontFront, &aloneB, &aloneA);
        EXPECT_GT(nA, 0) << "the jacket covers some of the shirt";
    }
    EXPECT_LE(widestAfter, widestBefore + 1e-4f) << "sewn again only to close tighter";
    for (const fs::path& f : written) {
        EXPECT_TRUE(fs::exists(f) && fs::file_size(f) > 1000) << f;
        std::printf("wrote %s\n", f.string().c_str());
    }
}
