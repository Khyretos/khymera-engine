// The icon picker (Kees 2026-11-26): every Tabler icon (6261, khy/EditorIconNames.h) found by name in a search bar,
// a colour button to the right of it, a full 6 x 4 grid and paging under it (< page / pages >). The first page holds
// the usual ones for a group (folder, tree, home...). Used for a group's icon and for any model's own icon and colour,
// from the Scene tree's right-click > Icon and from the Inspector (its Icon row, or a right-click on its icon).

#include "khy/modules/EditorModule.h"
#include "khy/EditorIconNames.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Index.h"

#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace khy {

namespace {
namespace tb = ui::icons::tb;

constexpr int kColumns = 6, kRows = 4, kPerPage = kColumns * kRows;
// The first page with an empty search: what groups are mostly for (the 22 of the old grid, and two to fill it).
constexpr const char* kUsual[kPerPage] = { "folder", "home",  "building", "tree",  "trees", "plant",   "wall",  "door",
                                           "fence",  "lamp",  "bulb",     "car",   "users", "sword",   "box",   "star",
                                           "flag",   "heart", "flame",    "droplet", "map", "tag",     "camera", "cube" };

struct PickerState {
    std::string search;
    int page = 0;
    std::string lastSearch;
};
std::map<std::string, PickerState> g_pickers; // by the picker's id: each keeps its search and page

std::string lower(std::string s) {
    for (char& c : s) c = c == ' ' || c == '_' ? '-' : char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The icons the search finds: the usual ones first while it is empty, then every icon by name.
const std::vector<ui::NamedIcon>& found(const std::string& search) {
    static std::string cachedFor = "\x01";
    static std::vector<ui::NamedIcon> list;
    if (search == cachedFor) return list;
    cachedFor = search;
    list.clear();
    const std::string q = lower(search);
    if (q.empty())
        for (const char* n : kUsual)
            if (auto ic = ui::iconByName(n)) list.push_back({ n, *ic });
    for (const ui::NamedIcon& n : ui::namedIcons()) {
        if (q.empty() ? std::find(std::begin(kUsual), std::end(kUsual), std::string(n.name)) != std::end(kUsual)
                      : std::string(n.name).find(q) == std::string::npos)
            continue;
        list.push_back(n);
    }
    return list;
}

} // namespace

bool EditorModule::parseHexColour(const std::string& hex, glm::vec3& out) {
    unsigned r = 0, g = 0, b = 0;
    if (hex.size() != 7 || hex[0] != '#' || std::sscanf(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) != 3) return false;
    out = glm::vec3(float(r), float(g), float(b)) / 255.0f;
    return true;
}

std::string EditorModule::hexColour(const glm::vec3& c) {
    char buf[8];
    auto byte = [](float v) { return unsigned(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    std::snprintf(buf, sizeof buf, "#%02x%02x%02x", byte(c.r), byte(c.g), byte(c.b));
    return buf;
}

// Returns true while the pick changes `icon` or `colour`; `done` is set when the change is finished (an icon clicked,
// the colour picker let go): that is when the caller makes its undo step.
bool EditorModule::iconPicker(const char* id, std::string& icon, std::string& colour, uint32_t kindTint, bool& done) {
    done = false;
    bool changed = false;
    gui::pushId(id);
    PickerState& st = g_pickers[id];
    const float fs = gui::fontSize();
    const float cell = gui::frameHeight();
    const float gridW = kColumns * cell + (kColumns - 1) * gui::style().itemSpacing.x;
    // The search bar and, right of it, the colour.
    gui::setNextItemWidth(std::max(fs * 6.0f, gridW - cell - gui::style().itemSpacing.x));
    gui::inputTextWithHint("##iconSearch", "Search icons", st.search);
    ui::tip("Type part of a name (tree, car, sword, camera...): every Tabler icon whose name holds it shows below.");
    gui::sameLine();
    glm::vec3 rgb = gui::toVec4(kindTint);
    parseHexColour(colour, rgb);
    float c[3] = { rgb.r, rgb.g, rgb.b };
    if (gui::colorEdit3("##iconColour", c, gui::ColorEditFlags::NoInputs | gui::ColorEditFlags::NoLabel)) {
        colour = hexColour(glm::vec3(c[0], c[1], c[2]));
        changed = true;
    }
    if (gui::isItemDeactivatedAfterEdit()) done = true;
    ui::tip(colour.empty() ? "The icon's colour: now the kind's own. Click to pick one." : ("The icon's colour: " + colour + ". Click to pick another.").c_str());
    if (st.search != st.lastSearch) {
        st.lastSearch = st.search;
        st.page = 0;
    }
    const std::vector<ui::NamedIcon>& list = found(st.search);
    const int pages = std::max(1, int((list.size() + kPerPage - 1) / kPerPage));
    st.page = std::clamp(st.page, 0, pages - 1);
    // The grid: always 6 x 4 (an empty cell keeps its place, so the paging below does not jump).
    const uint32_t tint = colour.empty() ? kindTint : gui::toU32(glm::vec4(c[0], c[1], c[2], 1.0f));
    for (int k = 0; k < kPerPage; ++k) {
        const size_t at = khy::toIndex(st.page * kPerPage + k);
        if (k % kColumns != 0) gui::sameLine();
        if (at >= list.size()) {
            gui::dummy(glm::vec2(cell));
            continue;
        }
        const ui::NamedIcon& n = list[at];
        const bool now = icon == n.name;
        gui::pushId(int(at));
        ui::pushIconTint(tint);
        if (ui::iconButton(n.icon, "##pick", (std::string(n.name) + (now ? ": it has it now." : "")).c_str())) {
            icon = n.name;
            changed = done = true;
        }
        ui::popIconTint();
        if (now) gui::windowDrawList().addRect(gui::itemRectMin(), gui::itemRectMax(), ui::colour(ui::Colour::Neon), fs * 0.2f, 2.0f);
        gui::popId();
    }
    if (list.empty()) gui::textDisabled("No icon is called that.");
    // Paging: < page / pages >, the page in the middle.
    const float rowX = gui::cursorPosX();
    gui::beginDisabled(st.page == 0);
    if (ui::iconButton(tb::ChevronLeft, "##prevPage", "The page before.")) --st.page;
    gui::endDisabled();
    gui::sameLine();
    char label[32];
    std::snprintf(label, sizeof label, "%d / %d", st.page + 1, pages);
    const float lw = gui::calcTextSize(label).x;
    gui::setCursorPosX(rowX + cell + gui::style().itemSpacing.x + std::max(0.0f, (gridW - 2.0f * cell - 2.0f * gui::style().itemSpacing.x - lw) * 0.5f));
    gui::alignTextToFramePadding();
    gui::textUnformatted(label);
    ui::tip(("Page " + std::to_string(st.page + 1) + " of " + std::to_string(pages) + ": " + std::to_string(list.size()) + " icons.").c_str());
    gui::sameLine();
    gui::setCursorPosX(rowX + gridW - cell);
    gui::beginDisabled(st.page + 1 >= pages);
    if (ui::iconButton(tb::ChevronRight, "##nextPage", "The next page.")) ++st.page;
    gui::endDisabled();
    if (!icon.empty() || !colour.empty()) {
        if (ui::button(tb::ArrowBackUp, "Kind's own", "Take the icon and colour of your own off: it shows its kind's again.")) {
            icon.clear();
            colour.clear();
            changed = done = true;
        }
    }
    gui::popId();
    return changed;
}

void EditorModule::idAtRight(const std::string& shown, const std::string& what, const char* copyTip, const std::string& copied) {
    ui::pushFont(ui::font(ui::Font::Code));
    const float textW = gui::calcTextSize(shown.c_str()).x;
    gui::popFont();
    const float w = textW + gui::style().itemInnerSpacing.x + gui::frameHeight();
    gui::sameLine();
    const float right = gui::cursorPosX() + gui::contentRegionAvail().x;
    gui::setCursorPosX(std::max(gui::cursorPosX(), right - w));
    gui::alignTextToFramePadding();
    ui::pushFont(ui::font(ui::Font::Code));
    gui::textDisabled("%s", shown.c_str());
    gui::popFont();
    ui::explain("ID", what.c_str());
    gui::sameLine(0.0f, gui::style().itemInnerSpacing.x);
    if (ui::iconButton(tb::Copy, "copy-id", copyTip)) gui::setClipboardText(copied.c_str());
}

float EditorModule::inspectorIconSize() const {
    gui::Font* heading = ui::font(ui::Font::Heading);
    return std::round(gui::fontLoadedSize(heading) * 1.7f);
}

void EditorModule::inspectorIcon(ui::Icon icon, uint32_t tint, bool exact, bool group, const std::string& key) {
    gui::pushId("inspIcon");
    // Big, and the title beside it centred on it (Kees 2026-11-29: "the icon of the object is so small, it should be bigger
    // and centered").
    ui::iconSized(icon, tint, inspectorIconSize(), exact);
    const bool can = !key.empty();
    if (can) {
        if (gui::isItemHovered() && (gui::isMouseReleased(khy::MouseButton::Right) || gui::isMouseClicked(khy::MouseButton::Left)))
            gui::openPopup("iconPopup");
        ui::explain("Icon", "Its icon in the Scene tree and here. Right-click (or click) it for another icon or colour.");
        if (gui::beginPopup("iconPopup")) {
            iconEditor("inspectorIcon", group, key, tint);
            gui::endPopup();
        }
    }
    gui::popId();
}

// A model's or a group's icon picker with undo: one step per finished change (a click, a colour let go).
void EditorModule::iconEditor(const char* id, bool group, const std::string& key, uint32_t kindTint) {
    auto* s = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!s || key.empty()) return;
    EditorOverrides::ItemIcon now;
    if (group) {
        const auto& gi = s->placedGroupInfo()[key];
        now = { gi.icon, gi.colour };
    } else if (const auto* own = s->placedIcon(key)) {
        now = *own;
    }
    static std::map<std::string, EditorOverrides::ItemIcon> before; // the value when a colour drag started
    const std::string slot = (group ? "g:" : "m:") + key;
    EditorOverrides::ItemIcon next = now;
    bool done = false;
    if (!iconPicker(id, next.icon, next.colour, kindTint, done) && !done) return;
    if (!before.count(slot)) before[slot] = now;
    auto apply = [this, group, key](const EditorOverrides::ItemIcon& v) {
        auto* sm = m_app->getModule<ScriptModule>();
        if (!sm) return;
        if (group) {
            groupId(key);
            sm->placedGroupInfo()[key].icon = v.icon;
            sm->placedGroupInfo()[key].colour = v.colour;
        } else {
            sm->setPlacedIcon(key, v);
        }
    };
    apply(next);
    if (done) {
        const EditorOverrides::ItemIcon was = before[slot];
        before.erase(slot);
        if (was.icon != next.icon || was.colour != next.colour)
            m_undo.push({ group ? "Group icon" : "Icon", [apply, was] { apply(was); }, [apply, next] { apply(next); } });
    }
}

} // namespace khy
