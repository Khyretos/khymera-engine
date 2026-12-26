#include "khy/DataFile.h"
#include "khy/TiledMap.h"
#include "khy/JsonRead.h"

#include "khy/Concat.h"

#include <nlohmann/json.hpp>
#include <stb_image.h> // its zlib decoder (stbi_zlib_decode_*), for compressed tile layers

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstring>
#include <locale>
#include <sstream>
#include <system_error>
#include <type_traits>
#include <utility>

namespace khy {

namespace {

// ---- Numbers without the C locale's say over the decimal point.

template <typename T>
T number(const std::string& s, T fallback) {
    T v{};
    const char* b = s.data();
    const char* e = b + s.size();
    while (b < e && (*b == ' ' || *b == '\t' || *b == '\n' || *b == '\r')) ++b;
    if (b < e && *b == '+') ++b;
#if !defined(__cpp_lib_to_chars)
    // Android's libc++ (NDK r28) has no floating-point from_chars: the classic locale instead.
    if constexpr (std::is_floating_point_v<T>) {
        std::istringstream in(std::string(b, e));
        in.imbue(std::locale::classic());
        return in >> v ? v : fallback;
    } else
#endif
    {
        const auto r = std::from_chars(b, e, v);
        return r.ec == std::errc() ? v : fallback;
    }
}

// ---- A small XML reader: enough for what Tiled writes (elements, attributes,
// text, entities, comments, CDATA, the prolog), nothing more.

struct XmlNode {
    std::string name;
    std::vector<std::pair<std::string, std::string>> attrs;
    std::vector<XmlNode> children;
    std::string text;

    const std::string* attr(const char* key) const {
        for (const auto& [k, v] : attrs)
            if (k == key) return &v;
        return nullptr;
    }
    std::string str(const char* key, const std::string& fallback = {}) const {
        const std::string* v = attr(key);
        return v ? *v : fallback;
    }
    int integer(const char* key, int fallback = 0) const {
        const std::string* v = attr(key);
        return v ? number<int>(*v, fallback) : fallback;
    }
    float real(const char* key, float fallback = 0.0f) const {
        const std::string* v = attr(key);
        return v ? number<float>(*v, fallback) : fallback;
    }
    const XmlNode* child(const char* key) const {
        for (const XmlNode& c : children)
            if (c.name == key) return &c;
        return nullptr;
    }
};

class XmlReader {
public:
    explicit XmlReader(const std::string& s) : m_s(s) {}

    bool document(XmlNode& root, std::string& error) {
        if (m_s.compare(0, 3, "\xEF\xBB\xBF") == 0) m_i = 3;
        for (;;) {
            skipSpace();
            if (starts("<?")) {
                if (!skipPast("?>")) return fail(error, "an unclosed <?");
            } else if (starts("<!--")) {
                if (!skipPast("-->")) return fail(error, "an unclosed comment");
            } else if (starts("<!")) {
                if (!skipPast(">")) return fail(error, "an unclosed <!");
            } else {
                break;
            }
        }
        if (!starts("<")) return fail(error, "no root element");
        if (!element(root, 0)) return fail(error, m_error);
        return true;
    }

private:
    const std::string& m_s;
    size_t m_i = 0;
    std::string m_error;

    bool fail(std::string& error, const std::string& what) {
        size_t line = 1;
        for (size_t k = 0; k < std::min(m_i, m_s.size()); ++k) line += m_s[k] == '\n';
        error = "XML line " + std::to_string(line) + ": " + what;
        return false;
    }
    bool bad(const char* what) {
        if (m_error.empty()) m_error = what;
        return false;
    }
    bool starts(const char* p) const { return m_s.compare(m_i, std::strlen(p), p) == 0; }
    bool skipPast(const char* p) {
        const size_t at = m_s.find(p, m_i);
        if (at == std::string::npos) return false;
        m_i = at + std::strlen(p);
        return true;
    }
    void skipSpace() {
        while (m_i < m_s.size() && (m_s[m_i] == ' ' || m_s[m_i] == '\t' || m_s[m_i] == '\n' || m_s[m_i] == '\r')) ++m_i;
    }
    static bool nameChar(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ':';
    }
    std::string name() {
        const size_t start = m_i;
        while (m_i < m_s.size() && nameChar(m_s[m_i])) ++m_i;
        return m_s.substr(start, m_i - start);
    }
    static void utf8(std::string& out, unsigned long cp) {
        if (cp < 0x80) {
            out += char(cp);
        } else if (cp < 0x800) {
            out += char(0xC0 | (cp >> 6));
            out += char(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += char(0xE0 | (cp >> 12));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        } else if (cp < 0x110000) {
            out += char(0xF0 | (cp >> 18));
            out += char(0x80 | ((cp >> 12) & 0x3F));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        }
    }
    // Text up to `stop`, with entities decoded.
    bool text(char stop, std::string& out) {
        while (m_i < m_s.size() && m_s[m_i] != stop) {
            if (stop != '<' && m_s[m_i] == '<') return bad("a '<' inside an attribute");
            if (m_s[m_i] != '&') {
                out += m_s[m_i++];
                continue;
            }
            const size_t semi = m_s.find(';', m_i);
            if (semi == std::string::npos || semi - m_i > 12) return bad("a bad entity");
            const std::string ent = m_s.substr(m_i + 1, semi - m_i - 1);
            m_i = semi + 1;
            if (ent == "lt") out += '<';
            else if (ent == "gt") out += '>';
            else if (ent == "amp") out += '&';
            else if (ent == "quot") out += '"';
            else if (ent == "apos") out += '\'';
            else if (ent.size() > 1 && ent[0] == '#') {
                const bool hex = ent[1] == 'x' || ent[1] == 'X';
                unsigned long cp = 0;
                const char* b = ent.data() + (hex ? 2 : 1);
                if (std::from_chars(b, ent.data() + ent.size(), cp, hex ? 16 : 10).ec != std::errc()) return bad("a bad character reference");
                utf8(out, cp);
            } else {
                return bad("an unknown entity");
            }
        }
        return true;
    }
    bool element(XmlNode& node, int depth) {
        if (depth > 64) return bad("elements nested too deep");
        ++m_i; // '<'
        node.name = name();
        if (node.name.empty()) return bad("an element without a name");
        for (;;) {
            skipSpace();
            if (m_i >= m_s.size()) return bad("an unclosed element");
            if (starts("/>")) {
                m_i += 2;
                return true;
            }
            if (m_s[m_i] == '>') {
                ++m_i;
                break;
            }
            std::string key = name();
            if (key.empty()) return bad("a bad attribute");
            skipSpace();
            if (m_i >= m_s.size() || m_s[m_i] != '=') return bad("an attribute without '='");
            ++m_i;
            skipSpace();
            if (m_i >= m_s.size() || (m_s[m_i] != '"' && m_s[m_i] != '\'')) return bad("an attribute without quotes");
            const char quote = m_s[m_i++];
            std::string value;
            if (!text(quote, value)) return false;
            if (m_i >= m_s.size()) return bad("an unclosed attribute");
            ++m_i;
            node.attrs.emplace_back(std::move(key), std::move(value));
        }
        for (;;) {
            if (m_i >= m_s.size()) return bad("an element that is never closed");
            if (starts("</")) {
                m_i += 2;
                if (name() != node.name) return bad("a closing tag that doesn't match");
                skipSpace();
                if (m_i >= m_s.size() || m_s[m_i] != '>') return bad("a bad closing tag");
                ++m_i;
                return true;
            }
            if (starts("<!--")) {
                if (!skipPast("-->")) return bad("an unclosed comment");
            } else if (starts("<![CDATA[")) {
                const size_t end = m_s.find("]]>", m_i);
                if (end == std::string::npos) return bad("an unclosed CDATA");
                node.text.append(m_s, m_i + 9, end - m_i - 9);
                m_i = end + 3;
            } else if (starts("<?")) {
                if (!skipPast("?>")) return bad("an unclosed <?");
            } else if (m_s[m_i] == '<') {
                node.children.emplace_back();
                if (!element(node.children.back(), depth + 1)) return false;
            } else if (!text('<', node.text)) {
                return false;
            }
        }
    }
};

// ---- Tile layer data: CSV, base64, zlib and gzip.

bool base64(const std::string& in, std::string& out) {
    static const auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    uint32_t acc = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=' ) break;
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        const int v = value(c);
        if (v < 0) return false;
        acc = (acc << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += char((acc >> bits) & 0xFF);
        }
    }
    return true;
}

bool inflate(const std::string& in, const std::string& compression, size_t expected, std::string& out, std::string& error) {
    if (expected > size_t(INT_MAX) || in.size() > size_t(INT_MAX)) {
        error = "a tile layer too big";
        return false;
    }
    out.assign(expected, '\0');
    int got = -1;
    if (compression == "zlib") {
        got = stbi_zlib_decode_buffer(out.data(), int(expected), in.data(), int(in.size()));
    } else if (compression == "gzip") {
        // RFC 1952: a 10-byte header, optional fields, then raw deflate.
        const auto* p = reinterpret_cast<const unsigned char*>(in.data());
        size_t i = 10;
        if (in.size() < 18 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8) {
            error = "not gzip data";
            return false;
        }
        const unsigned flags = p[3];
        if (flags & 4) i += 2 + size_t(p[i] | (p[i + 1] << 8));
        // FNAME and FCOMMENT: zero-terminated, the zero included.
        auto skipText = [&] {
            while (i < in.size() && p[i] != 0) ++i;
            if (i < in.size()) ++i;
        };
        if (flags & 8) skipText();
        if (flags & 16) skipText();
        if (flags & 2) i += 2;
        if (i >= in.size()) {
            error = "a broken gzip header";
            return false;
        }
        got = stbi_zlib_decode_noheader_buffer(out.data(), int(expected), in.data() + i, int(in.size() - i));
    } else {
        error = "tile layers compressed with '" + compression + "' can't be read (save the map with zlib, gzip or no compression)";
        return false;
    }
    if (got != int(expected)) {
        error = "a compressed tile layer that doesn't unpack to its size";
        return false;
    }
    return true;
}

// Fills `gids` (count of them) from a layer's data as Tiled wrote it.
bool decodeGids(const std::string& data, const std::string& encoding, const std::string& compression, size_t count, std::vector<uint32_t>& gids,
                std::string& error) {
    gids.clear();
    gids.reserve(count);
    if (encoding == "csv") {
        uint64_t v = 0;
        bool any = false;
        for (char c : data) {
            if (c >= '0' && c <= '9') {
                v = v * 10 + uint64_t(c - '0');
                any = true;
                if (v > 0xFFFFFFFFull) {
                    error = "a tile id out of range";
                    return false;
                }
            } else if (c == ',') {
                gids.push_back(uint32_t(v));
                v = 0;
                any = false;
            } else if (c != ' ' && c != '\n' && c != '\r' && c != '\t') {
                error = "a CSV tile layer with a stray character";
                return false;
            }
        }
        if (any) gids.push_back(uint32_t(v));
    } else if (encoding == "base64") {
        std::string bytes, raw;
        if (!base64(data, raw)) {
            error = "broken base64 in a tile layer";
            return false;
        }
        if (compression.empty()) bytes = std::move(raw);
        else if (!inflate(raw, compression, count * 4, bytes, error)) return false;
        for (size_t i = 0; i + 3 < bytes.size(); i += 4) {
            const auto* p = reinterpret_cast<const unsigned char*>(bytes.data() + i);
            gids.push_back(uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24));
        }
    } else {
        error = "a tile layer encoded as '" + encoding + "'";
        return false;
    }
    if (gids.size() != count) {
        error = "a tile layer with " + std::to_string(gids.size()) + " tiles, not " + std::to_string(count);
        return false;
    }
    return true;
}

// Several pieces (an infinite map's chunks) into one layer covering them all.
struct Chunk {
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<uint32_t> gids;
};

// The most tiles one layer may have.
constexpr size_t kMaxTiles = size_t(1) << 26;

bool assemble(TiledLayer& layer, const std::vector<Chunk>& chunks, std::string& error) {
    if (chunks.empty()) return true;
    int64_t x0 = INT64_MAX, y0 = INT64_MAX, x1 = INT64_MIN, y1 = INT64_MIN;
    for (const Chunk& c : chunks) {
        x0 = std::min(x0, int64_t(c.x));
        y0 = std::min(y0, int64_t(c.y));
        x1 = std::max(x1, int64_t(c.x) + c.w);
        y1 = std::max(y1, int64_t(c.y) + c.h);
    }
    // Two chunks far apart: everything between them is the layer's too.
    if (uint64_t(x1 - x0) * uint64_t(y1 - y0) > kMaxTiles) {
        error = "layer '" + layer.name + "' has chunks too far apart (" + std::to_string(x1 - x0) + " x " + std::to_string(y1 - y0) + " tiles)";
        return false;
    }
    layer.x = int(x0);
    layer.y = int(y0);
    layer.width = int(x1 - x0);
    layer.height = int(y1 - y0);
    layer.gids.assign(size_t(layer.width) * size_t(layer.height), 0u);
    for (const Chunk& c : chunks)
        for (int j = 0; j < c.h; ++j)
            for (int i = 0; i < c.w; ++i)
                layer.gids[size_t(c.y - y0 + j) * size_t(layer.width) + size_t(c.x - x0 + i)] = c.gids[size_t(j) * size_t(c.w) + size_t(i)];
    return true;
}

// What groups pass down to their layers.
struct Inherit {
    glm::vec2 offset{0.0f}, parallax{1.0f};
    float opacity = 1.0f;
    glm::vec4 tint{1.0f};
    bool visible = true;
};

void applyInherit(TiledLayer& l, const Inherit& in) {
    l.offset += in.offset;
    l.parallax *= in.parallax;
    l.opacity *= in.opacity;
    l.tint *= in.tint;
    l.visible = l.visible && in.visible;
}

std::filesystem::path near(const std::filesystem::path& file, const std::string& relative) {
    return (file.parent_path() / relative).lexically_normal();
}

// ---- TMX (XML)

void xmlProperties(const XmlNode& n, TiledProperties& out) {
    const XmlNode* ps = n.child("properties");
    if (!ps) return;
    for (const XmlNode& p : ps->children) {
        if (p.name != "property") continue;
        TiledProperty prop;
        prop.type = p.str("type", "string");
        prop.value = p.attr("value") ? p.str("value") : p.text; // multi-line strings are the element's text
        out[p.str("name")] = std::move(prop);
    }
}

std::vector<glm::vec2> xmlPoints(const std::string& s) {
    std::vector<glm::vec2> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ') ++i;
        const size_t end = std::min(s.find(' ', i), s.size());
        const std::string pair = s.substr(i, end - i);
        const size_t comma = pair.find(',');
        if (comma != std::string::npos) out.emplace_back(number<float>(pair.substr(0, comma), 0.0f), number<float>(pair.substr(comma + 1), 0.0f));
        i = end + 1;
    }
    return out;
}

TiledObject xmlObject(const XmlNode& o) {
    TiledObject ob;
    ob.id = o.integer("id");
    ob.name = o.str("name");
    ob.type = o.attr("class") ? o.str("class") : o.str("type");
    ob.x = o.real("x");
    ob.y = o.real("y");
    ob.width = o.real("width");
    ob.height = o.real("height");
    ob.rotation = o.real("rotation");
    ob.gid = uint32_t(number<uint64_t>(o.str("gid", "0"), 0));
    ob.visible = o.integer("visible", 1) != 0;
    ob.point = o.child("point") != nullptr;
    ob.ellipse = o.child("ellipse") != nullptr;
    if (const XmlNode* p = o.child("polygon")) ob.polygon = xmlPoints(p->str("points"));
    if (const XmlNode* p = o.child("polyline")) ob.polyline = xmlPoints(p->str("points"));
    if (const XmlNode* t = o.child("text")) ob.text = t->text;
    xmlProperties(o, ob.properties);
    return ob;
}

bool xmlTileset(const XmlNode& t, const std::filesystem::path& file, TiledTileset& ts, std::string& error) {
    ts.name = t.str("name");
    ts.tileWidth = t.integer("tilewidth");
    ts.tileHeight = t.integer("tileheight");
    ts.spacing = t.integer("spacing");
    ts.margin = t.integer("margin");
    ts.tileCount = t.integer("tilecount");
    ts.columns = t.integer("columns");
    if (const XmlNode* img = t.child("image")) {
        ts.image = near(file, img->str("source"));
        ts.imageWidth = img->integer("width");
        ts.imageHeight = img->integer("height");
    }
    xmlProperties(t, ts.properties);
    for (const XmlNode& c : t.children) {
        if (c.name != "tile") continue;
        TiledTileset::Tile& tile = ts.tiles[c.integer("id")];
        tile.type = c.attr("class") ? c.str("class") : c.str("type");
        xmlProperties(c, tile.properties);
        if (const XmlNode* anim = c.child("animation"))
            for (const XmlNode& f : anim->children)
                if (f.name == "frame") tile.animation.push_back({ f.integer("tileid"), std::max(1, f.integer("duration", 100)) });
        if (const XmlNode* og = c.child("objectgroup")) tile.collision = !og->children.empty();
    }
    if (ts.tileWidth <= 0 || ts.tileHeight <= 0) {
        error = "tileset '" + ts.name + "' has no tile size";
        return false;
    }
    return true;
}

bool xmlLayers(const XmlNode& parent, const Inherit& in, const std::filesystem::path& file, bool infinite, TiledMap& map, std::string& error) {
    for (const XmlNode& n : parent.children) {
        Inherit mine;
        mine.offset = glm::vec2(n.real("offsetx"), n.real("offsety"));
        mine.parallax = glm::vec2(n.real("parallaxx", 1.0f), n.real("parallaxy", 1.0f));
        mine.opacity = n.real("opacity", 1.0f);
        mine.tint = parseTiledColor(n.str("tintcolor")).value_or(glm::vec4(1.0f));
        mine.visible = n.integer("visible", 1) != 0;
        if (n.name == "group") {
            Inherit down = in;
            down.offset += mine.offset;
            down.parallax *= mine.parallax;
            down.opacity *= mine.opacity;
            down.tint *= mine.tint;
            down.visible = down.visible && mine.visible;
            if (!xmlLayers(n, down, file, infinite, map, error)) return false;
            continue;
        }
        if (n.name != "layer" && n.name != "objectgroup" && n.name != "imagelayer") continue;
        TiledLayer l;
        l.name = n.str("name");
        l.offset = mine.offset;
        l.parallax = mine.parallax;
        l.opacity = mine.opacity;
        l.tint = mine.tint;
        l.visible = mine.visible;
        xmlProperties(n, l.properties);
        if (n.name == "layer") {
            l.kind = TiledLayer::Kind::Tiles;
            const XmlNode* data = n.child("data");
            if (!data) {
                error = "layer '" + l.name + "' has no data";
                return false;
            }
            const std::string encoding = data->str("encoding"), compression = data->str("compression");
            auto read = [&](const XmlNode& d, size_t count, std::vector<uint32_t>& gids) {
                if (encoding.empty()) { // <tile gid=".."/> elements
                    gids.clear();
                    for (const XmlNode& t : d.children)
                        if (t.name == "tile") gids.push_back(uint32_t(number<uint64_t>(t.str("gid", "0"), 0)));
                    gids.resize(count, 0u);
                    return true;
                }
                if (!decodeGids(d.text, encoding, compression, count, gids, error)) {
                    error = concat("layer '", l.name, "': ", error);
                    return false;
                }
                return true;
            };
            std::vector<Chunk> chunks;
            for (const XmlNode& c : data->children)
                if (c.name == "chunk") {
                    Chunk ch{ c.integer("x"), c.integer("y"), c.integer("width"), c.integer("height"), {} };
                    if (ch.w <= 0 || ch.h <= 0 || ch.w > 4096 || ch.h > 4096 || !read(c, size_t(ch.w) * size_t(ch.h), ch.gids)) {
                        if (error.empty()) error = "layer '" + l.name + "' has a bad chunk";
                        return false;
                    }
                    chunks.push_back(std::move(ch));
                }
            if (infinite || !chunks.empty()) {
                if (!assemble(l, chunks, error)) return false;
            } else {
                l.width = n.integer("width");
                l.height = n.integer("height");
                if (l.width <= 0 || l.height <= 0 || l.width > 65536 || l.height > 65536 || size_t(l.width) * size_t(l.height) > kMaxTiles) {
                    error = "layer '" + l.name + "' has a bad size";
                    return false;
                }
                if (!read(*data, size_t(l.width) * size_t(l.height), l.gids)) return false;
            }
        } else if (n.name == "objectgroup") {
            l.kind = TiledLayer::Kind::Objects;
            for (const XmlNode& o : n.children)
                if (o.name == "object") l.objects.push_back(xmlObject(o));
        } else {
            l.kind = TiledLayer::Kind::Image;
            if (const XmlNode* img = n.child("image")) l.image = near(file, img->str("source"));
        }
        applyInherit(l, in);
        map.layers.push_back(std::move(l));
    }
    return true;
}

bool loadTmx(const std::string& text, const std::filesystem::path& file, const TiledReader& readFile, TiledMap& map, std::string& error) {
    XmlNode root;
    if (!XmlReader(text).document(root, error)) return false;
    if (root.name != "map") {
        error = "not a Tiled map (the root is <" + root.name + ">)";
        return false;
    }
    map.orientation = root.str("orientation", "orthogonal");
    map.width = root.integer("width");
    map.height = root.integer("height");
    map.tileWidth = root.integer("tilewidth");
    map.tileHeight = root.integer("tileheight");
    map.infinite = root.integer("infinite") != 0;
    map.background = parseTiledColor(root.str("backgroundcolor"));
    xmlProperties(root, map.properties);
    for (const XmlNode& t : root.children) {
        if (t.name != "tileset") continue;
        TiledTileset ts;
        ts.firstGid = t.integer("firstgid", 1);
        if (const std::string* src = t.attr("source")) {
            const std::filesystem::path path = near(file, *src);
            const std::optional<std::string> body = readFile(path);
            if (!body) {
                error = "can't read tileset '" + *src + "'";
                return false;
            }
            XmlNode tsx;
            if (path.extension() == ".tsj" || path.extension() == ".json") {
                error = "tileset '" + *src + "' is JSON in an XML map (save both as .tmx/.tsx or .tmj/.tsj)";
                return false;
            }
            if (!XmlReader(*body).document(tsx, error)) {
                error = concat("tileset '", *src, "': ", error);
                return false;
            }
            if (!xmlTileset(tsx, path, ts, error)) return false;
        } else if (!xmlTileset(t, file, ts, error)) {
            return false;
        }
        map.tilesets.push_back(std::move(ts));
    }
    return xmlLayers(root, Inherit{}, file, map.infinite, map, error);
}

// ---- TMJ (JSON)

using Json = nlohmann::json;

std::string jsonText(const Json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) {
        char buf[64];
        const auto r = std::to_chars(buf, buf + sizeof buf, v.get<double>());
        return std::string(buf, r.ptr);
    }
    return v.dump();
}

void jsonProperties(const Json& j, TiledProperties& out) {
    const auto it = j.find("properties");
    if (it == j.end() || !it->is_array()) return;
    for (const Json& p : *it) {
        if (!p.is_object()) continue;
        TiledProperty prop;
        prop.type = jsonread::text(p, "type", "string");
        if (p.contains("value")) prop.value = jsonText(p["value"]);
        out[jsonread::text(p, "name")] = std::move(prop);
    }
}

float jnum(const Json& j, const char* key, float fallback = 0.0f) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<float>() : fallback;
}
int jint(const Json& j, const char* key, int fallback = 0) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? int(std::clamp(it->get<double>(), double(INT_MIN), double(INT_MAX))) : fallback;
}
bool jbool(const Json& j, const char* key) { // (value() throws at a field of another kind)
    const auto it = j.find(key);
    return it != j.end() && it->is_boolean() && it->get<bool>();
}
std::string jstr(const Json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

std::vector<glm::vec2> jsonPoints(const Json& a) {
    std::vector<glm::vec2> out;
    if (a.is_array())
        for (const Json& p : a)
            if (p.is_object()) out.emplace_back(jnum(p, "x"), jnum(p, "y"));
    return out;
}

bool jsonTileset(const Json& t, const std::filesystem::path& file, TiledTileset& ts, std::string& error) {
    ts.name = jstr(t, "name");
    ts.tileWidth = jint(t, "tilewidth");
    ts.tileHeight = jint(t, "tileheight");
    ts.spacing = jint(t, "spacing");
    ts.margin = jint(t, "margin");
    ts.tileCount = jint(t, "tilecount");
    ts.columns = jint(t, "columns");
    if (const std::string img = jstr(t, "image"); !img.empty()) ts.image = near(file, img);
    ts.imageWidth = jint(t, "imagewidth");
    ts.imageHeight = jint(t, "imageheight");
    jsonProperties(t, ts.properties);
    if (const auto it = t.find("tiles"); it != t.end() && it->is_array())
        for (const Json& c : *it) {
            if (!c.is_object()) continue;
            TiledTileset::Tile& tile = ts.tiles[jint(c, "id")];
            tile.type = c.contains("class") ? jstr(c, "class") : jstr(c, "type");
            jsonProperties(c, tile.properties);
            if (const auto a = c.find("animation"); a != c.end() && a->is_array())
                for (const Json& f : *a)
                    if (f.is_object()) tile.animation.push_back({ jint(f, "tileid"), std::max(1, jint(f, "duration", 100)) });
            if (const auto og = c.find("objectgroup"); og != c.end() && og->is_object())
                tile.collision = og->contains("objects") && (*og)["objects"].is_array() && !(*og)["objects"].empty();
        }
    if (ts.tileWidth <= 0 || ts.tileHeight <= 0) {
        error = "tileset '" + ts.name + "' has no tile size";
        return false;
    }
    return true;
}

bool jsonGids(const Json& data, const Json& layer, size_t count, std::vector<uint32_t>& gids, const std::string& name, std::string& error) {
    if (data.is_array()) {
        gids.clear();
        for (const Json& g : data) gids.push_back(g.is_number() ? uint32_t(g.get<double>()) : 0u);
        if (gids.size() != count) {
            error = "layer '" + name + "' has " + std::to_string(gids.size()) + " tiles, not " + std::to_string(count);
            return false;
        }
        return true;
    }
    if (!data.is_string()) {
        error = "layer '" + name + "' has no data";
        return false;
    }
    if (!decodeGids(data.get<std::string>(), jstr(layer, "encoding").empty() ? "base64" : jstr(layer, "encoding"), jstr(layer, "compression"), count, gids, error)) {
        error = "layer '" + name + "': " + error;
        return false;
    }
    return true;
}

bool jsonLayers(const Json& list, const Inherit& in, const std::filesystem::path& file, bool infinite, TiledMap& map, std::string& error, int depth) {
    if (!list.is_array()) return true;
    if (depth > 32) {
        error = "groups nested too deep";
        return false;
    }
    for (const Json& n : list) {
        if (!n.is_object()) continue;
        const std::string type = jstr(n, "type");
        Inherit mine;
        mine.offset = glm::vec2(jnum(n, "offsetx"), jnum(n, "offsety"));
        mine.parallax = glm::vec2(jnum(n, "parallaxx", 1.0f), jnum(n, "parallaxy", 1.0f));
        mine.opacity = jnum(n, "opacity", 1.0f);
        mine.tint = parseTiledColor(jstr(n, "tintcolor")).value_or(glm::vec4(1.0f));
        mine.visible = !n.contains("visible") || !n["visible"].is_boolean() || n["visible"].get<bool>();
        if (type == "group") {
            Inherit down = in;
            down.offset += mine.offset;
            down.parallax *= mine.parallax;
            down.opacity *= mine.opacity;
            down.tint *= mine.tint;
            down.visible = down.visible && mine.visible;
            if (n.contains("layers") && !jsonLayers(n["layers"], down, file, infinite, map, error, depth + 1)) return false;
            continue;
        }
        TiledLayer l;
        l.name = jstr(n, "name");
        l.offset = mine.offset;
        l.parallax = mine.parallax;
        l.opacity = mine.opacity;
        l.tint = mine.tint;
        l.visible = mine.visible;
        jsonProperties(n, l.properties);
        if (type == "tilelayer") {
            l.kind = TiledLayer::Kind::Tiles;
            if (const auto ch = n.find("chunks"); ch != n.end() && ch->is_array()) {
                std::vector<Chunk> chunks;
                for (const Json& c : *ch) {
                    Chunk k{ jint(c, "x"), jint(c, "y"), jint(c, "width"), jint(c, "height"), {} };
                    if (k.w <= 0 || k.h <= 0 || k.w > 4096 || k.h > 4096 || !c.contains("data") ||
                        !jsonGids(c["data"], n, size_t(k.w) * size_t(k.h), k.gids, l.name, error)) {
                        if (error.empty()) error = "layer '" + l.name + "' has a bad chunk";
                        return false;
                    }
                    chunks.push_back(std::move(k));
                }
                if (!assemble(l, chunks, error)) return false;
            } else {
                l.x = jint(n, "x");
                l.y = jint(n, "y");
                l.width = jint(n, "width");
                l.height = jint(n, "height");
                if (l.width <= 0 || l.height <= 0 || l.width > 65536 || l.height > 65536 || size_t(l.width) * size_t(l.height) > kMaxTiles) {
                    error = "layer '" + l.name + "' has a bad size";
                    return false;
                }
                if (!n.contains("data") || !jsonGids(n["data"], n, size_t(l.width) * size_t(l.height), l.gids, l.name, error)) {
                    if (error.empty()) error = "layer '" + l.name + "' has no data";
                    return false;
                }
            }
        } else if (type == "objectgroup") {
            l.kind = TiledLayer::Kind::Objects;
            if (const auto os = n.find("objects"); os != n.end() && os->is_array())
                for (const Json& o : *os) {
                    if (!o.is_object()) continue;
                    TiledObject ob;
                    ob.id = jint(o, "id");
                    ob.name = jstr(o, "name");
                    ob.type = o.contains("class") ? jstr(o, "class") : jstr(o, "type");
                    ob.x = jnum(o, "x");
                    ob.y = jnum(o, "y");
                    ob.width = jnum(o, "width");
                    ob.height = jnum(o, "height");
                    ob.rotation = jnum(o, "rotation");
                    ob.gid = o.contains("gid") && o["gid"].is_number() ? uint32_t(o["gid"].get<double>()) : 0u;
                    ob.visible = !o.contains("visible") || !o["visible"].is_boolean() || o["visible"].get<bool>();
                    ob.point = jbool(o, "point");
                    ob.ellipse = jbool(o, "ellipse");
                    if (o.contains("polygon")) ob.polygon = jsonPoints(o["polygon"]);
                    if (o.contains("polyline")) ob.polyline = jsonPoints(o["polyline"]);
                    if (const auto t = o.find("text"); t != o.end() && t->is_object()) ob.text = jstr(*t, "text");
                    jsonProperties(o, ob.properties);
                    l.objects.push_back(std::move(ob));
                }
        } else if (type == "imagelayer") {
            l.kind = TiledLayer::Kind::Image;
            if (const std::string img = jstr(n, "image"); !img.empty()) l.image = near(file, img);
        } else {
            continue;
        }
        applyInherit(l, in);
        map.layers.push_back(std::move(l));
    }
    return true;
}

bool loadTmj(const std::string& text, const std::filesystem::path& file, const TiledReader& readFile, TiledMap& map, std::string& error) {
    const Json root = khy::datafile::parseJsonSafe(text);
    if (root.is_discarded() || !root.is_object()) {
        error = "not valid JSON";
        return false;
    }
    if (root.contains("type") && jstr(root, "type") != "map") {
        error = "not a Tiled map (type '" + jstr(root, "type") + "')";
        return false;
    }
    map.orientation = root.contains("orientation") ? jstr(root, "orientation") : "orthogonal";
    map.width = jint(root, "width");
    map.height = jint(root, "height");
    map.tileWidth = jint(root, "tilewidth");
    map.tileHeight = jint(root, "tileheight");
    map.infinite = jbool(root, "infinite");
    map.background = parseTiledColor(jstr(root, "backgroundcolor"));
    jsonProperties(root, map.properties);
    if (const auto ts = root.find("tilesets"); ts != root.end() && ts->is_array())
        for (const Json& t : *ts) {
            if (!t.is_object()) continue;
            TiledTileset set;
            set.firstGid = jint(t, "firstgid", 1);
            if (const std::string src = jstr(t, "source"); !src.empty()) {
                const std::filesystem::path path = near(file, src);
                const std::optional<std::string> body = readFile(path);
                if (!body) {
                    error = "can't read tileset '" + src + "'";
                    return false;
                }
                if (path.extension() == ".tsx" || path.extension() == ".xml") {
                    XmlNode tsx;
                    if (!XmlReader(*body).document(tsx, error) || !xmlTileset(tsx, path, set, error)) {
                        error = concat("tileset '", src, "': ", error);
                        return false;
                    }
                } else {
                    const Json tj = khy::datafile::parseJsonSafe(*body);
                    if (tj.is_discarded() || !tj.is_object()) {
                        error = "tileset '" + src + "' is not valid JSON";
                        return false;
                    }
                    if (!jsonTileset(tj, path, set, error)) return false;
                }
            } else if (!jsonTileset(t, file, set, error)) {
                return false;
            }
            map.tilesets.push_back(std::move(set));
        }
    return !root.contains("layers") || jsonLayers(root["layers"], Inherit{}, file, map.infinite, map, error, 0);
}

} // namespace

double TiledProperty::asNumber(double fallback) const { return number<double>(value, fallback); }

const TiledTileset* TiledMap::tilesetFor(uint32_t gid) const {
    gid = tiledGid(gid);
    if (gid == 0) return nullptr;
    const TiledTileset* best = nullptr;
    for (const TiledTileset& t : tilesets)
        if (uint32_t(t.firstGid) <= gid && (!best || t.firstGid > best->firstGid)) best = &t;
    return best;
}

std::optional<glm::vec4> parseTiledColor(const std::string& text) {
    std::string s = text;
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() != 6 && s.size() != 8) return std::nullopt;
    uint32_t v = 0;
    if (std::from_chars(s.data(), s.data() + s.size(), v, 16).ec != std::errc()) return std::nullopt;
    const float a = s.size() == 8 ? float((v >> 24) & 0xFF) / 255.0f : 1.0f;
    return glm::vec4(float((v >> 16) & 0xFF) / 255.0f, float((v >> 8) & 0xFF) / 255.0f, float(v & 0xFF) / 255.0f, a);
}

bool loadTiledMap(const std::filesystem::path& file, const TiledReader& read, TiledMap& out, std::string& error) {
    out = TiledMap{};
    const std::optional<std::string> text = read(file);
    if (!text) {
        error = "can't read '" + file.string() + "'";
        return false;
    }
    const std::string ext = file.extension().string();
    bool json = ext == ".tmj" || ext == ".json";
    if (ext != ".tmx" && !json) {
        const size_t first = text->find_first_not_of(" \t\r\n\xEF\xBB\xBF");
        json = first != std::string::npos && (*text)[first] == '{';
    }
    if (!(json ? loadTmj(*text, file, read, out, error) : loadTmx(*text, file, read, out, error))) return false;
    if (out.orientation != "orthogonal" && out.orientation != "isometric") {
        error = "only orthogonal and isometric maps are supported, not " + out.orientation;
        return false;
    }
    if (out.orientation == "isometric" && out.infinite) {
        error = "isometric maps can't be infinite";
        return false;
    }
    if (out.tileWidth <= 0 || out.tileHeight <= 0) {
        error = "the map has no tile size";
        return false;
    }
    // The map's bounds: its size, or what its tile layers cover (infinite maps).
    if (out.infinite) {
        int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
        for (const TiledLayer& l : out.layers)
            if (l.kind == TiledLayer::Kind::Tiles && l.width > 0) {
                x0 = std::min(x0, l.x);
                y0 = std::min(y0, l.y);
                x1 = std::max(x1, l.x + l.width);
                y1 = std::max(y1, l.y + l.height);
            }
        if (x0 <= x1 && x0 != INT_MAX) {
            out.x = x0;
            out.y = y0;
            out.width = x1 - x0;
            out.height = y1 - y0;
        } else {
            out.width = out.height = 0;
        }
    }
    std::sort(out.tilesets.begin(), out.tilesets.end(), [](const TiledTileset& a, const TiledTileset& b) { return a.firstGid < b.firstGid; });
    return true;
}

} // namespace khy
