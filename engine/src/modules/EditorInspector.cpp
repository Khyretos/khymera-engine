// Credit: see khy/ToneMap.h.
// The inspector (phase 2, docs/EDITOR.md "The inspector"): every value of
// the selected thing as a property (khy/EditorProps.h), drawn in sections
// like Godot's inspector, each with its tooltip, unit, undo and a reset
// arrow. What can be saved is saved by Save (Ctrl+S): the mood's values in
// the game's moods folder, what scripts placed in editor_placed.json; the
// rest is live and each property's tooltip says so.

#include "EditorMaterialRows.h"
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/EditorEdits.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorProps.h"
#include "khy/EditorUi.h"
#include "khy/LightPortals.h"
#include "khy/Log.h"
#include "khy/LightProbes.h"
#include "khy/MaterialLibrary.h"
#include "khy/MaterialTuning.h"
#include "khy/PropMaterials.h"
#include "khy/Mood.h"
#include "khy/Picking.h"
#include "khy/ShadowMap.h"
#include "khy/ToneMap.h"
#include "khy/CodeCheck.h"
#include "khy/InputMap.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <typeinfo>
#if defined(__GNUG__) || defined(__clang__)
#include <cxxabi.h>
#endif
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
namespace nf = ui::icons::nf;
using editor::Prop;
using editor::PropKind;
using editor::PropValue;

namespace {

constexpr const char* kMoodKept = "Saved with the mood (Ctrl+S): written to the game's own copy in its moods folder.";
constexpr const char* kLiveKept = "Live only: not saved. The game's code sets it again when it runs.";
constexpr const char* kIdTip = "Its UUID: a name that never changes when the thing is renamed or moved. Scripts find it with scene.byId(id); the .khy registry and saved levels use it too.";
constexpr const char* kPlacedKept = "Saved (Ctrl+S) in the scripts folder's editor_placed.json and used again on the next run.";

glm::vec4 colourVec(ui::Colour c, float alpha = 1.0f) { return gui::toVec4(ui::colour(c, alpha)); }

float asFloat(const PropValue& v) { return std::holds_alternative<float>(v) ? std::get<float>(v) : 0.0f; }
glm::vec3 asVec(const PropValue& v) { return std::holds_alternative<glm::vec3>(v) ? std::get<glm::vec3>(v) : glm::vec3(0.0f); }
bool asBool(const PropValue& v) { return std::holds_alternative<bool>(v) && std::get<bool>(v); }
int asInt(const PropValue& v) { return std::holds_alternative<int>(v) ? std::get<int>(v) : 0; }

// A prop made in one line: section, name, tip, kind, then the details.
Prop prop(const char* section, const char* name, const char* tip, PropKind kind, std::function<PropValue()> get,
          std::function<void(const PropValue&)> set = {}, const char* kept = "", const char* unit = "", float min = 0.0f, float max = 0.0f,
          float speed = 0.01f) {
    Prop p;
    p.section = section;
    p.name = name;
    p.tip = tip;
    p.kind = kind;
    p.get = std::move(get);
    p.set = std::move(set);
    p.kept = kept;
    p.unit = unit;
    p.min = min;
    p.max = max;
    p.speed = speed;
    return p;
}

Prop readOnly(const char* section, const char* name, const char* tip, PropKind kind, std::function<PropValue()> get, const char* why,
              const char* unit = "") {
    Prop p = prop(section, name, tip, kind, std::move(get), {}, "", unit);
    p.readOnly = why;
    return p;
}

// What a module (a system) is for: the comment on its class in the engine's C++ list, found by its type (G551, Kees
// 10 Dec: "what does Input do? I've selected it but I'm not seeing anything").
std::string moduleAbout(const Module& m) {
    std::string type = typeid(m).name();
#if defined(__GNUG__) || defined(__clang__)
    int status = 0;
    if (char* d = abi::__cxa_demangle(type.c_str(), nullptr, nullptr, &status)) {
        if (status == 0) type = d;
        std::free(d);
    }
#endif
    for (const char* lead : { "class ", "struct " })
        if (type.rfind(lead, 0) == 0) type = type.substr(std::char_traits<char>::length(lead));
    const std::string want = "class " + type;
    for (const code::ApiEntry& e : code::cppApi())
        if (want == e.signature) return e.doc;
    return {};
}

// Height of the sun above the horizon from the way its light travels.
float elevationOf(const glm::vec3& travels) {
    const glm::vec3 d = glm::length(travels) > 1e-6f ? glm::normalize(travels) : glm::vec3(0.0f, -1.0f, 0.0f);
    return glm::degrees(std::asin(std::clamp(-d.y, -1.0f, 1.0f)));
}

Light* lightAt(Application& app, uint32_t slot) {
    Lighting& l = app.lighting();
    if (slot < uint32_t(Lighting::kMaxLights)) return &l.lights[slot];
    const size_t i = slot - uint32_t(Lighting::kMaxLights);
    return i < l.manyLights.size() ? &l.manyLights[i] : nullptr;
}

// Euler angles in degrees (pitch about x, yaw about y, roll about z, as
// glm::eulerAngles and glm::quat(angles) pair them) of a transform's rotation.
glm::vec3 eulerOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-6f) r[i] /= len;
    }
    return glm::degrees(glm::eulerAngles(glm::quat_cast(r)));
}

glm::vec3 scaleOf(const glm::mat4& m) { return { glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])) }; }

glm::mat4 trs(const glm::vec3& position, const glm::vec3& eulerDegrees, const glm::vec3& scale) {
    const glm::vec3 r = glm::radians(eulerDegrees);
    return glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(glm::quat(r)) * glm::scale(glm::mat4(1.0f), scale);
}

ui::Icon sectionIcon(const std::string& s) {
    if (s == "Transform" || s == "Placement") return tb::ArrowsMove;
    if (s == "Sun") return nf::WeatherDaySunny;
    if (s == "Fill light" || s == "Light") return tb::Bulb;
    if (s == "Shadows") return tbf::Circle;
    if (s == "Fog") return nf::WeatherFog;
    if (s == "Colour grade" || s == "Look") return tb::Palette;
    if (s == "Exposure and tone") return tb::SquareLetterC;
    if (s == "Camera") return tb::Camera;
    if (s == "Physics body") return tb::Circle;
    if (s == "Model") return tb::Package;
    if (s == "Probes") return tb::Braces;
    if (s == "Portal") return tb::AppWindow;
    if (s == "Module") return tb::Puzzle;
    if (s == "Mood") return tb::Bucket;
    if (s == "Live values" || s == "Info") return tb::InfoCircle;
    if (s == "Effect" || s.rfind("Layer ", 0) == 0) return tb::Sparkles;
    if (s == "Particles" || s == "By kind") return tb::Flame;
    if (s == "Sound" || s == "Hearing") return tb::Volume;
    if (s == "Timing" || s == "Timers") return tb::Stopwatch;
    if (s == "Script" || s == "What it made") return tb::FileCode;
    if (s == "Event" || s == "Listens to (hooks)" || s == "Who listens") return tb::Bolt;
    if (s == "Mesh" || s == "Balls" || s == "Liquid") return tb::BoxModel2;
    if (s == "Made of" || s == "Soft body") return tb::Stack2;
    if (s == "Look of the liquid") return tb::Palette;
    return tb::AdjustmentsHorizontal;
}

ui::Colour sectionHue(const std::string& s) {
    if (s == "Transform" || s == "Placement") return ui::Colour::Orange;
    if (s == "Sun" || s == "Fill light" || s == "Light") return ui::Colour::Warn;
    if (s == "Shadows") return ui::Colour::Periwinkle;
    if (s == "Fog" || s == "Mood" || s == "Exposure and tone") return ui::Colour::Cyan;
    if (s == "Colour grade" || s == "Look") return ui::Colour::Magenta;
    if (s == "Camera") return ui::Colour::Magenta;
    if (s == "Physics body") return ui::Colour::Teal;
    if (s == "Model") return ui::Colour::Periwinkle;
    if (s == "Probes" || s == "Portal") return ui::Colour::Lime;
    return ui::Colour::Slate;
}

// A widget made of several ImGui items: whether any was grabbed this frame
// (the undo step's "before") and whether one was let go after changing.
struct Grab {
    bool activated = false, released = false;
    int hovered = -1;          // which of the three numbers the mouse rests on (3: the swatch)
    const char* channel = nullptr; // its name ("x", "Red")
    void note(int k = -1, const char* name = nullptr) {
        activated |= gui::isItemActivated();
        released |= gui::isItemDeactivatedAfterEdit();
        if (k >= 0) ui::hasTip(); // the channel's name and value, drawn once per row (grab.hovered)
        if (k >= 0 && gui::isItemHovered(gui::HoveredFlags::ForTooltip)) {
            hovered = k;
            channel = name;
        }
    }
};

// Room kept at the right of the value for the reset arrow, when it shows (0: none).
float g_reserve = 0.0f;
float valueWidth() { return gui::contentRegionAvail().x - g_reserve; }

// The marks on the three numbers: x y z (Godot's red, green, blue) or a colour's r g b.
constexpr ui::Colour kChannel[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
constexpr const char* kAxisNames[] = { "x", "y", "z" };
constexpr float kWorldEdge = 100000.0f; // metres from the middle: a float still holds centimetres there
constexpr const char* kColourNames[] = { "Red", "Green", "Blue" };

// Along the field's bottom edge, not at its left: a narrow field (a colour's three numbers beside its swatch and chip)
// centres its number over the whole width, and a mark at the left covered the first digit ("1.00" read ".00").
void channelBar(const glm::vec2& at, const glm::vec2& size, int k) {
    const float h = std::max(2.0f, std::round(gui::fontSize() * 0.15f));
    gui::windowDrawList().addRectFilled(glm::vec2(at.x, at.y + size.y - h), at + size, ui::colour(kChannel[k]), 2.0f);
}

// Three numbers side by side, each marked with its channel's colour, in `width`.
bool dragThree(glm::vec3& v, float width, float speed, float lo, float hi, const char* format, const char* const names[3], Grab& grab) {
    bool changed = false;
    const float gap = std::round(gui::style().itemSpacing.x * 0.75f); // a little air between the numbers
    const float w = std::max(20.0f, (width - gap * 2.0f) / 3.0f);
    for (int k = 0; k < 3; ++k) {
        if (k) gui::sameLine(0.0f, gap);
        gui::pushId(k);
        gui::setNextItemWidth(w);
        const glm::vec2 at = gui::cursorScreenPos();
        changed |= gui::dragFloat("##c", &v[k], speed, lo, hi, format); // a typed number keeps to the limits too (GuiImGui.cpp)
        grab.note(k, names[k]);
        channelBar(at, gui::itemRectSize(), k);
        gui::popId();
    }
    return changed;
}

// A position, size or direction: x y z with Godot's coloured axis marks.
bool dragVec3(const char* id, glm::vec3& v, float speed, float lo, float hi, const char* format, Grab& grab) {
    gui::pushId(id);
    const bool changed = dragThree(v, valueWidth(), speed, lo, hi, format, kAxisNames, grab);
    gui::popId();
    return changed;
}

// A colour: red, green and blue numbers marked in their own colour, then a
// swatch that opens the picker (the wheel, hex, HSV). A chip before them picks how the numbers read (0-1, 0-255, hex).
// These colours have no alpha (a light's colour is its colour; how much of it there is the intensity), the chip's tip says so.
bool dragColour(const char* id, glm::vec3& v, bool hdr, float max, Grab& grab) {
    gui::pushId(id);
    const float gap = gui::style().itemInnerSpacing.x, swatch = gui::frameHeight();
    const float hi = hdr ? (max > 0.0f ? max : 100.0f) : 1.0f;
    bool changed = false;
    const float chip = gui::calcTextSize("0-255").x + gui::style().framePadding.x * 2.0f + gap;
    const float rest = valueWidth() - chip - gap;
    const int mode = ui::colourNotation();
    if (mode == 0) {
        changed = dragThree(v, rest - swatch - gap, 0.005f, 0.0f, hi, "%.2f", kColourNames, grab); // the picker shows more places
        gui::sameLine(0.0f, gap);
        const int flags = gui::ColorEditFlags::NoInputs | gui::ColorEditFlags::NoLabel | gui::ColorEditFlags::Float |
                          gui::ColorEditFlags::NoAlpha | (hdr ? gui::ColorEditFlags::HDR : 0);
        changed |= gui::colorEdit3("##pick", &v.x, flags);
        grab.note(3, "click for the colour picker");
        ui::colourChip(false);
    } else {
        // 0-255 numbers, or the hex code, in the picker's own field (the swatch opens the wheel as before).
        gui::setNextItemWidth(rest);
        changed = ui::colourEdit3("##pick", &v.x, hdr ? int(gui::ColorEditFlags::HDR) : 0);
        grab.note(3, mode == 1 ? "red, green, blue from 0 to 255" : "#RRGGBB");
    }
    gui::popId();
    return changed;
}

// A read-only x y z (or r g b): the numbers in boxes with the same marks, so
// live values read like the ones that can be changed.
void showThree(const glm::vec3& v, bool colour) {
    const float avail = valueWidth(), gap = std::round(gui::style().itemSpacing.x * 0.75f);
    const float swatch = colour ? gui::frameHeight() + gap : 0.0f;
    const float w = std::max(20.0f, (avail - swatch - gap * 2.0f) / 3.0f), h = gui::frameHeight();
    gui::DrawList dl = gui::windowDrawList();
    ui::pushFont(ui::font(ui::Font::Code));
    for (int k = 0; k < 3; ++k) {
        if (k) gui::sameLine(0.0f, gap);
        const glm::vec2 at = gui::cursorScreenPos();
        gui::dummy(glm::vec2(w, h));
        dl.addRect(at, glm::vec2(at.x + w, at.y + h), ui::colour(ui::Colour::Slate, 0.6f), gui::style().frameRounding);
        channelBar(at, glm::vec2(w, h), k);
        char text[32];
        std::snprintf(text, sizeof text, std::abs(v[k]) < 0.01f && v[k] != 0.0f ? "%.4f" : "%.2f", double(v[k]));
        const glm::vec2 sz = gui::calcTextSize(text);
        dl.addText(glm::vec2(at.x + (w - sz.x) * 0.5f, at.y + (h - sz.y) * 0.5f), ui::colour(ui::Colour::Muted), text);
    }
    gui::popFont();
    if (colour) {
        gui::sameLine(0.0f, gap);
        gui::colorButton("##swatch", glm::vec4(v.x, v.y, v.z, 1.0f), gui::ColorEditFlags::NoTooltip | gui::ColorEditFlags::Float | gui::ColorEditFlags::HDR);
    }
}

// The small icon before a property's name: what kind of value it is, at a glance.
// A colour's icon is drawn in that colour.
void kindIcon(const Prop& p, const PropValue& now) {
    ui::Icon icon;
    uint32_t tint;
    switch (p.kind) {
    case PropKind::Bool: icon = tb::ToggleLeft; tint = ui::colour(ui::Colour::Teal); break;
    case PropKind::Int: icon = tb::Number; tint = ui::colour(ui::Colour::Lime); break;
    case PropKind::Float: icon = p.unit.empty() ? tb::Number : tb::RulerMeasure; tint = ui::colour(ui::Colour::Lime); break;
    case PropKind::Angle: icon = tb::Compass; tint = ui::colour(ui::Colour::Cyan); break;
    case PropKind::Vec3: icon = tb::ArrowsMove; tint = ui::colour(ui::Colour::Periwinkle); break;
    case PropKind::Direction: icon = tb::Compass; tint = ui::colour(ui::Colour::Warn); break;
    case PropKind::Colour:
    case PropKind::ColourHdr: {
        icon = tb::Palette;
        glm::vec3 c = std::holds_alternative<glm::vec3>(now) ? std::get<glm::vec3>(now) : glm::vec3(1.0f);
        const float peak = std::max({ c.x, c.y, c.z, 1.0f });
        c /= peak; // a light brighter than white still shows its hue
        tint = gui::toU32(glm::vec4(std::sqrt(c.x), std::sqrt(c.y), std::sqrt(c.z), 1.0f)); // about sRGB, to look like the swatch
        break;
    }
    case PropKind::Choice: icon = tb::ListNumbers; tint = ui::colour(ui::Colour::Magenta); break;
    case PropKind::Text: icon = tb::Quote; tint = ui::colour(ui::Colour::Orange); break;
    default: icon = tb::Number; tint = ui::colour(ui::Colour::Slate); break;
    }
    if (!p.editable()) tint = (tint & 0x00FFFFFFu) | 0x8C000000u; // read only: dimmer
    ui::icon(icon, tint);
    gui::sameLine(0.0f, gui::style().itemInnerSpacing.x);
}

} // namespace

// The "Made of" section (task 220): a shared material's numbers, edited live in MaterialLibrary::shared().
// A "Made of" material's picture (MaterialInfo::texture), set here and kept in material_looks.json: breakables made of
// it show it on their pieces' outer faces at once.
void materialLookProps(const std::string& made, ScriptModule& scripts, std::vector<Prop>& out, const std::string& section) {
    const char* sec = section.c_str();
    constexpr const char* kept = "Saved to material_looks.json in the game's folder, for everything made of this material.";
    ScriptModule* s = &scripts;
    auto look = [made] { return MaterialLibrary::shared().find(made); };
    auto save = [s, made](const MaterialLook& l) {
        std::string why;
        if (!s->setMaterialLook(made, l, &why)) log::get("Editor")->warn("material look not saved: {}", why);
    };
    Prop texture = prop(sec, "Texture", "The picture on the outer faces of breakables made of it: type a path, drop one from Assets > Textures, "
                        "or pick one from the list (the game's textures/ and models/ images). Empty: plain colour.", PropKind::Text,
                        [look] { const MaterialInfo* m = look(); return PropValue(m ? m->texture : std::string()); },
                        [s, save](const PropValue& v) {
                            const std::string* file = std::get_if<std::string>(&v);
                            MaterialLook l;
                            l.texture = file && !file->empty() ? s->storedTexturePath(*file) : std::string();
                            save(l);
                        },
                        kept);
    texture.drop = "KHY_TEXTURE";
    // The images beside the game and beside the current one (a pack's Textures folder).
    texture.choices.emplace_back();
    std::vector<std::filesystem::path> folders;
    if (const std::string file = s->materialLooksFile(); !file.empty()) {
        const std::filesystem::path game = std::filesystem::path(file).parent_path();
        folders = { game / "textures", game / "models" };
    }
    if (const MaterialInfo* m = look(); m && !m->texture.empty())
        if (const std::string file = s->resolveTexture(m->texture); !file.empty()) folders.push_back(std::filesystem::path(file).parent_path());
    for (const std::filesystem::path& folder : folders) {
        std::error_code ec;
        std::vector<std::string> found;
        for (std::filesystem::recursive_directory_iterator it(folder, ec), end; !ec && it != end && found.size() < 300; it.increment(ec)) {
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga") found.push_back(s->storedTexturePath(it->path().string()));
        }
        std::sort(found.begin(), found.end());
        for (std::string& f : found)
            if (std::find(texture.choices.begin(), texture.choices.end(), f) == texture.choices.end()) texture.choices.push_back(std::move(f));
    }
    out.push_back(std::move(texture));
    out.push_back(prop(sec, "Texture size", "How many metres one repeat of the picture covers: smaller shows it smaller and more often.",
                       PropKind::Float, [look] { const MaterialInfo* m = look(); return PropValue(m ? m->textureSize : 1.0f); },
                       [save](const PropValue& v) {
                           MaterialLook l;
                           l.textureSize = asFloat(v);
                           save(l);
                       },
                       kept, "m", 0.05f, 20.0f));
    out.push_back(prop(sec, "Texture tint", "The picture is multiplied by this colour: white shows it as it is, red paints it red.", PropKind::Colour,
                       [look] { // stored as the file writes colours (sRGB); the inspector edits linear light
                           const MaterialInfo* m = look();
                           return PropValue(glm::pow(m ? m->textureTint : glm::vec3(1.0f), glm::vec3(2.2f)));
                       },
                       [save](const PropValue& v) {
                           MaterialLook l;
                           l.textureTint = glm::pow(glm::max(asVec(v), glm::vec3(0.0f)), glm::vec3(1.0f / 2.2f));
                           save(l);
                       },
                       kept));
}

void madeOfProps(const std::string& made, std::vector<Prop>& out, const char* kept) {
    // The ranges are the ones a materials file allows (MaterialLibrary's parser), so an edit can always be saved.
    constexpr const char* sec = "Made of";
    const char* shared = kept ? kept
                              : "Every object made of this material shares these numbers: changing one changes them all. Dented "
                                "plates read it at their next hit; walls and other breakables when they are built again "
                                "(Rebuild the scene). Live: the Material Editor's Save keeps it in the game's materials.json.";
    auto get = [made](auto field) {
        return [made, field] {
            const MaterialInfo* m = MaterialLibrary::shared().find(made);
            return PropValue(m ? m->*field : 0.0f);
        };
    };
    auto put = [made](auto field, float lo, float hi) {
        return [made, field, lo, hi](const PropValue& v) {
            const MaterialInfo* m = MaterialLibrary::shared().find(made);
            if (!m) return;
            MaterialInfo next = *m;
            next.*field = std::clamp(asFloat(v), lo, hi);
            MaterialLibrary::shared().set(next);
        };
    };
    out.push_back(readOnly(sec, "Material", "The shared material it is made of: its name and what it does when hit.", PropKind::Text,
                           [made] {
                               const MaterialInfo* m = MaterialLibrary::shared().find(made);
                               return PropValue(m ? m->sign() : made);
                           },
                           "The game says what each object is made of (MaterialLibrary::tagBody, or the breakable's material)."));
    out.push_back(prop(sec, "Density", "How heavy each cubic metre is: water is 1000, steel 7850. Its weight follows from it.", PropKind::Float,
                       get(&MaterialInfo::density), put(&MaterialInfo::density, 1.0f, 1.0e5f), shared, "kg/m3", 1.0f, 30000.0f, 10.0f));
    out.push_back(prop(sec, "Crush strength", "How hard it can be pressed before it crushes (compression): concrete 25, steel 250.",
                       PropKind::Float, get(&MaterialInfo::compression), put(&MaterialInfo::compression, 0.001f, 1.0e7f), shared, "MPa", 0.0f,
                       2000.0f, 1.0f));
    out.push_back(prop(sec, "Pull strength", "How hard it can be pulled before it snaps (tension): concrete 1.2, steel 250.", PropKind::Float,
                       get(&MaterialInfo::tension), put(&MaterialInfo::tension, 0.001f, 1.0e7f), shared, "MPa", 0.0f, 2000.0f, 1.0f));
    out.push_back(prop(sec, "Shear strength", "How hard it can be slid along itself before it gives (shear).", PropKind::Float,
                       get(&MaterialInfo::shear), put(&MaterialInfo::shear, 0.001f, 1.0e7f), shared, "MPa", 0.0f, 2000.0f, 1.0f));
    out.push_back(prop(sec, "Hit strength", "How big a blow a square metre of it takes before a piece breaks off. Higher: hits break less.",
                       PropKind::Float, get(&MaterialInfo::hitStrength), put(&MaterialInfo::hitStrength, 1.0f, 1.0e13f), shared, "N s/m2", 0.0f,
                       100000.0f, 10.0f));
    out.push_back(prop(sec, "Per-cell strength", "How much stronger or weaker each piece is than the rest (0 to 0.9): higher, and a wall "
                       "gives at its weak spots first instead of all at once.",
                       PropKind::Float, get(&MaterialInfo::cellSpread), put(&MaterialInfo::cellSpread, 0.0f, 0.9f), shared, "", 0.0f, 0.9f));
    Prop breaks = prop(sec, "Breaks by", "How it gives way: shatter (glass), burst (tempered glass), crack (car glass), splinter (wood), "
                       "crumble (brick), bend (steel), tear (aluminium), none (never breaks).",
                       PropKind::Choice,
                       [made] {
                           const MaterialInfo* m = MaterialLibrary::shared().find(made);
                           return PropValue(m ? int(m->breaks) : 0);
                       },
                       [made](const PropValue& v) {
                           const MaterialInfo* m = MaterialLibrary::shared().find(made);
                           if (!m) return;
                           MaterialInfo next = *m;
                           next.breaks = BreakStyle(std::clamp(asInt(v), 0, kBreakStyleCount - 1));
                           MaterialLibrary::shared().set(next);
                       },
                       shared);
    for (int i = 0; i < kBreakStyleCount; ++i) breaks.choices.push_back(breakStyleName(BreakStyle(i)));
    out.push_back(std::move(breaks));
    out.push_back(prop(sec, "Piece size", "About how big the pieces it breaks into are.", PropKind::Float, get(&MaterialInfo::piece),
                       put(&MaterialInfo::piece, 0.02f, 5.0f), shared, "m", 0.02f, 5.0f));
    out.push_back(prop(sec, "Grain", "Wood: its pieces are this many times longer along the grain than across. 1 = no grain.", PropKind::Float,
                       get(&MaterialInfo::grain), put(&MaterialInfo::grain, 1.0f, 10.0f), shared, "x", 1.0f, 10.0f));
    out.push_back(prop(sec, "Deepest dent", "The deepest a hit can bend it in. 0 = it doesn't dent.", PropKind::Float, get(&MaterialInfo::dent),
                       put(&MaterialInfo::dent, 0.0f, 1.0f), shared, "m", 0.0f, 1.0f, 0.001f));
    out.push_back(prop(sec, "Tears at stretch", "How far its surface may stretch in a dent before it tears: lower tears sooner. 0 = never tears.",
                       PropKind::Float, get(&MaterialInfo::stretch), put(&MaterialInfo::stretch, 0.0f, 10.0f), shared, "", 0.0f, 10.0f));
    out.push_back(prop(sec, "Bends at hit", "In a building's frame: a hit this hard bends a beam of it where it lands, instead of breaking it; "
                       "the beam kinks and holds until bent far. 0 = it doesn't bend.",
                       PropKind::Float, get(&MaterialInfo::bendStrength), put(&MaterialInfo::bendStrength, 0.0f, 1.0e13f), shared, "N s/m2", 0.0f,
                       100000.0f, 10.0f));
    out.push_back(prop(sec, "Folds at", "A blow at least this hard folds a plate along a line instead of only denting it. 0 = it doesn't fold.",
                       PropKind::Float, get(&MaterialInfo::crease), put(&MaterialInfo::crease, 0.0f, 1.0e9f), shared, "J", 0.0f, 100000.0f,
                       10.0f));
}

std::vector<Prop> EditorModule::props(const Item& item) const {
    std::vector<Prop> out;
    if (!m_app) return out;
    Application* app = m_app;
    EditorModule* self = const_cast<EditorModule*>(this);

    // The mood as it was when the editor first saw it: the reset arrows go
    // back to that (the file's values), not to the engine's defaults.
    if (m_moodOriginal.name != app->mood().name || m_moodOriginal.file != app->mood().file) m_moodOriginal = app->mood();
    const Mood& original = m_moodOriginal;
    // A value of the mood: read from it, written by changing a copy and putting it back.
    auto moodProp = [&](const char* section, const char* name, const char* tip, PropKind kind, const std::function<PropValue(const Mood&)>& get,
                        const std::function<void(Mood&, const PropValue&)>& set, const char* unit = "", float min = 0.0f, float max = 0.0f,
                        float speed = 0.01f, const char* kept = kMoodKept) {
        out.push_back(prop(section, name, tip, kind, [app, get] { return get(app->mood()); },
                           [app, self, set](const PropValue& v) {
                               Mood m = app->mood();
                               set(m, v);
                               app->setMoodValues(m);
                               self->m_moodEdited = true;
                           },
                           kept, unit, min, max, speed));
        out.back().reset = get(original);
    };
    const bool hasMood = !app->mood().name.empty();

    auto sunProps = [&] {
        moodProp("Sun", "From", "Where the sun stands around the horizon: 0 is north (-z), 90 east (+x).", PropKind::Angle,
                 [](const Mood& m) { return PropValue(m.sunAzimuthDegrees); }, [](Mood& m, const PropValue& v) { m.sunAzimuthDegrees = asFloat(v); },
                 "", -360.0f, 360.0f, 0.5f);
        moodProp("Sun", "Height", "How high the sun stands above the horizon: 0 is sunrise or sunset, 90 straight overhead, below 0 night.",
                 PropKind::Angle,
                 [app](const Mood& m) { return PropValue(m.sunElevationDegrees.value_or(elevationOf(app->lighting().lights[0].direction))); },
                 [](Mood& m, const PropValue& v) { m.sunElevationDegrees = asFloat(v); }, "", -10.0f, 90.0f, 0.25f);
        moodProp("Sun", "Colour", "The sunlight's colour (linear). Brighter than white is allowed: that is what Strength is for, though.",
                 PropKind::ColourHdr, [app](const Mood& m) { return PropValue(m.sunColor.value_or(app->lighting().lights[0].color)); },
                 [](Mood& m, const PropValue& v) { m.sunColor = asVec(v); }, "", 0.0f, 4.0f);
        moodProp("Sun", "Strength", "How strong the sunlight is. 2 to 3 is a clear day with exposure 1.", PropKind::Float,
                 [](const Mood& m) { return PropValue(m.sunIntensity); }, [](Mood& m, const PropValue& v) { m.sunIntensity = asFloat(v); }, "", 0.0f,
                 20.0f, 0.02f);
        moodProp("Fill light", "Colour", "The soft light from the side away from the sun: usually the sky's blue.", PropKind::ColourHdr,
                 [](const Mood& m) { return PropValue(m.fillColor); }, [](Mood& m, const PropValue& v) { m.fillColor = asVec(v); }, "", 0.0f, 4.0f);
        moodProp("Fill light", "Strength", "How strong the fill light is. 0 turns it off.", PropKind::Float,
                 [](const Mood& m) { return PropValue(m.fillIntensity); }, [](Mood& m, const PropValue& v) { m.fillIntensity = asFloat(v); }, "", 0.0f,
                 10.0f, 0.01f);
        out.push_back(prop("Shadows", "Sun shadows", "Whether the sun casts shadows (the player's graphics setting can turn them off too).",
                           PropKind::Bool, [app] { return PropValue(app->lighting().shadowsEnabled); },
                           [app](const PropValue& v) { app->lighting().shadowsEnabled = asBool(v); }, kLiveKept));
        out.push_back(readOnly("Shadows", "Shadow distance", "How far from the camera the sun's shadows reach.", PropKind::Float,
                               [] { return PropValue(80.0f); }, "The engine's fixed reach (Application.cpp kShadowDistance) for now.", "m"));
        out.push_back(readOnly("Shadows", "Cascades", "How many slices the sun's shadow is cut into, nearest sharpest.", PropKind::Int,
                               [] { return PropValue(int(ShadowMap::kCascades)); }, "Fixed by the shadow map (khy/ShadowMap.h)."));
        out.push_back(readOnly("Live values", "Light travels", "Which way the sunlight goes, worked out from From and Height.", PropKind::Vec3,
                               [app] { return PropValue(app->lighting().lights[0].direction); }, "Follows From and Height above."));
    };

    switch (item.kind) {
    case Item::Kind::Camera: {
        auto cam = [app]() -> Camera& { return app->gameCamera(); }; // the game's, not the free camera the view may draw from
        out.push_back(prop("Camera", "Position", "Where the camera is, in metres (y is up).", PropKind::Vec3,
                           [cam] { return PropValue(cam().position); }, [cam](const PropValue& v) { cam().position = asVec(v); }, kLiveKept, "m", 0.0f,
                           0.0f, 0.02f));
        out.push_back(prop("Camera", "Looks at", "The point the camera aims at.", PropKind::Vec3, [cam] { return PropValue(cam().target); },
                           [cam](const PropValue& v) { cam().target = asVec(v); }, kLiveKept, "m", 0.0f, 0.0f, 0.02f));
        out.push_back(prop("Camera", "Field of view", "How wide the camera sees, top to bottom (side to side on a tall screen).", PropKind::Angle,
                           [cam] { return PropValue(cam().fovDegrees); }, [cam](const PropValue& v) { cam().fovDegrees = asFloat(v); }, kLiveKept, "",
                           10.0f, 120.0f, 0.2f));
        out.back().reset = PropValue(45.0f);
        out.push_back(prop("Camera", "Near", "The closest distance it draws. Too small makes far surfaces flicker.", PropKind::Float,
                           [cam] { return PropValue(cam().nearPlane); }, [cam](const PropValue& v) { cam().nearPlane = asFloat(v); }, kLiveKept, "m",
                           0.001f, 10.0f, 0.001f));
        out.push_back(prop("Camera", "Far", "The farthest distance it draws.", PropKind::Float, [cam] { return PropValue(cam().farPlane); },
                           [cam](const PropValue& v) { cam().farPlane = asFloat(v); }, kLiveKept, "m", 1.0f, 100000.0f, 1.0f));
        out.push_back(readOnly("Live values", "Distance", "How far the camera is from the point it looks at.", PropKind::Float,
                               [cam] { return PropValue(glm::length(cam().target - cam().position)); }, "Follows Position and Looks at.", "m"));
        break;
    }
    case Item::Kind::Look: {
        if (!hasMood) {
            out.push_back(readOnly("Mood", "Mood", "The named look (sky, sun, fog, colour) the scene uses.", PropKind::Text,
                                   [] { return PropValue(std::string("none: the look comes from code")); }, "No mood was set by the game."));
        } else {
            out.push_back(readOnly("Mood", "Name", "The named look (sky, sun, fog, colour) the scene uses: khy/Mood.h.", PropKind::Text,
                                   [app] { return PropValue(app->mood().name); }, "Pick another mood from the game's code or KHY_MOOD."));
            out.push_back(readOnly("Mood", "File", "Where the mood was read from. Save writes the game's own copy.", PropKind::Text,
                                   [app] { return PropValue(app->mood().file.generic_string()); }, "The file it came from."));
        }
        if (hasMood) {
            // G264: the mood's own clouds (drawn over a gradient sky, and over the gradient that stands in for a missing picture).
            moodProp("Sky", "Clouds", "How much of the sky the drifting clouds cover: 0 clear, 1 overcast. Over a gradient sky; a sky picture has its own.",
                     PropKind::Float, [](const Mood& m) { return PropValue(m.clouds); }, [](Mood& m, const PropValue& v) { m.clouds = asFloat(v); }, "",
                     0.0f, 1.0f, 0.01f);
            moodProp("Sky", "Cloud wind", "How fast the clouds drift, in metres a second at the ground (they move three times that up there).",
                     PropKind::Float, [](const Mood& m) { return PropValue(m.cloudWind); }, [](Mood& m, const PropValue& v) { m.cloudWind = asFloat(v); },
                     "", 0.0f, 60.0f, 0.1f);
        }
        if (hasMood)
            moodProp("Exposure and tone", "Exposure", "Overall brightness before the tone curve. 1 is neutral, 2 twice as bright.", PropKind::Float,
                     [](const Mood& m) { return PropValue(m.exposure); }, [](Mood& m, const PropValue& v) { m.exposure = asFloat(v); }, "", 0.05f, 8.0f,
                     0.01f);
        else {
            out.push_back(prop("Exposure and tone", "Exposure", "Overall brightness before the tone curve. 1 is neutral.", PropKind::Float,
                               [app] { return PropValue(app->lighting().exposure); }, [app](const PropValue& v) { app->lighting().exposure = asFloat(v); },
                               kLiveKept, "", 0.05f, 8.0f, 0.01f));
            out.back().reset = PropValue(1.0f);
        }
        {
            Prop p = prop("Exposure and tone", "Tone curve", "How scene light becomes screen colour. AgX keeps bright colours from going flat.",
                          PropKind::Choice, [app] { return PropValue(int(app->lighting().toneMapper)); },
                          [app](const PropValue& v) { app->lighting().toneMapper = ToneMapper(asInt(v)); }, kLiveKept);
            p.choices = { "AgX", "ACES", "Reinhard", "None" };
            p.reset = PropValue(0);
            out.push_back(std::move(p));
        }
        out.push_back(prop("Exposure and tone", "Ambient (no sky)", "The light everything gets when there is no sky to light it.", PropKind::Colour,
                           [app] { return PropValue(app->lighting().ambientColor); },
                           [app](const PropValue& v) { app->lighting().ambientColor = asVec(v); }, kLiveKept));
        if (hasMood) {
            sunProps();
            moodProp("Fog", "Fog on", "Height fog: thick near the ground, thinning upwards.", PropKind::Bool,
                     [](const Mood& m) { return PropValue(m.fog.enabled); }, [](Mood& m, const PropValue& v) { m.fog.enabled = asBool(v); }, "", 0.0f,
                     0.0f, 0.01f, kMoodKept);
            moodProp("Fog", "Density", "How thick the fog is at its height, per metre. 0.001 is a light haze, 0.05 a thick fog.", PropKind::Float,
                     [](const Mood& m) { return PropValue(m.fog.density); }, [](Mood& m, const PropValue& v) { m.fog.density = asFloat(v); }, "/m",
                     0.0f, 0.2f, 0.0001f);
            moodProp("Fog", "Height falloff", "How fast it thins going up, per metre: larger hugs the ground.", PropKind::Float,
                     [](const Mood& m) { return PropValue(m.fog.heightFalloff); },
                     [](Mood& m, const PropValue& v) { m.fog.heightFalloff = asFloat(v); }, "/m", 0.0001f, 10.0f, 0.001f);
            moodProp("Fog", "Height", "The world height where the fog is as thick as Density.", PropKind::Float,
                     [](const Mood& m) { return PropValue(m.fog.height); }, [](Mood& m, const PropValue& v) { m.fog.height = asFloat(v); }, "m", 0.0f,
                     0.0f, 0.05f);
            moodProp("Fog", "Most opacity", "The most the fog may hide, so far mountains don't vanish completely. 1 lets it hide all.",
                     PropKind::Float, [](const Mood& m) { return PropValue(m.fog.maxOpacity); },
                     [](Mood& m, const PropValue& v) { m.fog.maxOpacity = asFloat(v); }, "", 0.0f, 1.0f, 0.005f);
            moodProp("Fog", "Sky distance", "How many metres of air the sky is seen through; 0 = all of it (a hard line at the horizon of an empty sky).",
                     PropKind::Float, [](const Mood& m) { return PropValue(m.fog.skyDistance); },
                     [](Mood& m, const PropValue& v) { m.fog.skyDistance = asFloat(v); }, "m", 0.0f, 100000.0f, 10.0f);
            moodProp("Fog", "Glow to the sun", "How much the fog shines looking towards the sun.", PropKind::Float,
                     [](const Mood& m) { return PropValue(m.fog.sunScatter); }, [](Mood& m, const PropValue& v) { m.fog.sunScatter = asFloat(v); }, "",
                     0.0f, 10.0f, 0.01f);
            moodProp("Fog", "Colour from sky", "Take the fog's colour from the sky's horizon (on) or use Colour below (off).", PropKind::Bool,
                     [](const Mood& m) { return PropValue(m.fog.colorFromSky); }, [](Mood& m, const PropValue& v) { m.fog.colorFromSky = asBool(v); },
                     "", 0.0f, 0.0f, 0.01f, kLiveKept);
            moodProp("Fog", "Colour", "The fog's own colour, when it doesn't come from the sky.", PropKind::Colour,
                     [](const Mood& m) { return PropValue(m.fog.color); }, [](Mood& m, const PropValue& v) { m.fog.color = asVec(v); }, "", 0.0f, 0.0f,
                     0.01f, kLiveKept);
            moodProp("Colour grade", "Saturation", "How colourful: 0 is grey, 1 unchanged, above 1 more colourful.", PropKind::Float,
                     [](const Mood& m) { return PropValue(m.grade.saturation); }, [](Mood& m, const PropValue& v) { m.grade.saturation = asFloat(v); },
                     "", 0.0f, 3.0f, 0.005f, kLiveKept);
            moodProp("Colour grade", "Slope", "Multiplies each colour channel (film grading's gain): 1 is unchanged.", PropKind::Vec3,
                     [](const Mood& m) { return PropValue(m.grade.slope); }, [](Mood& m, const PropValue& v) { m.grade.slope = asVec(v); }, "", 0.0f,
                     4.0f, 0.005f, kLiveKept);
            moodProp("Colour grade", "Offset", "Adds to each channel (lifts or lowers the darks): 0 is unchanged.", PropKind::Vec3,
                     [](const Mood& m) { return PropValue(m.grade.offset); }, [](Mood& m, const PropValue& v) { m.grade.offset = asVec(v); }, "", -1.0f,
                     1.0f, 0.002f, kLiveKept);
            moodProp("Colour grade", "Power", "Bends each channel's curve (the mids): 1 is unchanged.", PropKind::Vec3,
                     [](const Mood& m) { return PropValue(m.grade.power); }, [](Mood& m, const PropValue& v) { m.grade.power = asVec(v); }, "", 0.1f,
                     4.0f, 0.005f, kLiveKept);
        }
        break;
    }
    case Item::Kind::Light: {
        Light* li = lightAt(*app, item.id);
        if (!li) break;
        const uint32_t slot = item.id;
        // The sun and the fill light are the mood's: their values are the mood's, saved with it.
        if (slot == 0 && li->isDirectional && hasMood) {
            sunProps();
            break;
        }
        if (slot == 1 && li->isDirectional && hasMood) {
            sunProps();
            out.erase(std::remove_if(out.begin(), out.end(), [](const Prop& p) { return p.section == "Sun" || p.section == "Live values"; }),
                      out.end());
            break;
        }
        auto* scripts = app->getModule<ScriptModule>();
        const std::string key = scripts ? scripts->lightKey(int(slot)) : std::string();
        auto at = [app, slot]() -> Light* { return lightAt(*app, slot); };
        if (scripts && !key.empty()) {
            // The light's UUID (task 234): scene.byId finds it from a script, and it stays when the script is edited.
            out.push_back(readOnly("Identity", "ID", kIdTip, PropKind::Text, [scripts, slot] { return PropValue(scripts->lightEntityId(int(slot))); },
                                   "Made from the project's id and where the script placed it; saved ids win."));
        }
        out.push_back(readOnly("Light", "Type", "Directional lights shine the same way everywhere (like the sun); point lights shine from a place.",
                               PropKind::Text, [at] { return PropValue(std::string(at() && at()->isDirectional ? "directional" : "point")); },
                               "Fixed when the light is made."));
        if (!key.empty()) {
            // A light a script placed (light.point): position, colour, strength and range are kept by Save.
            out.push_back(readOnly("Light", "Saved as", "Its stable name for saved edits: the script and which of its light.point calls made it.",
                                   PropKind::Text, [key] { return PropValue(key); }, "Made from where the script placed it."));
            auto edit = [self, at, key](auto change) {
                Light* t = at();
                if (!t) return;
                LightOverride o{ t->position, t->color, t->intensity, t->range, t->enabled };
                change(o);
                self->applyLight(key, o);
            };
            out.push_back(prop("Light", "Position", "Where the light is, in metres.", PropKind::Vec3,
                               [at] { return PropValue(at() ? at()->position : glm::vec3(0.0f)); },
                               [edit](const PropValue& v) { edit([&](LightOverride& o) { o.position = asVec(v); }); }, kPlacedKept, "m", 0.0f, 0.0f,
                               0.02f));
            out.push_back(prop("Light", "Colour", "The light's colour (linear). Above 1 is brighter.", PropKind::ColourHdr,
                               [at] { return PropValue(at() ? at()->color : glm::vec3(1.0f)); },
                               [edit](const PropValue& v) { edit([&](LightOverride& o) { o.color = asVec(v); }); }, kPlacedKept, "", 0.0f, 16.0f));
            out.push_back(prop("Light", "Strength", "How strong the light is.", PropKind::Float,
                               [at] { return PropValue(at() ? at()->intensity : 0.0f); },
                               [edit](const PropValue& v) { edit([&](LightOverride& o) { o.intensity = asFloat(v); }); }, kPlacedKept, "", 0.0f, 100.0f,
                               0.02f));
            out.push_back(prop("Light", "Range", "How far it reaches before fading out to nothing. 0 reaches everywhere.", PropKind::Float,
                               [at] { return PropValue(at() ? at()->range : 0.0f); },
                               [edit](const PropValue& v) { edit([&](LightOverride& o) { o.range = asFloat(v); }); }, kPlacedKept, "m", 0.0f, 500.0f,
                               0.05f));
        } else {
            if (slot < uint32_t(Lighting::kMaxLights))
                out.push_back(prop("Light", "On", "Whether the light shines.", PropKind::Bool, [at] { return PropValue(at() && at()->enabled); },
                                   [at](const PropValue& v) {
                                       if (Light* t = at()) t->enabled = asBool(v);
                                   },
                                   kLiveKept));
            if (li->isDirectional)
                out.push_back(prop("Light", "Travels", "Which way the light goes (normalised).", PropKind::Direction,
                                   [at] { return PropValue(at() ? at()->direction : glm::vec3(0.0f, -1.0f, 0.0f)); },
                                   [at](const PropValue& v) {
                                       if (Light* t = at()) t->direction = asVec(v);
                                   },
                                   kLiveKept, "", -1.0f, 1.0f, 0.01f));
            else
                out.push_back(prop("Light", "Position", "Where the light is, in metres.", PropKind::Vec3,
                                   [at] { return PropValue(at() ? at()->position : glm::vec3(0.0f)); },
                                   [at](const PropValue& v) {
                                       if (Light* t = at()) t->position = asVec(v);
                                   },
                                   kLiveKept, "m", 0.0f, 0.0f, 0.02f));
            out.push_back(prop("Light", "Colour", "The light's colour (linear). Above 1 is brighter.", PropKind::ColourHdr,
                               [at] { return PropValue(at() ? at()->color : glm::vec3(1.0f)); },
                               [at](const PropValue& v) {
                                   if (Light* t = at()) t->color = asVec(v);
                               },
                               kLiveKept, "", 0.0f, 16.0f));
            out.push_back(prop("Light", "Strength", "How strong the light is.", PropKind::Float, [at] { return PropValue(at() ? at()->intensity : 0.0f); },
                               [at](const PropValue& v) {
                                   if (Light* t = at()) t->intensity = asFloat(v);
                               },
                               kLiveKept, "", 0.0f, 100.0f, 0.02f));
            if (!li->isDirectional)
                out.push_back(prop("Light", "Range", "How far it reaches before fading out to nothing. 0 reaches everywhere.", PropKind::Float,
                                   [at] { return PropValue(at() ? at()->range : 0.0f); },
                                   [at](const PropValue& v) {
                                       if (Light* t = at()) t->range = asFloat(v);
                                   },
                                   kLiveKept, "m", 0.0f, 500.0f, 0.05f));
        }
        if (!li->isDirectional && slot < uint32_t(Lighting::kMaxLights)) {
            out.push_back(prop("Shadows", "Casts shadows", "Point-light shadows: six extra shadow passes for this light, so off unless needed.",
                               PropKind::Bool, [at] { return PropValue(at() && at()->castsShadows); },
                               [at](const PropValue& v) {
                                   if (Light* t = at()) t->castsShadows = asBool(v);
                               },
                               kLiveKept));
            out.push_back(prop("Shadows", "Shadow reach", "How far from the light its shadows are drawn.", PropKind::Float,
                               [at] { return PropValue(at() ? at()->shadowRange : 0.0f); },
                               [at](const PropValue& v) {
                                   if (Light* t = at()) t->shadowRange = asFloat(v);
                               },
                               kLiveKept, "m", 0.5f, 200.0f, 0.1f));
        }
        break;
    }
    case Item::Kind::Model: {
        auto* models = app->getModule<ModelModule>();
        if (!models) break;
        const uint32_t id = item.id;
        auto* scripts = app->getModule<ScriptModule>();
        const std::string key = scripts ? scripts->placedKey(id) : std::string();
        if (scripts) {
            // The model's UUID (task 234): scene.byId finds it from a script. Things the engine itself made have one for this run only.
            out.push_back(readOnly("Identity", "ID", kIdTip, PropKind::Text, [scripts, id] { return PropValue(scripts->entityId(id)); },
                                   key.empty() ? "Not placed by a script or the editor: this id lasts until the game stops."
                                               : "Made from the project's id and where the script placed it; saved ids win."));
        }
        if (!key.empty()) {
            // Placed by a script: position, turn, scale, tint and shown are kept by Save.
            auto now = [models, id] {
                PlacedOverride p = decomposePlacement(models->transform(id));
                p.tint = models->instanceTint(id);
                p.visible = models->instanceVisible(id);
                return p;
            };
            auto edit = [self, now, key](auto change) {
                PlacedOverride p = now();
                change(p);
                self->applyPlacement(key, p);
            };
            out.push_back(prop("Placement", "Position", "Where it stands, in metres (y is up).", PropKind::Vec3, [now] { return PropValue(now().position); },
                               [edit](const PropValue& v) { edit([&](PlacedOverride& p) { p.position = asVec(v); }); }, kPlacedKept, "m", 0.0f, 0.0f,
                               0.02f));
            out.push_back(prop("Placement", "Turn", "How far it is turned about the up axis (scripts place models upright).", PropKind::Angle,
                               [now] { return PropValue(now().yawDegrees); },
                               [edit](const PropValue& v) { edit([&](PlacedOverride& p) { p.yawDegrees = asFloat(v); }); }, kPlacedKept, "", -360.0f,
                               360.0f, 0.5f));
            out.back().reset = PropValue(0.0f);
            out.push_back(prop("Placement", "Scale", "How much bigger or smaller than its file it is drawn, per axis.", PropKind::Vec3,
                               [now] { return PropValue(now().scale); },
                               [edit](const PropValue& v) { edit([&](PlacedOverride& p) { p.scale = asVec(v); }); }, kPlacedKept, "", 0.01f, 100.0f,
                               0.01f));
            out.back().reset = PropValue(glm::vec3(1.0f));
            out.push_back(prop("Placement", "Tint", ("A colour this one copy's own colours are multiplied by: white leaves them as they are, and yellow on a blue shape looks "
                                "dark green. To change the colour itself, use Colour under Shape (a shape made with + Add)."), PropKind::Colour,
                               [now] { return PropValue(now().tint); },
                               [edit](const PropValue& v) { edit([&](PlacedOverride& p) { p.tint = asVec(v); }); }, kPlacedKept));
            out.back().reset = PropValue(glm::vec3(1.0f));
            out.push_back(prop("Placement", "Shown", "Whether it is drawn.", PropKind::Bool, [now] { return PropValue(now().visible); },
                               [edit](const PropValue& v) { edit([&](PlacedOverride& p) { p.visible = asBool(v); }); }, kPlacedKept));
            out.push_back(readOnly("Model", "Saved as", "Its stable name for saved edits: the script and which of its models.spawn calls made it.",
                                   PropKind::Text, [key] { return PropValue(key); }, "Made from where the script placed it."));
            // E10: what it hangs under (drag it onto another model in the Scene tree, or right-click > Unparent).
            if (const std::string parent = scripts->placedParent(key); !parent.empty())
                out.push_back(readOnly("Model", "Child of", "The model it hangs under: it moves with that one. Drag it onto Models in the Scene tree, or "
                                       "right-click > Unparent, to take it off.", PropKind::Text,
                                       [scripts, models, parent] {
                                           const uint32_t at = scripts->placedInstance(parent);
                                           const std::string n = at ? models->name(at) : std::string();
                                           return PropValue(n.empty() ? parent : n);
                                       },
                                       "Set in the Scene tree (drag onto a model) or with models.setParent."));
            // G293: a character holds it (the inspector NPC with a clipboard): nested under a character, pick the hand.
            if (const std::string parent = scripts->placedParent(key); !parent.empty())
                if (const uint32_t by = scripts->placedInstance(parent)) {
                    const std::vector<std::string> places = scripts->holdPlaces(by);
                    if (!places.empty()) {
                        std::vector<std::string> choices{ "Not held (only follows)" };
                        choices.insert(choices.end(), places.begin(), places.end());
                        Prop held = prop("Model", "Held in", "The character it hangs under holds it there: in a hand by its grip (Assets > Where a hand "
                                         "holds it; a grip moved there shows in the hand at once), or in one of the character's slots. Saved with "
                                         "the scene, no script needed; models.hold does the same from a script.",
                                         PropKind::Choice,
                                         [scripts, key, choices, by] {
                                             // The editor's choice, else a script's models.hold by this same character.
                                             std::string w = scripts->placedHeld(key);
                                             const uint32_t item = scripts->placedInstance(key);
                                             if (w.empty() && item && scripts->heldBy(item) == by) w = scripts->heldWhere(item);
                                             const auto it = std::find(choices.begin() + 1, choices.end(), w);
                                             return PropValue(it == choices.end() ? 0 : int(it - choices.begin()));
                                         },
                                         [self, scripts, key, choices](const PropValue& v) {
                                             const int i = std::clamp(asInt(v), 0, int(choices.size()) - 1);
                                             std::string why;
                                             if (scripts->setPlacedHeld(key, i == 0 ? std::string() : choices[size_t(i)], &why)) return;
                                             self->m_status = "Can't hold it there: " + why + ".";
                                             self->m_statusUntil = float(gui::time()) + 6.0f;
                                         },
                                         kPlacedKept);
                        held.choices = choices;
                        out.push_back(std::move(held));
                    }
                }
            // E9: a camera of the scene (+ Add > Camera, or any model the game looks from): Godot's Camera3D.current.
            if (self->isSceneCamera(id)) {
                out.push_back(prop("Scene camera", "The game looks from here", "On: the game shows what this camera sees (a cutscene still wins while it "
                                   "plays). Off: the game's own camera, as its code sets it. One camera at a time; camera.use does it from a script.",
                                   PropKind::Bool, [scripts, key] { return PropValue(scripts->viewCamera() == key); },
                                   [scripts, key](const PropValue& v) {
                                       if (asBool(v)) scripts->setViewCamera(key);
                                       else if (scripts->viewCamera() == key) scripts->setViewCamera({});
                                   },
                                   kPlacedKept));
                out.push_back(prop("Scene camera", "Field of view", "How wide it sees, top to bottom. 0: as wide as the game's own camera.",
                                   PropKind::Angle, [scripts, key] { return PropValue(scripts->sceneCamera(key).fovDegrees); },
                                   [scripts, key](const PropValue& v) {
                                       EditorOverrides::SceneCamera c = scripts->sceneCamera(key);
                                       c.fovDegrees = std::clamp(asFloat(v), 0.0f, 150.0f);
                                       if (c.fovDegrees > 0.0f && c.fovDegrees < 5.0f) c.fovDegrees = 5.0f;
                                       scripts->setSceneCamera(key, c);
                                   },
                                   kPlacedKept, "", 0.0f, 150.0f, 0.2f));
                out.back().reset = PropValue(0.0f);
                out.push_back(prop("Scene camera", "Pitch", "How far it looks up (more) or down (less), in degrees; Turn under Placement turns it around.",
                                   PropKind::Angle, [scripts, key] { return PropValue(scripts->sceneCamera(key).pitchDegrees); },
                                   [scripts, key](const PropValue& v) {
                                       EditorOverrides::SceneCamera c = scripts->sceneCamera(key);
                                       c.pitchDegrees = std::clamp(asFloat(v), -89.0f, 89.0f);
                                       scripts->setSceneCamera(key, c);
                                   },
                                   kPlacedKept, "", -89.0f, 89.0f, 0.2f));
                out.back().reset = PropValue(0.0f);
            }
        } else {
            // Placed by C++ code: every value can still be tried live.
            auto set = [models, id](const glm::vec3& pos, const glm::vec3& euler, const glm::vec3& scale) { models->setTransform(id, trs(pos, euler, scale)); };
            out.push_back(prop("Transform", "Position", "Where it stands, in metres (y is up).", PropKind::Vec3,
                               [models, id] { return PropValue(glm::vec3(models->transform(id)[3])); },
                               [models, id, set](const PropValue& v) {
                                   const glm::mat4 t = models->transform(id);
                                   set(asVec(v), eulerOf(t), scaleOf(t));
                               },
                               kLiveKept, "m", 0.0f, 0.0f, 0.02f));
            out.push_back(prop("Transform", "Rotation", "Turned about x, y and z, in degrees.", PropKind::Vec3,
                               [models, id] { return PropValue(eulerOf(models->transform(id))); },
                               [models, id, set](const PropValue& v) {
                                   const glm::mat4 t = models->transform(id);
                                   set(glm::vec3(t[3]), asVec(v), scaleOf(t));
                               },
                               kLiveKept, "deg", -360.0f, 360.0f, 0.5f));
            out.back().reset = PropValue(glm::vec3(0.0f));
            out.push_back(prop("Transform", "Scale", "How much bigger or smaller than its file it is drawn, per axis.", PropKind::Vec3,
                               [models, id] { return PropValue(scaleOf(models->transform(id))); },
                               [models, id, set](const PropValue& v) {
                                   const glm::mat4 t = models->transform(id);
                                   set(glm::vec3(t[3]), eulerOf(t), asVec(v));
                               },
                               kLiveKept, "", 0.01f, 100.0f, 0.01f));
            out.back().reset = PropValue(glm::vec3(1.0f));
            out.push_back(prop("Transform", "Tint", ("A colour this one copy's own colours are multiplied by: white leaves them as they are, and yellow on a blue shape looks "
                                "dark green. To change the colour itself, use Colour under Shape (a shape made with + Add)."), PropKind::Colour,
                               [models, id] { return PropValue(models->instanceTint(id)); },
                               [models, id](const PropValue& v) { models->setTint(id, asVec(v)); }, kLiveKept));
            out.back().reset = PropValue(glm::vec3(1.0f));
            out.push_back(prop("Transform", "Shown", "Whether it is drawn.", PropKind::Bool, [models, id] { return PropValue(models->instanceVisible(id)); },
                               [models, id](const PropValue& v) { models->setVisible(id, asBool(v)); }, kLiveKept));
        }
        out.push_back(readOnly("Model", "File", "The model file this copy draws.", PropKind::Text,
                               [models, id] { return PropValue(models->modelPath(models->instanceModel(id))); }, "Which file is drawn is set where it was placed."));
        out.push_back(readOnly("Model", "Size", "Its box in the world: width, height and depth.", PropKind::Vec3,
                               [models, id] {
                                   glm::vec3 lo(0.0f), hi(0.0f);
                                   models->instanceBounds(id, lo, hi);
                                   return PropValue(hi - lo);
                               },
                               "Follows its file and Scale.", "m"));
        out.push_back(readOnly("Model", "Copy", "This copy's number (models.spawn returns it).", PropKind::Int, [id] { return PropValue(int(id)); },
                               "Given when it was placed."));
        // Task 54: more of what a model is, and its group to type.
        out.push_back(prop("Model", "Group", "The folder the scene tree files it under (\"\" for none), as Put in group does.", PropKind::Text,
                           [models, id] { return PropValue(models->group(id)); },
                           [app, id](const PropValue& v) {
                               const std::string* g = std::get_if<std::string>(&v);
                               auto* m = app->getModule<ModelModule>();
                               auto* s = app->getModule<ScriptModule>();
                               const std::string k = s ? s->placedKey(id) : std::string();
                               if (m && g) m->setGroup(id, *g);
                               if (s && g && !k.empty()) s->setPlacedGroup(k, *g);
                           },
                           key.empty() ? kLiveKept : kPlacedKept));
        if (const char* by = models->spawnedBy(id); by && *by)
            out.push_back(readOnly("Model", "Made by", "Where it was made: the script and line, or the C++ that spawned it.", PropKind::Text,
                                   [by] { return PropValue(std::string(by)); }, "Set where it was placed."));
        // What it is made of (PropMaterials): read from its asset's name, or chosen here for every copy of the asset.
        if (auto* s = app->getModule<ScriptModule>())
            if (const std::string asset = s->assetOfModel(models->instanceModel(id)); !asset.empty()) {
                const std::vector<std::string> names = MaterialLibrary::shared().names();
                const std::string guess = guessPropMaterial(asset);
                Prop made = prop("Model", "Material",
                                 "What this asset is made of: breakables made from it break that way. Read from its name unless chosen here; "
                                 "a choice holds for every copy of the asset.",
                                 PropKind::Choice,
                                 [asset, names] {
                                     const std::string mine = PropMaterials::shared().chosen(asset);
                                     const auto it = std::find(names.begin(), names.end(), mine);
                                     return PropValue(mine.empty() || it == names.end() ? 0 : int(it - names.begin()) + 1);
                                 },
                                 [s, asset, names](const PropValue& v) {
                                     const int i = asInt(v);
                                     std::string why;
                                     if (!s->setPropMaterial(asset, i > 0 && size_t(i) <= names.size() ? names[size_t(i) - 1] : std::string(), &why))
                                         log::get("Editor")->warn("prop material not saved: {}", why);
                                 },
                                 "Saved to prop_materials.json in the game's folder.");
                made.choices.push_back("From its name (" + (guess.empty() ? std::string("unknown") : guess) + ")");
                made.choices.insert(made.choices.end(), names.begin(), names.end());
                out.push_back(std::move(made));
                // Its own physics on top of the material (Kees 2026-11-29: "a multiplier per type of item"), for every
                // copy of the asset: khy::MaterialTuning, saved with the material choice.
                auto tuned = [s, asset](auto change) {
                    return [s, asset, change](const PropValue& v) {
                        MaterialTuning t = PropMaterials::shared().tuning(asset);
                        change(t, v);
                        std::string why;
                        if (!s->setPropTuning(asset, t, &why)) log::get("Editor")->warn("prop tuning not saved: {}", why);
                    };
                };
                auto scaleProp = [&](const char* name, const char* tip, float MaterialTuning::*field) {
                    out.push_back(prop("Model", name, tip, PropKind::Float,
                                       [asset, field] { return PropValue(PropMaterials::shared().tuning(asset).*field); },
                                       tuned([field](MaterialTuning& t, const PropValue& v) { t.*field = std::clamp(asFloat(v), 0.01f, 100.0f); }),
                                       "Saved to prop_materials.json; breakables made after it take it.", "x", 0.1f, 10.0f, 0.05f));
                };
                scaleProp("Toughness", "Every strength of its material together: 2 = twice as hard to break, 0.5 half.", &MaterialTuning::toughness);
                scaleProp("Pierce resistance", "How hard it is to shoot through: 2 = a round needs more speed to go through.", &MaterialTuning::pierce);
                scaleProp("Shatter resistance", "How hard it is to crack or shatter: 0.5 = a bottle bursts at half the blow.", &MaterialTuning::shatter);
                scaleProp("Bend resistance", "How hard it is to dent, fold and tear (steel, cardboard, plastic).", &MaterialTuning::bend);
                out.push_back(prop("Model", "Wall thickness", "Its wall or sheet, for hollow things and bullets: 0 = its material's own.",
                                   PropKind::Float, [asset] { return PropValue(PropMaterials::shared().tuning(asset).thickness); },
                                   tuned([](MaterialTuning& t, const PropValue& v) { t.thickness = std::clamp(asFloat(v), 0.0f, 0.5f); }),
                                   "Saved to prop_materials.json; breakables made after it take it.", "m", 0.0f, 0.1f, 0.001f));
                Prop hollow = prop("Model", "Hollow", "Hollow (a box, a barrel: only its walls) or solid; As its material keeps the material's choice.",
                                   PropKind::Choice, [asset] { return PropValue(int(PropMaterials::shared().tuning(asset).hollow)); },
                                   tuned([](MaterialTuning& t, const PropValue& v) { t.hollow = MaterialTuning::Hollow(std::clamp(asInt(v), 0, 2)); }),
                                   "Saved to prop_materials.json; breakables made after it take it.");
                hollow.choices = { "As its material", "Solid", "Hollow" };
                out.push_back(std::move(hollow));
            }
        const ModelModule::ModelId mid = models->instanceModel(id);
        auto data = [models, mid] { return models->model(mid); };
        constexpr const char* fromFile = "Comes from the model file.";
        out.push_back(readOnly("Model file", "Meshes", "How many parts the file has (each drawn with one material).", PropKind::Int,
                               [data] { return PropValue(data() ? int(data()->meshes.size()) : 0); }, fromFile));
        out.push_back(readOnly("Model file", "Triangles", "How many triangles one copy draws at full detail.", PropKind::Int,
                               [data] {
                                   size_t t = 0;
                                   if (const ModelData* d = data())
                                       for (const ModelMesh& m : d->meshes) t += m.indices.size() / 3;
                                   return PropValue(int(t));
                               },
                               fromFile));
        out.push_back(readOnly("Model file", "Materials", "How many materials (colours and textures) the file has.", PropKind::Int,
                               [data] { return PropValue(data() ? int(data()->materials.size()) : 0); }, fromFile));
        out.push_back(readOnly("Model file", "Bones", "How many bones it has: 0 for a model that doesn't bend (a prop).", PropKind::Int,
                               [data] { return PropValue(data() ? int(data()->bones.size()) : 0); }, fromFile));
        out.push_back(readOnly("Model file", "Clips", "How many animations come with it (Animation > Clip viewer plays them).", PropKind::Int,
                               [data] { return PropValue(data() ? int(data()->animations.size()) : 0); }, fromFile));
        out.push_back(readOnly("Drawn", "Detail", "Which level of detail it is drawn at now: 0 is full detail, higher is simpler (farther away).",
                               PropKind::Int, [models, id] { return PropValue(models->lodOf(id)); }, "Picked each frame from how far it is."));
        out.push_back(readOnly("Drawn", "Texture", "A texture drawn instead of its own (Surfaces > Texture), or \"its own\".", PropKind::Text,
                               [models, id] {
                                   const std::string t = models->textureOverride(id);
                                   return PropValue(t.empty() ? std::string("its own") : t);
                               },
                               "Surfaces below changes it."));
        if (!models->morphNames(id).empty())
            out.push_back(readOnly("Drawn", "Face shapes", "How many shape keys (morphs) it has: faces, mouths, blinks.", PropKind::Int,
                                   [models, id] { return PropValue(int(models->morphNames(id).size())); }, fromFile));
        break;
    }
    case Item::Kind::Body: {
        auto* rb = app->getModule<RigidBodyModule>();
        if (!rb) break;
        const uint32_t id = item.id;
        auto box = [rb, id] {
            std::vector<RigidWorld::BodyBox> boxes;
            rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
            for (const RigidWorld::BodyBox& b : boxes)
                if (b.id == id) return b;
            return RigidWorld::BodyBox{};
        };
        constexpr const char* why = "The physics world moves it; the Move and Rotate handles in the scene view can put it somewhere else (live only). Its shape and mass come from the line that made it (View source), or Save as prefab to edit them here.";
        out.push_back(readOnly("Physics body", "Moves", "Static bodies never move, kinematic ones are moved by code, dynamic ones by physics.",
                               PropKind::Text,
                               [box] {
                                   const RigidWorld::Motion m = box().motion;
                                   return PropValue(std::string(m == RigidWorld::Motion::Static      ? "static"
                                                                : m == RigidWorld::Motion::Kinematic ? "kinematic"
                                                                                                     : "dynamic"));
                               },
                               why));
        out.push_back(readOnly("Physics body", "Centre", "Its middle, in metres.", PropKind::Vec3, [box] { return PropValue(box().center); }, why, "m"));
        out.push_back(readOnly("Physics body", "Half size", "Half its width, height and depth.", PropKind::Vec3,
                               [box] { return PropValue(box().halfExtents); }, why, "m"));
        out.push_back(readOnly("Physics body", "Velocity", "How fast it moves.", PropKind::Vec3, [box] { return PropValue(box().velocity); }, why, "m/s"));
        out.push_back(readOnly("Physics body", "Spin", "How fast it turns, per axis.", PropKind::Vec3, [box] { return PropValue(box().angularVelocity); },
                               why, "rad/s"));
        out.push_back(readOnly("Physics body", "Mass", "How heavy it is. Static and kinematic bodies have none (they can't be pushed).",
                               PropKind::Float, [box] { return PropValue(box().mass); }, why, "kg"));
        // Its surface and layers change while the game runs (lessons gap G41); its shape and density come from the line
        // that made it (View source below), or Save as prefab makes it a file the Inspector edits for good.
        constexpr const char* surfaceKept = "Live only: the script makes it again from its own line when it reloads. View source changes it "
                                            "for good, or Save as prefab makes a prefab whose Inspector keeps it.";
        auto world = [rb]() -> RigidWorld& { return rb->world(); };
        auto setSurface = [world, id](auto change) {
            RigidWorld::Surface s = world().surface(id);
            change(s);
            world().setSurface(id, s);
        };
        out.push_back(prop("Physics body", "Friction", "How much it grips what it slides on: 0 is ice, 1 is rubber.", PropKind::Float,
                           [world, id] { return PropValue(world().surface(id).friction); },
                           [setSurface](const PropValue& v) { setSurface([&](RigidWorld::Surface& s) { s.friction = std::max(0.0f, asFloat(v)); }); },
                           surfaceKept, "", 0.0f, 2.0f));
        out.push_back(prop("Physics body", "Bounce", "How much it bounces back: 0 is a sandbag, 1 a rubber ball.", PropKind::Float,
                           [world, id] { return PropValue(world().surface(id).restitution); },
                           [setSurface](const PropValue& v) { setSurface([&](RigidWorld::Surface& s) { s.restitution = std::clamp(asFloat(v), 0.0f, 1.0f); }); },
                           surfaceKept, "", 0.0f, 1.0f));
        out.push_back(prop("Physics body", "Surface number", "A number the game gives its surfaces (wood, metal, ...): contacts report it, so the game picks the sound and dust. What it is made of is under Made of.",
                           PropKind::Int, [world, id] { return PropValue(int(world().surface(id).material)); },
                           [setSurface](const PropValue& v) { setSurface([&](RigidWorld::Surface& s) { s.material = uint32_t(std::max(0, asInt(v))); }); },
                           surfaceKept, "", 0.0f, 1000.0f, 1.0f));
        if (auto* scripts = app->getModule<ScriptModule>()) {
            const std::vector<std::string> names = scripts->collisionLayerNames();
            if (!names.empty()) {
                Prop layer = prop("Physics body", "Layer", "The collision layer it is on (Game settings > Collision layers names them).", PropKind::Choice,
                                  [world, id] {
                                      const uint32_t bits = world().surface(id).layers;
                                      int first = 0;
                                      while (first < 31 && !(bits & (1u << first))) ++first;
                                      return PropValue(first);
                                  },
                                  [setSurface](const PropValue& v) { setSurface([&](RigidWorld::Surface& s) { s.layers = 1u << std::clamp(asInt(v), 0, 31); }); },
                                  surfaceKept);
                layer.choices = names;
                out.push_back(std::move(layer));
                out.push_back(readOnly("Physics body", "Collides with", "The layers it bumps into (physics.box collidesWith); others pass through it.",
                                       PropKind::Text,
                                       [world, id, names] {
                                           const uint32_t bits = world().surface(id).collidesWith;
                                           if (bits == ~0u) return PropValue(std::string("every layer"));
                                           std::string list;
                                           for (size_t i = 0; i < names.size() && i < 32; ++i)
                                               if (bits & (1u << i)) list += (list.empty() ? "" : ", ") + names[i];
                                           return PropValue(list.empty() ? std::string("nothing") : list);
                                       },
                                       "Set by the script's physics.box{collidesWith = ...}, or edit it in a prefab's Collision layers."));
            }
            ScriptModule::ScriptBodyInfo info;
            if (scripts->scriptBody(id, info)) {
                out.push_back(readOnly("Physics body", "Shape", "A box or a ball, as the script made it.", PropKind::Text,
                                       [info] { return PropValue(std::string(info.sphere ? "ball (physics.sphere)" : "box (physics.box)")); },
                                       "Set by the line that made it: View source."));
                out.push_back(readOnly("Physics body", "Density", "How heavy each cubic metre is: water is 1000, wood about 500. Its mass follows from it.",
                                       PropKind::Float, [info] { return PropValue(info.density); }, "Set by the line that made it: View source.", "kg/m3"));
            }
        }
        // What it is made of (task 220): the shared material the game says this body is (MaterialLibrary::madeOf),
        // with its weight, strength and how it breaks, changed live for everything made of it.
        if (const std::string made = MaterialLibrary::shared().madeOf(id); MaterialLibrary::shared().has(made)) {
            if (auto* scripts = app->getModule<ScriptModule>()) materialLookProps(made, *scripts, out);
            madeOfProps(made, out);
        }
        break;
    }
    case Item::Kind::Probes: {
        constexpr const char* why = "Set by the level's light probe grid: Lighting > Bounce light bakes, relights and saves it.";
        out.push_back(readOnly("Probes", "Probes", "How many light probes the grid has along x, y and z.", PropKind::Text,
                               [app] {
                                   const glm::ivec3 d = app->lightProbes().dims();
                                   return PropValue(std::to_string(d.x) + " x " + std::to_string(d.y) + " x " + std::to_string(d.z));
                               },
                               why));
        out.push_back(readOnly("Probes", "From", "The grid's lowest corner.", PropKind::Vec3, [app] { return PropValue(app->lightProbes().min()); }, why, "m"));
        out.push_back(readOnly("Probes", "To", "The grid's highest corner.", PropKind::Vec3, [app] { return PropValue(app->lightProbes().max()); }, why, "m"));
        out.push_back(readOnly("Probes", "Spacing", "The distance between neighbouring probes.", PropKind::Vec3,
                               [app] { return PropValue(app->lightProbes().cell()); }, why, "m"));
        out.push_back(readOnly("Probes", "Baked", "How much of the bake is done (100 when finished).", PropKind::Float,
                               [app] {
                                   const float p = app->lightProbeBakeProgress();
                                   return PropValue(p < 0.0f ? 100.0f : p * 100.0f);
                               },
                               why, "%"));
        break;
    }
    case Item::Kind::Portal: {
        const uint32_t i = item.id;
        auto portal = [app, i]() -> LightPortal* {
            auto& list = app->lighting().portals.portals;
            return i < list.size() ? &list[i] : nullptr;
        };
        constexpr const char* why = "Placed by the level's code (portal.add): the handles move it with its room, live; Lighting > Bounce light lists them.";
        out.push_back(readOnly("Portal", "Centre", "Its middle, in metres.", PropKind::Vec3,
                               [portal] { return PropValue(portal() ? portal()->center : glm::vec3(0.0f)); }, why, "m"));
        out.push_back(readOnly("Portal", "Size", "The opening's width, height (and 0).", PropKind::Vec3,
                               [portal] {
                                   const LightPortal* p = portal();
                                   return PropValue(p ? glm::vec3(glm::length(p->halfU) * 2.0f, glm::length(p->halfV) * 2.0f, 0.0f) : glm::vec3(0.0f));
                               },
                               why, "m"));
        out.push_back(readOnly("Portal", "Into the room", "The direction light comes in through it.", PropKind::Vec3,
                               [portal] { return PropValue(portal() ? portal()->normal : glm::vec3(0.0f)); }, why));
        out.push_back(prop("Portal", "Tint", "A colour the light coming through is multiplied by.", PropKind::Colour,
                           [portal] { return PropValue(portal() ? portal()->tint : glm::vec3(1.0f)); },
                           [portal](const PropValue& v) {
                               if (LightPortal* p = portal()) p->tint = asVec(v);
                           },
                           kLiveKept));
        out.back().reset = PropValue(glm::vec3(1.0f));
        out.push_back(prop("Portal", "Strength", "How much sky light comes through: 1 is all of it.", PropKind::Float,
                           [portal] { return PropValue(portal() ? portal()->intensity : 0.0f); },
                           [portal](const PropValue& v) {
                               if (LightPortal* p = portal()) p->intensity = asFloat(v);
                           },
                           kLiveKept, "", 0.0f, 10.0f, 0.01f));
        out.back().reset = PropValue(1.0f);
        break;
    }
    case Item::Kind::Effect:
    case Item::Kind::Particles:
    case Item::Kind::Sound:
    case Item::Kind::Script:
    case Item::Kind::Event: watchProps(item, out); break; // EditorWatchUi.cpp
    case Item::Kind::Mesh:
    case Item::Kind::Soft: watchProps(item, out); break;
    case Item::Kind::Module: {
        if (item.id >= app->modules().size()) break;
        Module* m = app->modules()[item.id];
        out.push_back(readOnly("Module", "Name", "The module's name, as in the log's [brackets].", PropKind::Text,
                               [m] { return PropValue(std::string(m->name())); }, "Modules are named in their code."));
        if (std::string about = moduleAbout(*m); !about.empty())
            out.push_back(readOnly("Module", "What it does", "What this system is for, from its code's own description.", PropKind::Text,
                                   [about] { return PropValue(about); }, "The comment on its class in the engine's code."));
        out.push_back(prop("Module", "Panel shown", "Whether its developer panel is on screen.", PropKind::Bool, [m] { return PropValue(m->uiVisible()); },
                           [m](const PropValue& v) { m->setUiVisible(asBool(v)); }, "Live only: the editor's layout keeps where panels are."));
        out.push_back(readOnly("Module", "Starts", "Its place in the start order: modules start after the ones they need.", PropKind::Int,
                               [i = item.id] { return PropValue(int(i) + 1); }, "Worked out from what each module needs (dependencies())."));
        std::string needs;
        for (const ModuleDependency& d : m->dependencies()) {
            for (const Module* other : app->modules())
                if (std::type_index(typeid(*other)) == d.type) needs += std::string(needs.empty() ? "" : ", ") + other->name();
        }
        out.push_back(readOnly("Module", "Needs", "The modules it uses, started before it.", PropKind::Text,
                               [needs] { return PropValue(needs.empty() ? std::string("nothing") : needs); }, "Set in its code (dependencies())."));
        // What it holds, for the systems people pick most (G551): Input's actions and what presses them, physics' bodies.
        if (auto* input = dynamic_cast<InputModule*>(m); input && input->players() > 0) {
            const InputMap& map = input->map(0);
            size_t shown = 0;
            for (const ActionDef& a : map.actions()) {
                if (++shown > 80) break; // a long list stays readable; the game's Controls settings has them all
                std::string keys;
                for (const Binding& b : map.bindings())
                    if (b.action == a.id) {
                        const std::string k = input->devices().describe(b.source);
                        if (keys.find(k) == std::string::npos) keys += (keys.empty() ? "" : ", ") + k;
                    }
                Prop p = readOnly("Actions (player 1)", "", "An action the game reads (input.held, input.pressed) and what presses it.", PropKind::Text,
                                  [keys, input, id = a.id] {
                                      const bool held = input->players() > 0 && input->map(0).state(id).held;
                                      return PropValue((keys.empty() ? std::string("nothing bound") : keys) + (held ? "  (held now)" : ""));
                                  },
                                  "Bound in the game's input file; a player changes them in Settings > Controls.");
                p.name = a.label.empty() ? a.id : a.label + " (" + a.id + ")";
                out.push_back(std::move(p));
            }
        }
        if (auto* rigid = dynamic_cast<RigidBodyModule*>(m)) {
            out.push_back(readOnly("Physics now", "Bodies", "Things physics moves or collides with (crates, walls, rubble).", PropKind::Int,
                                   [rigid] { return PropValue(int(rigid->world().bodyCount())); }, "Live: counted each frame."));
            out.push_back(readOnly("Physics now", "Awake", "Bodies moving now: each costs time every step; resting ones sleep.", PropKind::Int,
                                   [rigid] { return PropValue(int(rigid->world().activeBodyCount())); }, "Live: counted each frame."));
            out.push_back(readOnly("Physics now", "Step", "How long the last physics step took.", PropKind::Float,
                                   [rigid] { return PropValue(float(rigid->world().lastStepMs())); }, "Live: measured each step.", "ms"));
        }
        break;
    }
    }
    return out;
}

std::vector<EditorModule::Field> EditorModule::inspect(const Item& item) const {
    std::vector<Field> out;
    for (const Prop& p : props(item)) out.push_back({ p.section + ": " + p.name, editor::formatValue(p, p.get()), p.tip });
    return out;
}

// The Inspector with nothing picked (or the game's own row clicked): the game, and the settings its scripts declare with
// tune.flag and tune.number, as tick boxes and sliders (gap G6, docs/lessons/EDITOR-GAPS.md: "give the player a sword, a
// bow and jump on an enemy" without code). A change is saved in tuning.json at once and the game uses it the same frame.
void EditorModule::gameSettingsInspector() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptTune* tune = scripts ? scripts->tuning() : nullptr;
    ui::heading(tb::DeviceGamepad2, "The game");
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("Pick something in the scene tree on the left to see its live values here. With nothing picked, this shows the game's own settings.");
    gui::popTextWrapPos();
    ui::gap();
    collisionLayersSettings(); // the collision layers' names (EditorAddUi.cpp)
    const size_t count = tune ? tune->list.size() : 0;
    char summary[32];
    std::snprintf(summary, sizeof summary, "%zu %s", count, count == 1 ? "setting" : "settings");
    if (!ui::section(tb::Adjustments, "Game settings", true,
                     "What the game's scripts let you change without code: weapons, jump, speed... A change is saved in the game's "
                     "tuning.json and the running game uses it at once.",
                     summary))
        return;
    if (count == 0) {
        ui::emptyState(tb::Adjustments, "No game settings yet",
                       "A script adds one with tune.flag(\"weapons.sword\", true, \"Sword\", \"The hero can use a sword\") or "
                       "tune.number(\"jump\", 11, 4, 20, \"Jump strength\"). It shows here as a tick box or a slider.");
        ui::endSection();
        return;
    }
    std::string error;
    auto number = [](double v) {
        char b[32];
        std::snprintf(b, sizeof b, "%g", v);
        return std::string(b);
    };
    if (gui::beginTable("##tune", 3, gui::TableFlags::SizingStretchProp)) {
        gui::tableSetupColumn("##label", gui::TableColumnFlags::WidthStretch, 1.0f);
        gui::tableSetupColumn("##value", gui::TableColumnFlags::WidthStretch, 1.3f);
        gui::tableSetupColumn("##reset", gui::TableColumnFlags::WidthFixed, gui::frameHeight());
        // Keys "<group>.<name>": with two groups or more (two vehicles, say) each gets its name over its settings,
        // in the order the groups were first declared. Without, the plain list as before.
        // tune.table keys run deeper ("balance.tools.claw.power"): the group is everything before the last dot, so a
        // tool's numbers sit together under "balance > tools > claw", each group folding (hundreds of rows otherwise).
        auto groupOf = [](const std::string& key) { return key.substr(0, key.rfind('.') == std::string::npos ? 0 : key.rfind('.')); };
        std::vector<std::string> groups;
        for (const Tunable& t : tune->list)
            if (const std::string g = groupOf(t.key); std::find(groups.begin(), groups.end(), g) == groups.end()) groups.push_back(g);
        const bool grouped = std::count_if(groups.begin(), groups.end(), [](const std::string& g) { return !g.empty(); }) >= 2;
        // A long list (a whole table, tune.table) reads best in A to Z order of its groups; a short one keeps the order the
        // scripts declared it in.
        if (tune->list.size() > 40) std::sort(groups.begin(), groups.end());
        std::vector<Tunable> rows(tune->list.begin(), tune->list.end()); // copies: set() may move the list
        if (grouped)
            std::stable_sort(rows.begin(), rows.end(), [&](const Tunable& x, const Tunable& y) {
                return std::find(groups.begin(), groups.end(), groupOf(x.key)) < std::find(groups.begin(), groups.end(), groupOf(y.key));
            });
        std::string group = "\n"; // no group yet
        bool groupOpen = true;
        for (const Tunable& t : rows) {
            if (grouped && groupOf(t.key) != group) {
                group = groupOf(t.key);
                std::string title = group.empty() ? std::string("Other") : group;
                std::replace(title.begin(), title.end(), '_', ' ');
                for (size_t dot = title.find('.'); dot != std::string::npos; dot = title.find('.', dot + 3)) title.replace(dot, 1, " > ");
                gui::tableNextRow();
                gui::tableNextColumn();
                gui::pushStyleColor(gui::StyleColor::Text, colourVec(ui::Colour::Lilac));
                groupOpen = gui::treeNodeEx(("##g" + group).c_str(), gui::TreeNodeFlags::NoTreePushOnOpen | gui::TreeNodeFlags::SpanAllColumns | gui::TreeNodeFlags::LabelSpanAllColumns |
                                                                         (rows.size() <= 40 ? gui::TreeNodeFlags::DefaultOpen : 0),
                                            "%s", title.c_str());
                gui::popStyleColor();
                ui::tip(group.empty() ? "Settings whose keys have no group. Click to fold them away."
                                      : ("The settings saved as \"" + group + ".*\" in tuning.json. Click to fold or open them.").c_str());
            }
            if (!groupOpen) continue;
            gui::pushId(t.key.c_str());
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::alignTextToFramePadding();
            gui::textUnformatted(t.label.c_str());
            const std::string why = (t.hint.empty() ? std::string() : t.hint + " ") + "Saved as \"" + t.key + "\" in tuning.json" +
                                    (t.kind == Tunable::Kind::Number ? "; from " + number(t.min) + " to " + number(t.max) + "." : ".");
            ui::explain(t.label.c_str(), why.c_str());
            gui::tableNextColumn();
            if (t.kind == Tunable::Kind::Text) {
                // tune.text: the script's choices as a pick list, else a box to type in (saved on Enter or leaving it).
                gui::setNextItemWidth(-1.0f);
                if (!t.choices.empty()) {
                    if (gui::beginCombo("##pick", t.text.c_str())) {
                        for (const std::string& c : t.choices)
                            if (gui::selectable(c.c_str(), c == t.text)) tune->setText(t.key, c, &error);
                        gui::endCombo();
                    }
                } else {
                    // The words being typed stay here until Enter or leaving the box: the game never sees half a file name.
                    static std::string editingKey, draft;
                    std::string shown = editingKey == t.key ? draft : t.text;
                    const bool enter = gui::inputText("##text", shown, gui::InputTextFlags::EnterReturnsTrue);
                    if (enter || gui::isItemDeactivatedAfterEdit()) {
                        if (shown != t.text) tune->setText(t.key, shown, &error);
                        if (editingKey == t.key) editingKey.clear();
                    } else if (gui::isItemActive()) {
                        editingKey = t.key;
                        draft = shown;
                    }
                }
                ui::explain(t.label.c_str(), why.c_str());
            } else if (t.kind == Tunable::Kind::Flag) {
                bool on = t.value != 0.0;
                if (gui::checkbox("##on", &on)) tune->set(t.key, on ? 1.0 : 0.0, &error);
                ui::explain(t.label.c_str(), why.c_str());
            } else {
                float v = float(t.value);
                gui::setNextItemWidth(-1.0f);
                const bool whole = t.min == std::floor(t.min) && t.max == std::floor(t.max) && t.fallback == std::floor(t.fallback) && t.max - t.min >= 4.0;
                if (gui::sliderFloat("##v", &v, float(t.min), float(t.max), whole ? "%.0f" : "%.2f")) tune->set(t.key, whole ? std::round(v) : v, &error);
                ui::explain(t.label.c_str(), (why + " Drag, or Ctrl+click to type a value.").c_str());
            }
            gui::tableNextColumn();
            gui::beginDisabled(!t.saved);
            if (ui::iconButton(tb::ArrowBackUp, "reset", "Back to the script's default value: the key leaves tuning.json.")) tune->reset(t.key, &error);
            gui::endDisabled();
            gui::popId();
        }
        gui::endTable();
    }
    if (!error.empty()) {
        m_status = "Game settings not saved: " + error;
        log::get(name())->warn("game settings not saved: {}", error);
    }
    ui::endSection();
}

bool EditorModule::propertyGrid(const std::vector<Prop>& list, const std::string& what) {
    bool changedAny = false;
    for (const auto& [section, rows] : editor::sections(list)) {
        gui::pushId(section.c_str());
        // The section header (rule 3, the same foldable header as every panel): its icon in the section's hue, open by default.
        ui::pushIconTint(ui::colour(sectionHue(section)));
        const bool open = ui::section(sectionIcon(section), section.c_str(), true, "Click to fold this section away, or to open it.");
        ui::popIconTint();
        if (!open) {
            gui::popId();
            continue;
        }
        // Two columns: the name, and the value right up to the panel's edge (in line with the
        // section bars). The reset arrow takes room at the value's end only while it shows.
        // The names column has one width for every section (Kees 2026-11-25: "labels close to their fields, make the
        // columns adjustable"): drag the line between names and values; the editor remembers it (prefs labelColumn).
        const float fs = gui::fontSize();
        // Never narrower than the longest name in this section (b56 look: "Position" read "Posi", "Show" read "Shov"):
        // the drag makes it wider, not a cut-off name. At most half the panel, so the values keep room.
        float fit = 0.0f;
        for (size_t index : rows) fit = std::max(fit, gui::calcTextSize(list[index].name.c_str()).x);
        fit += gui::frameHeight() + gui::style().itemSpacing.x * 2.0f + gui::style().cellPadding.x * 2.0f; // its kind icon and the gaps
        const float labelW = std::max(std::clamp(m_prefs.labelColumn, 3.0f, 30.0f) * fs, std::min(fit, gui::contentRegionAvail().x * 0.5f));
        const glm::vec2 tableTop = gui::cursorScreenPos();
        if (gui::beginTable("props", 2, gui::TableFlags::SizingFixedFit)) {
            gui::tableSetupColumn("name", gui::TableColumnFlags::WidthFixed, labelW);
            gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch);
            for (size_t index : rows) {
                const Prop& p = list[index];
                gui::pushId(int(index));
                gui::tableNextRow();
                gui::tableNextColumn();
                gui::alignTextToFramePadding();
                const PropValue now = p.get();
                kindIcon(p, now);
                if (p.editable()) gui::textUnformatted(p.name.c_str());
                else gui::textDisabled("%s", p.name.c_str());
                std::string why = p.tip;
                if (!p.unit.empty()) why += " Unit: " + p.unit + ".";
                if (p.editable()) why += std::string(p.kind == PropKind::Bool || p.kind == PropKind::Choice ? "" : " Drag, or double-click to type.") + "\n\n" + p.kept;
                else why += "\n\nRead only: " + p.readOnly;
                ui::explain(p.name.c_str(), why.c_str());
                gui::tableNextColumn();
                const bool showReset = p.editable() && p.reset && !editor::sameValue(now, *p.reset);
                g_reserve = showReset ? gui::frameHeight() + gui::style().itemInnerSpacing.x : 0.0f;
                gui::setNextItemWidth(g_reserve > 0.0f ? -g_reserve : -FLT_MIN);
                PropValue edit = now;
                bool changed = false;
                const bool three = std::holds_alternative<glm::vec3>(now);
                Grab grab;
                if (!p.editable() && three) {
                    showThree(std::get<glm::vec3>(now), p.kind == PropKind::Colour || p.kind == PropKind::ColourHdr);
                    ui::explain(p.name.c_str(), why.c_str());
                } else if (!p.editable()) {
                    // R6: a value that cannot be changed still reads as a value: in a faint box like the read-only
                    // x y z (showThree), with no fill, so it does not look like a field to type in.
                    const bool copyable = p.name == "ID" && p.section == "Identity";
                    const glm::vec2 at = gui::cursorScreenPos();
                    const float pad = gui::style().framePadding.x;
                    const float boxW = gui::contentRegionAvail().x - (copyable ? gui::frameHeight() + gui::style().itemSpacing.x : 0.0f);
                    gui::setCursorScreenPos(glm::vec2(at.x + pad, at.y));
                    ui::pushFont(ui::font(ui::Font::Code));
                    gui::pushTextWrapPos(gui::cursorPosX() + boxW - pad * 2.0f);
                    gui::alignTextToFramePadding();
                    gui::textColored(colourVec(ui::Colour::Muted), "%s", editor::formatValue(p, now).c_str());
                    gui::popTextWrapPos();
                    gui::popFont();
                    const float bottom = std::max(gui::itemRectMax().y + gui::style().framePadding.y, at.y + gui::frameHeight());
                    gui::windowDrawList().addRect(at, glm::vec2(at.x + boxW, bottom), ui::colour(ui::Colour::Slate, 0.6f), gui::style().frameRounding);
                    ui::explain(p.name.c_str(), why.c_str());
                    if (copyable) { // the UUID can be copied for a script or a note
                        gui::sameLine();
                        if (ui::iconButton(tb::Copy, "copy-id", "Copy the UUID to the clipboard.")) gui::setClipboardText(editor::formatValue(p, now).c_str());
                    }
                } else {
                    const std::string unit = p.kind == PropKind::Angle && p.unit.empty() ? "deg" : p.unit;
                    const std::string fmt = std::string(p.speed < 0.001f ? "%.4f" : p.speed < 0.01f ? "%.3f" : "%.2f") + (unit.empty() ? "" : " " + unit);
                    // A place in metres with no limits of its own keeps inside the world's edge (b56 sweep: a Position typed as
                    // 1e30 moved the cube there, where nothing can be seen or simulated); its tooltip says where that is.
                    const bool place = p.kind == PropKind::Vec3 && p.min == 0.0f && p.max == 0.0f && p.unit == "m";
                    const float lo = place ? -kWorldEdge : p.min, hi = place ? kWorldEdge : p.max;
                    if (place) why += " Between -100 000 and 100 000 m (100 km from the middle each way): past that, numbers lose their centimetres.";
                    switch (p.kind) {
                    case PropKind::Bool: {
                        bool b = asBool(now);
                        changed = gui::checkbox("##v", &b);
                        edit = b;
                        break;
                    }
                    case PropKind::Choice: {
                        int c = asInt(now);
                        const char* preview = c >= 0 && size_t(c) < p.choices.size() ? p.choices[size_t(c)].c_str() : "?";
                        if (gui::beginCombo("##v", preview)) {
                            for (size_t k = 0; k < p.choices.size(); ++k)
                                if (gui::selectable(p.choices[k].c_str(), int(k) == c)) {
                                    c = int(k);
                                    changed = true;
                                }
                            gui::endCombo();
                        }
                        edit = c;
                        break;
                    }
                    case PropKind::Int: {
                        int v = asInt(now);
                        changed = gui::dragInt("##v", &v, 0.2f, int(lo), int(hi));
                        edit = v;
                        break;
                    }
                    case PropKind::Float:
                    case PropKind::Angle: {
                        float v = asFloat(now);
                        changed = gui::dragFloat("##v", &v, p.speed, lo, hi, fmt.c_str());
                        edit = v;
                        break;
                    }
                    case PropKind::Vec3:
                    case PropKind::Direction: {
                        glm::vec3 v = asVec(now);
                        changed = dragVec3("##v", v, p.speed, lo, hi, p.speed < 0.01f ? "%.3f" : "%.2f", grab);
                        edit = v;
                        break;
                    }
                    case PropKind::Colour:
                    case PropKind::ColourHdr: {
                        glm::vec3 v = asVec(now);
                        changed = dragColour("##v", v, p.kind == PropKind::ColourHdr, p.max, grab);
                        edit = v;
                        break;
                    }
                    case PropKind::Text: { // typed; the change counts when the field is left (Enter, Tab or a click away)
                        const std::string* t = std::get_if<std::string>(&now);
                        char buf[256];
                        std::snprintf(buf, sizeof buf, "%s", t ? t->c_str() : "");
                        if (!p.choices.empty()) gui::setNextItemWidth(-(gui::frameHeight() + gui::style().itemInnerSpacing.x));
                        gui::inputText("##v", buf, sizeof buf);
                        if (gui::isItemDeactivatedAfterEdit()) {
                            edit = std::string(buf);
                            changed = true;
                        }
                        if (!p.drop.empty() && gui::beginDragDropTarget()) { // a file dragged here
                            if (gui::Payload dropped; gui::acceptDragDropPayload(p.drop.c_str(), dropped)) {
                                edit = std::string(static_cast<const char*>(dropped.data), size_t(dropped.size));
                                changed = true;
                            }
                            gui::endDragDropTarget();
                        }
                        if (!p.choices.empty()) { // or picked from the list
                            gui::sameLine(0.0f, gui::style().itemInnerSpacing.x);
                            if (gui::beginCombo("##pick", "", gui::ComboFlags::NoPreview)) {
                                for (const std::string& c : p.choices)
                                    if (gui::selectable(c.empty() ? "(none)" : c.c_str(), t && c == *t)) {
                                        edit = c;
                                        changed = true;
                                    }
                                gui::endCombo();
                            }
                        }
                        break;
                    }
                    }
                    if (three) {
                        // The tooltip of whichever of the numbers the mouse is on: "Position: y".
                        if (grab.hovered >= 0 && gui::beginTooltip()) {
                            gui::pushTextWrapPos(gui::fontSize() * 28.0f);
                            gui::textUnformatted((p.name + ": ").c_str());
                            gui::sameLine(0.0f, 0.0f);
                            gui::textColored(colourVec(grab.hovered < 3 ? kChannel[grab.hovered] : ui::Colour::Lilac), "%s", grab.channel);
                            gui::separator();
                            gui::textColored(colourVec(ui::Colour::Muted), "%s", why.c_str());
                            gui::popTextWrapPos();
                            gui::endTooltip();
                        }
                    } else {
                        ui::explain(p.name.c_str(), why.c_str());
                    }
                    // Undo: one step per drag (from where it was grabbed), one per click for check boxes and lists.
                    const bool instant = p.kind == PropKind::Bool || p.kind == PropKind::Choice || p.kind == PropKind::Text;
                    // Three numbers (and a swatch) are several items: any of them grabbed counts.
                    const bool activated = three ? grab.activated : gui::isItemActivated();
                    const bool released = three ? grab.released : gui::isItemDeactivatedAfterEdit();
                    if (activated || (instant && changed)) m_propBefore = now;
                    if (changed) {
                        editor::apply(p, edit);
                        changedAny = true;
                        m_propWatchKey = what + "/" + p.name;
                        m_propWatchValue = p.get();
                        m_propWatchUntil = gui::frameCount() + 4;
                        m_propFought.clear();
                    }
                    // Set back by the running game (its code sets it every frame): the box would just jump back with no word.
                    const std::string key = what + "/" + p.name;
                    if (!changed && key == m_propWatchKey && gui::frameCount() <= m_propWatchUntil && !editor::sameValue(p.get(), m_propWatchValue)) {
                        m_propFought = key;
                        m_propWatchKey.clear();
                    }
                    if (key == m_propFought)
                        ui::message(ui::Colour::Warn, "The running game sets this itself every frame, so a typed value goes straight back. "
                                                      "Change it where the game's code sets it (its scripts are in the Project panel's scripts/ folder).");
                    if (released || (instant && changed)) {
                        const PropValue before = m_propBefore, after = p.get();
                        if (!editor::sameValue(before, after)) {
                            auto set = p.set;
                            // Undo and redo pick what they change again, so the Inspector shows the value going back.
                            m_undo.push({ what + ": " + p.name, [this, set, before, item = m_selected, had = m_hasSelection] { set(before); if (had) pickAgain(item); },
                                          [this, set, after, item = m_selected, had = m_hasSelection] { set(after); if (had) pickAgain(item); } });
                        }
                    }
                }
                if (showReset) {
                    gui::sameLine(0.0f, gui::style().itemInnerSpacing.x);
                    gui::setCursorPosX(gui::cursorPosX() + std::max(0.0f, gui::contentRegionAvail().x - gui::frameHeight()));
                    ui::pushIconTint(ui::colour(ui::Colour::Lilac));
                    if (ui::iconButton(tb::ArrowBackUp, "reset", ("Back to " + editor::formatValue(p, *p.reset) + " (one undo step).").c_str())) {
                        PropValue before = now;
                        const PropValue after = *p.reset;
                        editor::apply(p, after);
                        auto set = p.set;
                        m_undo.push({ what + ": reset " + p.name, [this, set, kept = std::move(before), item = m_selected, had = m_hasSelection] { set(kept); if (had) pickAgain(item); },
                                      [this, set, after, item = m_selected, had = m_hasSelection] { set(after); if (had) pickAgain(item); } });
                        changedAny = true;
                    }
                    ui::popIconTint();
                }
                gui::popId();
            }
            gui::endTable();
            // The line between the names and the values: drag it to make the names column wider or narrower.
            const glm::vec2 tableEnd = gui::cursorScreenPos();
            const float lineX = tableTop.x + labelW + gui::style().cellPadding.x;
            gui::setCursorScreenPos(glm::vec2(lineX - 3.0f, tableTop.y));
            gui::invisibleButton("##labelSplit", glm::vec2(6.0f, std::max(1.0f, tableEnd.y - tableTop.y)));
            const bool hot = gui::isItemHovered() || gui::isItemActive();
            if (hot) gui::setMouseCursor(gui::Cursor::ResizeEW);
            if (gui::isItemActive()) {
                m_prefs.labelColumn = std::clamp(m_prefs.labelColumn + gui::mouseDelta().x / fs, 3.0f, 30.0f);
                m_labelColumnDragged = true;
            } else if (m_labelColumnDragged && !gui::isMouseDown(khy::MouseButton::Left)) {
                m_labelColumnDragged = false;
                editor::savePrefs(m_prefs); // remembered for the next start
            }
            if (hot) gui::windowDrawList().addLine(glm::vec2(lineX, tableTop.y), glm::vec2(lineX, tableEnd.y), ui::colour(ui::Colour::Lilac), 2.0f);
            ui::explain("Column line", "Drag it left or right: the names column gets narrower or wider, in every section. The editor remembers it.");
            gui::setCursorScreenPos(tableEnd);
        }
        ui::endSection();
        gui::popId();
    }
    return changedAny;
}

// ---------------------------------------------------------------- E9 scene cameras

bool EditorModule::isSceneCamera(uint32_t instance) const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return false;
    const std::string key = scripts->placedKey(instance);
    if (key.empty()) return false;
    if (scripts->viewCamera() == key) return true;
    const std::string* name = scripts->prefabOf(instance);
    const prefab::Prefab* p = name ? scripts->prefabs().get(*name) : nullptr;
    return p && p->find("view") >= 0;
}

void EditorModule::aimSceneCamera(uint32_t instance, const glm::vec3& eye, const glm::vec3& forwardIn, float fovDegrees, const char* what) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) return;
    const std::string key = scripts->placedKey(instance);
    if (key.empty()) return;
    const glm::vec3 f = glm::length(forwardIn) > 1e-6f ? glm::normalize(forwardIn) : glm::vec3(0.0f, 0.0f, 1.0f);
    // Its view part in its own axes, so the view (not the model's foot) lands on the eye.
    const glm::mat4 m = models->transform(instance);
    glm::mat4 view;
    if (!scripts->prefabPartWorld(instance, "view", view)) view = m;
    const glm::vec3 local = glm::vec3(glm::inverse(m) * glm::vec4(glm::vec3(view[3]), 1.0f));
    PlacedOverride before = decomposePlacement(m);
    before.tint = models->instanceTint(instance);
    before.visible = models->instanceVisible(instance);
    PlacedOverride after = before;
    after.yawDegrees = glm::degrees(std::atan2(f.x, f.z));
    after.position = glm::vec3(0.0f);
    after.position = eye - glm::vec3(composePlacement(after) * glm::vec4(local, 1.0f));
    const EditorOverrides::SceneCamera camBefore = scripts->sceneCamera(key);
    EditorOverrides::SceneCamera camAfter = camBefore;
    // The view part's own tip (none for + Add > Camera) is kept: pitch makes up the rest.
    const glm::vec3 vf = glm::vec3(view[2]);
    const float partPitch = glm::dot(vf, vf) > 1e-8f ? glm::degrees(std::asin(std::clamp(glm::normalize(vf).y, -1.0f, 1.0f))) : 0.0f;
    camAfter.pitchDegrees = std::clamp(glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f))) - partPitch, -89.0f, 89.0f);
    if (fovDegrees > 0.0f) camAfter.fovDegrees = fovDegrees;
    auto apply = [this, key](const PlacedOverride& p, const EditorOverrides::SceneCamera& c) {
        applyPlacement(key, p);
        if (auto* s = m_app->getModule<ScriptModule>()) s->setSceneCamera(key, c);
    };
    apply(after, camAfter);
    m_undo.push({ what, [apply, before, camBefore] { apply(before, camBefore); }, [apply, after, camAfter] { apply(after, camAfter); } });
}

void EditorModule::sceneCameraExtras(const Item& item) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) return;
    if (item.kind == Item::Kind::Camera) {
        // The game's own camera is set by its code each frame: a scene camera made here is one to place and edit.
        gui::separator();
        if (const std::string& using_ = scripts->viewCamera(); !using_.empty()) {
            const uint32_t at = scripts->placedInstance(using_);
            const std::string n = at ? models->name(at) : std::string();
            ui::hintf("The game looks from the scene camera %s now: pick it in the Scene tree to move it.", (n.empty() ? using_ : n).c_str());
        }
        if (ui::button(tb::CameraPlus, "Make a scene camera here",
                       "Places a camera (as + Add > Camera) where the game's camera is now, looking the same way and as wide, and the game looks "
                       "from it from now on: move it, turn it and set its field of view like any node. Save keeps it; untick \"The game looks from "
                       "here\" for the game's own camera again.")) {
            const Camera cam = m_app->gameCamera();
            if (const uint32_t made = placeAsset("add:camera", cam.position, 0.0f)) {
                aimSceneCamera(made, cam.position, cam.target - cam.position, cam.fovDegrees, "Make a scene camera here");
                scripts->setViewCamera(scripts->placedKey(made));
                pickModelItem(made);
            }
        }
        return;
    }
    if (item.kind != Item::Kind::Model || !isSceneCamera(item.id)) return;
    const std::string key = scripts->placedKey(item.id);
    gui::separator();
    if (ui::button(tb::Eye, "Look through it", "The scene view looks from this camera, as the game will (the free camera moves there: fly on from it).")) {
        glm::vec3 pos, look;
        float fov = 0.0f;
        if (scripts->sceneCameraShot(key, pos, look, fov)) {
            setFreeCamera(true);
            Camera c = m_app->gameCamera();
            c.position = pos;
            c.target = look;
            m_fly = editor::FlyCamera::from(c);
            m_fly.speed = m_prefs.flySpeed;
        }
    }
    gui::sameLine();
    if (ui::button(tb::Target, "Move it to the view", "Puts this camera where the scene view looks from now, looking the same way (one undo step, kept by Save)."))
        aimSceneCamera(item.id, m_fly.position, m_fly.forward(), 0.0f, "Move camera to the view");
}

} // namespace khy
