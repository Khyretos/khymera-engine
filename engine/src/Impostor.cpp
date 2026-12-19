#include "khy/Impostor.h"
#include "AssetImage.h"
#include "khy/Isolation.h"

#include "khy/Index.h"

#include <nlohmann/json.hpp>
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <system_error>

namespace khy {

glm::vec3 impostorFrameDirection(int i, int j, int frames) {
    const float n = static_cast<float>(std::max(2, frames) - 1);
    const glm::vec2 q = glm::vec2(static_cast<float>(i), static_cast<float>(j)) / n * 2.0f - 1.0f;
    const glm::vec2 p((q.x + q.y) * 0.5f, (q.x - q.y) * 0.5f);
    const float y = std::max(0.0f, 1.0f - std::abs(p.x) - std::abs(p.y));
    return glm::normalize(glm::vec3(p.x, y, p.y));
}

glm::ivec2 impostorFrameFor(const glm::vec3& towardsCamera, int frames) {
    glm::vec3 d = towardsCamera;
    d.y = std::max(d.y, 0.0f); // from below: the horizon's frames
    const float sum = std::abs(d.x) + std::abs(d.y) + std::abs(d.z);
    if (sum < 1e-12f) return { (frames - 1) / 2, (frames - 1) / 2 };
    const glm::vec2 p(d.x / sum, d.z / sum);
    const glm::vec2 uv = glm::vec2(p.x + p.y, p.x - p.y) * 0.5f + 0.5f;
    const float n = static_cast<float>(std::max(2, frames) - 1);
    return glm::clamp(glm::ivec2(glm::round(uv * n)), glm::ivec2(0), glm::ivec2(frames - 1));
}

ImpostorBlend impostorBlendFor(const glm::vec3& towardsCamera, int frames) {
    // As impostorFrameFor, before the rounding: the continuous place on the grid (impostor_card.vert's frameGrid).
    const float n = static_cast<float>(std::max(2, frames) - 1);
    glm::vec3 d = towardsCamera;
    d.y = std::max(d.y, 0.0f);
    const float sum = std::abs(d.x) + std::abs(d.y) + std::abs(d.z);
    glm::vec2 g(n * 0.5f);
    if (sum >= 1e-12f) {
        const glm::vec2 p(d.x / sum, d.z / sum);
        g = glm::clamp((glm::vec2(p.x + p.y, p.x - p.y) * 0.5f + 0.5f) * n, glm::vec2(0.0f), glm::vec2(n));
    }
    const glm::ivec2 last(std::max(0, frames - 1));
    const glm::ivec2 b = glm::min(glm::ivec2(glm::floor(g)), glm::max(last - 1, glm::ivec2(0)));
    const glm::vec2 t = glm::clamp(g - glm::vec2(b), glm::vec2(0.0f), glm::vec2(1.0f));
    ImpostorBlend out;
    if (t.x + t.y <= 1.0f) {
        out.frame[0] = b;
        out.frame[1] = b + glm::ivec2(1, 0);
        out.frame[2] = b + glm::ivec2(0, 1);
        out.weight = { 1.0f - t.x - t.y, t.x, t.y };
    } else {
        out.frame[0] = b + glm::ivec2(1, 1);
        out.frame[1] = b + glm::ivec2(0, 1);
        out.frame[2] = b + glm::ivec2(1, 0);
        out.weight = { t.x + t.y - 1.0f, 1.0f - t.x, 1.0f - t.y };
    }
    for (glm::ivec2& f : out.frame) f = glm::clamp(f, glm::ivec2(0), last);
    return out;
}

void impostorFrameBasis(const glm::vec3& d, glm::vec3& right, glm::vec3& up) {
    const glm::vec3 ref = std::abs(d.y) > 0.999f ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    right = glm::normalize(glm::cross(ref, d));
    up = glm::cross(d, right);
}

namespace {

float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float toSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}
uint8_t byte(float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    // Nearest texel, repeating: (linear colour, alpha).
    glm::vec4 at(glm::vec2 uv) const {
        if (w <= 0) return glm::vec4(1.0f);
        uv -= glm::floor(uv);
        const int x = std::min(w - 1, static_cast<int>(uv.x * static_cast<float>(w))), y = std::min(h - 1, static_cast<int>(uv.y * static_cast<float>(h)));
        const uint8_t* p = &rgba[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        return { toLinear(static_cast<float>(p[0]) / 255.0f), toLinear(static_cast<float>(p[1]) / 255.0f), toLinear(static_cast<float>(p[2]) / 255.0f), static_cast<float>(p[3]) / 255.0f };
    }
};

Image loadImage(const std::string& path) {
    Image img;
    if (path.empty()) return img;
    int c = 0;
    std::unique_ptr<stbi_uc, void (*)(void*)> px(loadAssetImage(path, &img.w, &img.h, &c, 4), stbi_image_free);
    if (!px) {
        img.w = img.h = 0;
        return img;
    }
    img.rgba.assign(px.get(), px.get() + static_cast<size_t>(img.w) * static_cast<size_t>(img.h) * 4);
    return img;
}

struct Sample {
    float depth = -1e30f;
    glm::vec3 color{ 0.0f }, normal{ 0.0f };
    bool hit = false;
};

} // namespace

ImpostorAtlas bakeImpostor(const ModelData& model, const ImpostorBakeOptions& options) {
    ImpostorAtlas a;
    a.frames = std::clamp(options.frames, 2, 32);
    a.frameSize = std::clamp(options.frameSize, 8, 1024);
    const int ss = std::clamp(options.supersample, 1, 4), S = a.frameSize * ss;
    a.centre = 0.5f * (model.boundsMin + model.boundsMax);
    a.radius = std::max(1e-4f, 0.5f * glm::length(model.boundsMax - model.boundsMin));
    const size_t side = static_cast<size_t>(a.size());
    a.albedo.assign(side * side * 4, 0);
    a.normal.assign(side * side * 4, 0);

    std::vector<Image> images(model.materials.size());
    for (size_t m = 0; m < model.materials.size(); ++m) images[m] = loadImage(model.materials[m].albedoTexture);
    {
        std::vector<char> used(model.materials.size(), 0);
        for (const ModelMesh& mesh : model.meshes)
            if (!mesh.skinned && mesh.material < used.size()) used[mesh.material] = 1;
        for (size_t m = 0; m < used.size(); ++m)
            if (used[m]) ++(images[m].w > 0 ? a.texturedMaterials : a.plainMaterials);
    }

    std::vector<Sample> samples(static_cast<size_t>(S) * static_cast<size_t>(S));
    for (int fj = 0; fj < a.frames; ++fj)
        for (int fi = 0; fi < a.frames; ++fi) {
            const glm::vec3 d = impostorFrameDirection(fi, fj, a.frames);
            glm::vec3 right, up;
            impostorFrameBasis(d, right, up);
            std::fill(samples.begin(), samples.end(), Sample{});
            for (const ModelMesh& mesh : model.meshes) {
                if (mesh.skinned) continue;
                const ModelMaterial* mat = mesh.material < model.materials.size() ? &model.materials[mesh.material] : nullptr;
                const Image* img = mat ? &images[mesh.material] : nullptr;
                const glm::vec3 base = mat ? glm::vec3(toLinear(mat->baseColor.r), toLinear(mat->baseColor.g), toLinear(mat->baseColor.b)) : glm::vec3(0.8f);
                for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
                    const ModelVertex* v[3];
                    glm::vec3 s[3];
                    bool ok = true;
                    for (int k = 0; k < 3; ++k) {
                        const uint32_t idx = mesh.indices[t + static_cast<size_t>(k)];
                        if (idx >= mesh.vertices.size()) { ok = false; break; }
                        v[k] = &mesh.vertices[idx];
                        const glm::vec3 r = v[k]->position - a.centre;
                        // Card pixels (row 0 at the top) and depth towards the camera.
                        s[k] = { (glm::dot(r, right) / a.radius * 0.5f + 0.5f) * static_cast<float>(S), (0.5f - glm::dot(r, up) / a.radius * 0.5f) * static_cast<float>(S),
                                 glm::dot(r, d) };
                    }
                    if (!ok) continue;
                    const float area = (s[1].x - s[0].x) * (s[2].y - s[0].y) - (s[2].x - s[0].x) * (s[1].y - s[0].y);
                    if (std::abs(area) < 1e-12f) continue;
                    const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ s[0].x, s[1].x, s[2].x })))),
                              x1 = std::min(S - 1, static_cast<int>(std::ceil(std::max({ s[0].x, s[1].x, s[2].x })))),
                              y0 = std::max(0, static_cast<int>(std::floor(std::min({ s[0].y, s[1].y, s[2].y })))),
                              y1 = std::min(S - 1, static_cast<int>(std::ceil(std::max({ s[0].y, s[1].y, s[2].y }))));
                    for (int y = y0; y <= y1; ++y)
                        for (int x = x0; x <= x1; ++x) {
                            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                            const float w0 = ((s[1].x - px) * (s[2].y - py) - (s[2].x - px) * (s[1].y - py)) / area;
                            const float w1 = ((s[2].x - px) * (s[0].y - py) - (s[0].x - px) * (s[2].y - py)) / area;
                            const float w2 = 1.0f - w0 - w1;
                            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                            const float depth = w0 * s[0].z + w1 * s[1].z + w2 * s[2].z;
                            Sample& out = samples[static_cast<size_t>(y) * static_cast<size_t>(S) + static_cast<size_t>(x)];
                            if (out.hit && depth <= out.depth) continue;
                            const glm::vec2 uv = w0 * v[0]->uv + w1 * v[1]->uv + w2 * v[2]->uv;
                            const glm::vec4 texel = img ? img->at(uv) : glm::vec4(1.0f);
                            if (texel.a < 0.5f) continue; // cut-out cards (leaves): not there, as model.frag
                            glm::vec3 n = w0 * v[0]->normal + w1 * v[1]->normal + w2 * v[2]->normal;
                            const float len = glm::length(n);
                            n = len > 1e-8f ? n / len : d;
                            if (glm::dot(n, d) < 0.0f) n = -n; // a two-sided card's back, as seen
                            out = { depth, base * glm::vec3(texel), n, true };
                        }
                }
            }
            // Down to frame pixels: coverage, and the average of the covered samples.
            for (int y = 0; y < a.frameSize; ++y)
                for (int x = 0; x < a.frameSize; ++x) {
                    glm::vec3 c(0.0f), n(0.0f);
                    float depth = -1e30f; // the nearest covered sample's, towards the camera (G894: the card's parallax)
                    int hits = 0;
                    for (int sy = 0; sy < ss; ++sy)
                        for (int sx = 0; sx < ss; ++sx) {
                            const Sample& smp = samples[static_cast<size_t>(y * ss + sy) * static_cast<size_t>(S) + static_cast<size_t>(x * ss + sx)];
                            if (!smp.hit) continue;
                            c += smp.color;
                            n += smp.normal;
                            depth = std::max(depth, smp.depth);
                            ++hits;
                        }
                    const size_t o = ((static_cast<size_t>(fj * a.frameSize + y)) * side + static_cast<size_t>(fi * a.frameSize + x)) * 4;
                    if (!hits) continue;
                    c /= static_cast<float>(hits);
                    n = glm::length(n) > 1e-8f ? glm::normalize(n) : d;
                    a.albedo[o] = byte(toSrgb(c.r));
                    a.albedo[o + 1] = byte(toSrgb(c.g));
                    a.albedo[o + 2] = byte(toSrgb(c.b));
                    a.albedo[o + 3] = byte(static_cast<float>(hits) / static_cast<float>(ss * ss));
                    a.normal[o] = byte(n.x * 0.5f + 0.5f);
                    a.normal[o + 1] = byte(n.y * 0.5f + 0.5f);
                    a.normal[o + 2] = byte(n.z * 0.5f + 0.5f);
                    // G894: depth towards the camera, -radius..radius as 1..255 (0 stays "not covered").
                    a.normal[o + 3] = static_cast<uint8_t>(1 + std::lround(std::clamp(depth / a.radius * 0.5f + 0.5f, 0.0f, 1.0f) * 254.0f));
                }
            // Spread colour and normal past the silhouette (inside the frame), so filtering never pulls in black.
            const int fs = a.frameSize;
            std::vector<uint8_t> filled(static_cast<size_t>(fs) * static_cast<size_t>(fs));
            for (int y = 0; y < fs; ++y)
                for (int x = 0; x < fs; ++x)
                    filled[toIndex(y * fs + x)] = a.normal[((static_cast<size_t>(fj * fs + y)) * side + static_cast<size_t>(fi * fs + x)) * 4 + 3] != 0;
            for (int pass = 0; pass < std::max(0, options.dilate); ++pass) {
                std::vector<uint8_t> next = filled;
                for (int y = 0; y < fs; ++y)
                    for (int x = 0; x < fs; ++x) {
                        if (filled[toIndex(y * fs + x)]) continue;
                        for (const glm::ivec2 o : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                            const int nx = x + o.x, ny = y + o.y;
                            if (nx < 0 || ny < 0 || nx >= fs || ny >= fs || !filled[toIndex(ny * fs + nx)]) continue;
                            const size_t dst = ((static_cast<size_t>(fj * fs + y)) * side + static_cast<size_t>(fi * fs + x)) * 4;
                            const size_t src = ((static_cast<size_t>(fj * fs + ny)) * side + static_cast<size_t>(fi * fs + nx)) * 4;
                            for (int k = 0; k < 3; ++k) {
                                a.albedo[dst + static_cast<size_t>(k)] = a.albedo[src + static_cast<size_t>(k)];
                                a.normal[dst + static_cast<size_t>(k)] = a.normal[src + static_cast<size_t>(k)];
                            }
                            next[toIndex(y * fs + x)] = 1; // alpha stays 0: still not covered
                            break;
                        }
                    }
                filled.swap(next);
            }
        }
    return a;
}

bool saveImpostor(const ImpostorAtlas& a, const std::filesystem::path& base, std::string* error) {
    const int n = a.size();
    const std::string colour = base.string() + ".impostor.png", normals = base.string() + ".impostor_normal.png";
    if (n <= 0 || !khy::isolation::checkWrite(colour) || !khy::isolation::checkWrite(normals) || !stbi_write_png(colour.c_str(), n, n, 4, a.albedo.data(), n * 4) || !stbi_write_png(normals.c_str(), n, n, 4, a.normal.data(), n * 4)) {
        if (error) *error = "can't write " + colour;
        return false;
    }
    nlohmann::json j = { { "kind", "khy.impostor" },
                               { "version", 1 },
                               { "frames", a.frames },
                               { "frameSize", a.frameSize },
                               { "centre", { a.centre.x, a.centre.y, a.centre.z } },
                               { "radius", a.radius },
                               { "texturedMaterials", a.texturedMaterials },
                               { "depth", true }, // G894: normal.a is depth towards the camera (1..255), not a flat 255
                               { "plainMaterials", a.plainMaterials },
                               { "albedo", std::filesystem::path(colour).filename().string() },
                               { "normal", std::filesystem::path(normals).filename().string() } };
    if (a.switchAt > 0.0f) j["switchAt"] = a.switchAt; // G487: the card's own switch (a baked house's)
    khy::isolation::ofstream out(base.string() + ".impostor.json");
    out << j.dump(2) << "\n";
    if (!out) {
        if (error) *error = "can't write " + base.string() + ".impostor.json";
        return false;
    }
    return true;
}

std::vector<float> impostorSwitches(const std::vector<float>& levels, float engineSize, float own) {
    std::vector<float> out = levels;
    if (own > 0.0f) {
        const float at = std::clamp(own, 0.001f, 0.2f);
        for (float& level : out) level = std::max(level, at); // a level under the card's size: stepped over
        out.push_back(at);
        return out;
    }
    out.push_back(std::min(levels.empty() ? 1.0f : levels.back() * 0.9f, engineSize));
    return out;
}

std::string impostorName(const std::filesystem::path& modelFile) {
    const std::string stem = modelFile.stem().string();
    std::vector<std::string> parts;
    for (const std::filesystem::path& p : modelFile.parent_path())
        if (!p.empty() && p != "/" && p != "\\") parts.push_back(p.string());
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        std::string low = parts[i];
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (low == "synty") return parts[i + 1] + "__" + stem; // the folder after synty is the pack
    }
    return stem;
}

bool impostorMatchesModel(const ImpostorFiles& card, const ModelData& model) {
    const glm::vec3 centre = 0.5f * (model.boundsMin + model.boundsMax);
    const float radius = std::max(1e-4f, 0.5f * glm::length(model.boundsMax - model.boundsMin));
    return std::abs(radius - card.radius) <= 0.02f * radius + 1e-3f && glm::length(centre - card.centre) <= 0.02f * radius + 1e-3f;
}

std::optional<ImpostorFiles> findImpostor(const std::filesystem::path& modelFile, const std::vector<std::filesystem::path>& dirs) {
    std::vector<std::filesystem::path> where = dirs;
    where.push_back(modelFile.parent_path());
    const std::string plain = modelFile.stem().string(), keyed = impostorName(modelFile);
    std::vector<std::string> stems = { keyed };
    if (plain != keyed) stems.push_back(plain); // a card baked before the pack was in the name (ModelModule checks its bounds)
    std::error_code ec;
    for (const std::filesystem::path& dir : where)
      for (const std::string& stem : stems) {
        const std::filesystem::path meta = dir / (stem + ".impostor.json");
        if (!std::filesystem::is_regular_file(meta, ec)) continue;
        try {
            isolation::ifstream in(meta);
            const nlohmann::json j = nlohmann::json::parse(in);
            if (j.value("kind", "") != "khy.impostor" || j.value("version", 0) != 1) continue;
            ImpostorFiles f;
            f.frames = j.at("frames").get<int>();
            f.frameSize = j.at("frameSize").get<int>();
            const auto& c = j.at("centre");
            f.centre = { c.at(0).get<float>(), c.at(1).get<float>(), c.at(2).get<float>() };
            f.radius = j.at("radius").get<float>();
            f.texturedMaterials = j.value("texturedMaterials", -1);
            f.depth = j.value("depth", false);
            f.switchAt = j.value("switchAt", 0.0f);
            f.albedo = dir / j.at("albedo").get<std::string>();
            f.normal = dir / j.at("normal").get<std::string>();
            if (f.frames < 2 || f.frameSize < 1 || !(f.radius > 0.0f) || !std::filesystem::is_regular_file(f.albedo, ec) ||
                !std::filesystem::is_regular_file(f.normal, ec))
                continue;
            return f;
        } catch (const std::exception&) {
            continue; // not one of ours, or broken: the model draws without an impostor
        }
    }
    return std::nullopt;
}

} // namespace khy
