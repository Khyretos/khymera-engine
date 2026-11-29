// Credit: see khy/AsepriteFile.h.
#include "khy/AsepriteFile.h"

#include <stb_image.h> // its zlib decoder (stbi_zlib_decode_buffer), for compressed cels

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace khy {

namespace {

// Little-endian reads that never pass the end: each says whether it could.
struct Reader {
    std::span<const uint8_t> b;
    size_t pos = 0;
    bool ok = true;

    bool has(size_t n) const { return ok && n <= b.size() - std::min(pos, b.size()); }
    // Marks the read as failed and gives back an empty value.
    template <class T> T fail() {
        ok = false;
        return T();
    }
    uint8_t u8() {
        if (!has(1)) return fail<uint8_t>();
        return b[pos++];
    }
    uint16_t u16() {
        if (!has(2)) return fail<uint16_t>();
        const uint16_t v = uint16_t(b[pos] | (b[pos + 1] << 8));
        pos += 2;
        return v;
    }
    int16_t s16() { return int16_t(u16()); }
    uint32_t u32() {
        if (!has(4)) return fail<uint32_t>();
        const uint32_t v = uint32_t(b[pos]) | (uint32_t(b[pos + 1]) << 8) | (uint32_t(b[pos + 2]) << 16) | (uint32_t(b[pos + 3]) << 24);
        pos += 4;
        return v;
    }
    void skip(size_t n) {
        if (!has(n)) ok = false;
        else pos += n;
    }
    std::string str() {
        const uint16_t n = u16();
        if (!has(n)) return fail<std::string>();
        std::string s(reinterpret_cast<const char*>(b.data() + pos), n);
        pos += n;
        return s;
    }
    std::span<const uint8_t> bytes(size_t n) {
        if (!has(n)) return fail<std::span<const uint8_t>>();
        const std::span<const uint8_t> s = b.subspan(pos, n);
        pos += n;
        return s;
    }
};

struct Layer {
    std::string name;
    int flags = 0, type = 0, level = 0, opacity = 255;
    bool shown = true; // visible, its groups too, not a reference layer
};

struct Cel {
    int layer = 0, x = 0, y = 0, opacity = 255, z = 0;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;     // w * h * 4
    std::optional<int> linkFrame;  // a linked cel: the same layer's cel in that frame
};

constexpr size_t kMaxBytes = size_t(256) << 20; // the flattened frames together

} // namespace

std::vector<int> AsepriteFile::Tag::sequence() const {
    std::vector<int> out;
    const int lo = std::min(from, to), hi = std::max(from, to);
    switch (direction) {
    case Direction::Forward:
        for (int i = lo; i <= hi; ++i) out.push_back(i);
        break;
    case Direction::Reverse:
        for (int i = hi; i >= lo; --i) out.push_back(i);
        break;
    case Direction::PingPong:
        for (int i = lo; i <= hi; ++i) out.push_back(i);
        for (int i = hi - 1; i > lo; --i) out.push_back(i);
        break;
    case Direction::PingPongReverse:
        for (int i = hi; i >= lo; --i) out.push_back(i);
        for (int i = lo + 1; i < hi; ++i) out.push_back(i);
        break;
    }
    return out;
}

bool readAseprite(std::span<const uint8_t> bytes, AsepriteFile& out, std::string& error) {
    out = AsepriteFile{};
    Reader r{ bytes };
    auto fail = [&](const std::string& why) {
        error = why;
        out = AsepriteFile{};
        return false;
    };
    if (bytes.size() < 128) return fail("too short for an Aseprite file");
    r.u32(); // file size
    if (r.u16() != 0xA5E0) return fail("not an Aseprite file (no A5E0 magic number)");
    const int frameCount = r.u16();
    out.width = r.u16();
    out.height = r.u16();
    const int depth = r.u16();
    const uint32_t flags = r.u32();
    r.skip(2 + 4 + 4); // speed (deprecated), two zero dwords
    const int transparentIndex = r.u8();
    r.skip(3);
    r.u16(); // colour count
    r.skip(1 + 1 + 2 + 2 + 2 + 2 + 84); // pixel ratio, grid, reserved
    if (!r.ok || r.pos != 128) return fail("its header is cut short");
    if (depth != 32 && depth != 16 && depth != 8) return fail("unknown colour depth " + std::to_string(depth));
    if (out.width <= 0 || out.height <= 0 || frameCount <= 0) return fail("it has no pixels or no frames");
    if (size_t(out.width) * size_t(out.height) * 4 * size_t(frameCount) > kMaxBytes) return fail("too big (" + std::to_string(out.width) + "x" + std::to_string(out.height) + ", " + std::to_string(frameCount) + " frames)");
    const bool layerOpacity = (flags & 1) != 0, layerUuids = (flags & 4) != 0;
    const int bpp = depth / 8;

    std::vector<Layer> layers;
    std::array<std::array<uint8_t, 4>, 256> palette{};
    std::vector<std::vector<Cel>> cels(static_cast<size_t>(frameCount));
    out.frames.resize(size_t(frameCount));

    // A cel's pixels as RGBA.
    auto toRgba = [&](std::span<const uint8_t> px, int w, int h, std::vector<uint8_t>& rgba) {
        rgba.assign(size_t(w) * size_t(h) * 4, 0);
        for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
            uint8_t* o = &rgba[i * 4];
            if (depth == 32) {
                std::copy_n(&px[i * 4], 4, o);
            } else if (depth == 16) {
                o[0] = o[1] = o[2] = px[i * 2];
                o[3] = px[i * 2 + 1];
            } else {
                const uint8_t index = px[i];
                if (index == transparentIndex) continue; // see-through (the background layer has no such pixels)
                std::copy_n(palette[index].data(), 4, o);
            }
        }
    };

    for (int f = 0; f < frameCount; ++f) {
        const size_t frameStart = r.pos;
        const uint32_t frameBytes = r.u32();
        if (r.u16() != 0xF1FA) return fail("frame " + std::to_string(f) + " has no F1FA magic number");
        const uint32_t oldChunks = r.u16();
        out.frames[size_t(f)].ms = r.u16();
        r.skip(2);
        const uint32_t newChunks = r.u32();
        if (!r.ok || frameBytes < 16 || frameBytes > bytes.size() - frameStart) return fail("frame " + std::to_string(f) + " is cut short");
        const size_t frameEnd = frameStart + frameBytes;
        const uint32_t chunks = newChunks ? newChunks : oldChunks;
        for (uint32_t c = 0; c < chunks; ++c) {
            const size_t chunkStart = r.pos;
            const uint32_t size = r.u32();
            const uint16_t type = r.u16();
            if (!r.ok || size < 6 || size > frameEnd - std::min(chunkStart, frameEnd)) return fail("frame " + std::to_string(f) + ": a chunk runs past the frame");
            Reader cr{ bytes.subspan(chunkStart + 6, size - 6) };
            switch (type) {
            case 0x0004:
            case 0x0011: { // old palettes (indexed sprites saved by old versions)
                const int packets = cr.u16();
                int index = 0;
                for (int p = 0; p < packets && cr.ok; ++p) {
                    index += cr.u8();
                    int count = cr.u8();
                    if (count == 0) count = 256;
                    for (int k = 0; k < count && cr.ok; ++k, ++index) {
                        uint8_t rgb[3] = { cr.u8(), cr.u8(), cr.u8() };
                        if (type == 0x0011)
                            for (uint8_t& v : rgb) v = uint8_t(std::min(255, v * 255 / 63));
                        if (index < 256) palette[size_t(index)] = { rgb[0], rgb[1], rgb[2], 255 };
                    }
                }
                break;
            }
            case 0x2019: { // palette
                cr.u32();
                const uint32_t first = cr.u32(), last = cr.u32();
                cr.skip(8);
                for (uint32_t i = first; i <= last && cr.ok && i < 65536; ++i) {
                    const uint16_t entryFlags = cr.u16();
                    const uint8_t cr0 = cr.u8(), cg = cr.u8(), cb = cr.u8(), ca = cr.u8();
                    if (entryFlags & 1) cr.str();
                    if (i < 256) palette[i] = { cr0, cg, cb, ca };
                }
                break;
            }
            case 0x2004: { // layer
                Layer l;
                l.flags = cr.u16();
                l.type = cr.u16();
                l.level = cr.u16();
                cr.skip(4); // default size (ignored)
                cr.u16();   // blend mode: drawn as normal
                const int opacity = cr.u8();
                l.opacity = layerOpacity ? opacity : 255;
                cr.skip(3);
                l.name = cr.str();
                if (l.type == 2) cr.u32(); // tilemap: its tileset
                if (layerUuids) cr.skip(16);
                if (!cr.ok) return fail("layer " + std::to_string(layers.size()) + " is cut short");
                // Shown when it and every group above it are visible; reference layers never.
                l.shown = (l.flags & 1) && !(l.flags & 64);
                for (auto it = layers.rbegin(); it != layers.rend() && l.level > 0; ++it)
                    if (it->level == l.level - 1) {
                        l.shown = l.shown && it->shown;
                        break;
                    }
                layers.push_back(std::move(l));
                break;
            }
            case 0x2005: { // cel
                Cel cel;
                cel.layer = cr.u16();
                cel.x = cr.s16();
                cel.y = cr.s16();
                cel.opacity = cr.u8();
                const int celType = cr.u16();
                cel.z = cr.s16();
                cr.skip(5);
                if (!cr.ok) return fail("frame " + std::to_string(f) + ": a cel is cut short");
                if (celType == 1) {
                    cel.linkFrame = cr.u16();
                } else if (celType == 0 || celType == 2) {
                    cel.w = cr.u16();
                    cel.h = cr.u16();
                    const size_t need = size_t(cel.w) * size_t(cel.h) * size_t(bpp);
                    if (!cr.ok || need > kMaxBytes) return fail("frame " + std::to_string(f) + ": a cel is too big or cut short");
                    std::vector<uint8_t> raw;
                    if (celType == 0) {
                        const std::span<const uint8_t> px = cr.bytes(need);
                        if (!cr.ok) return fail("frame " + std::to_string(f) + ": a cel's pixels are cut short");
                        raw.assign(px.begin(), px.end());
                    } else {
                        raw.resize(need);
                        const std::span<const uint8_t> z = cr.bytes(cr.b.size() - cr.pos);
                        const int got = need ? stbi_zlib_decode_buffer(reinterpret_cast<char*>(raw.data()), int(need), reinterpret_cast<const char*>(z.data()), int(z.size())) : 0;
                        if (got != int(need)) return fail("frame " + std::to_string(f) + ": a compressed cel doesn't unpack to its size");
                    }
                    toRgba(raw, cel.w, cel.h, cel.rgba);
                } else {
                    break; // tilemap cels: not read
                }
                cels[size_t(f)].push_back(std::move(cel));
                break;
            }
            case 0x2018: { // tags
                const int count = cr.u16();
                cr.skip(8);
                for (int t = 0; t < count && cr.ok; ++t) {
                    AsepriteFile::Tag tag;
                    tag.from = cr.u16();
                    tag.to = cr.u16();
                    const int dir = cr.u8();
                    tag.direction = dir == 1 ? AsepriteFile::Tag::Direction::Reverse
                                    : dir == 2 ? AsepriteFile::Tag::Direction::PingPong
                                    : dir == 3 ? AsepriteFile::Tag::Direction::PingPongReverse
                                               : AsepriteFile::Tag::Direction::Forward;
                    tag.repeat = cr.u16();
                    cr.skip(6 + 3 + 1);
                    tag.name = cr.str();
                    if (!cr.ok) return fail("the tags are cut short");
                    tag.from = std::clamp(tag.from, 0, frameCount - 1);
                    tag.to = std::clamp(tag.to, 0, frameCount - 1);
                    out.tags.push_back(std::move(tag));
                }
                break;
            }
            default:
                break; // user data, slices, colour profiles, tilesets...: not needed to draw
            }
            r.pos = chunkStart + size;
        }
        r.pos = frameEnd;
    }

    // Flatten each frame: its cels bottom layer first (z-index moves a cel among the layers).
    for (int f = 0; f < frameCount; ++f) {
        std::vector<uint8_t>& dst = out.frames[size_t(f)].rgba;
        dst.assign(size_t(out.width) * size_t(out.height) * 4, 0);
        std::vector<const Cel*> order;
        for (const Cel& c : cels[size_t(f)]) order.push_back(&c);
        std::stable_sort(order.begin(), order.end(), [](const Cel* a, const Cel* b) {
            const int oa = a->layer + a->z, ob = b->layer + b->z;
            return oa != ob ? oa < ob : a->z < b->z;
        });
        for (const Cel* c : order) {
            if (c->layer < 0 || size_t(c->layer) >= layers.size()) continue;
            const Layer& layer = layers[size_t(c->layer)];
            if (!layer.shown || layer.type == 1) continue;
            const Cel* src = c;
            if (c->linkFrame) {
                src = nullptr;
                if (*c->linkFrame >= 0 && *c->linkFrame < frameCount)
                    for (const Cel& other : cels[size_t(*c->linkFrame)])
                        if (other.layer == c->layer && !other.linkFrame) src = &other;
                if (!src) continue;
            }
            const float opacity = float(c->opacity) / 255.0f * float(layer.opacity) / 255.0f;
            for (int y = 0; y < src->h; ++y) {
                const int dy = src->y + y;
                if (dy < 0 || dy >= out.height) continue;
                for (int x = 0; x < src->w; ++x) {
                    const int dx = src->x + x;
                    if (dx < 0 || dx >= out.width) continue;
                    const uint8_t* s = &src->rgba[(size_t(y) * size_t(src->w) + size_t(x)) * 4];
                    uint8_t* d = &dst[(size_t(dy) * size_t(out.width) + size_t(dx)) * 4];
                    const float a = float(s[3]) / 255.0f * opacity;
                    if (a <= 0.0f) continue;
                    const float da = float(d[3]) / 255.0f, oa = a + da * (1.0f - a);
                    for (int k = 0; k < 3; ++k)
                        d[k] = uint8_t(std::clamp((float(s[k]) * a + float(d[k]) * da * (1.0f - a)) / oa + 0.5f, 0.0f, 255.0f));
                    d[3] = uint8_t(std::clamp(oa * 255.0f + 0.5f, 0.0f, 255.0f));
                }
            }
        }
    }
    for (const Layer& l : layers) out.layers.push_back(l.name);
    return true;
}

std::vector<uint8_t> asepriteSheet(const AsepriteFile& file, int columns, int& sheetWidth, int& sheetHeight) {
    const int n = int(file.frames.size());
    columns = std::clamp(columns, 1, std::max(1, n));
    const int rows = (n + columns - 1) / columns;
    sheetWidth = file.width * columns;
    sheetHeight = file.height * std::max(rows, 1);
    std::vector<uint8_t> sheet(size_t(sheetWidth) * size_t(sheetHeight) * 4, 0);
    for (int f = 0; f < n; ++f) {
        const int ox = (f % columns) * file.width, oy = (f / columns) * file.height;
        for (int y = 0; y < file.height; ++y)
            std::copy_n(&file.frames[size_t(f)].rgba[size_t(y) * size_t(file.width) * 4], size_t(file.width) * 4,
                        &sheet[(size_t(oy + y) * size_t(sheetWidth) + size_t(ox)) * 4]);
    }
    return sheet;
}

} // namespace khy
