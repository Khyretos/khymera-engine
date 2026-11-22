// The editor's Kit panel (task 171, docs/KITS.md "In the editor"): a pack's kit tags as the
// generators read them. Every piece with its role, tags, footprint in grid cells, pivot, sockets
// and (for a weapon) its grip; the guess's hit rate, how many are measured, which ones a person
// fixed, and what a dungeon, a city or a fight would still lack. Read-only: a kit is fixed in its
// file (assets/kits/<pack>.kit.json, "by": "hand"), and `./kke kit guess` keeps those fixes.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Kit.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;

namespace {

// The panel's own choices (one editor a program): which kit, the filters, the piece picked.
struct KitView {
    std::string pack;
    int role = -1; // -1 every role
    char filter[64] = {};
    bool onlyGuessed = false; // only the props by default (the misses a person should look at)
    std::string picked;
};
KitView& view() {
    static KitView v;
    return v;
}

std::string lowerOf(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string joinTags(const kit::Piece& p) {
    std::string s;
    for (const std::string& t : p.tags) s += (s.empty() ? "" : " ") + t;
    return s;
}

void pieceDetails(const kit::Kit& k, const kit::Piece& p) {
    ui::heading(nf::CodTag, p.name.c_str());
    ui::field("Role", kit::roleName(p.role), "What a generator asks for to get it (floor, wall, door, stair, prop ...).");
    ui::field("Why", p.rule.empty() ? "-" : p.rule.c_str(), "The guess's rule: which word of the name decided its role.");
    ui::field("By", p.by.c_str(), "guess: the auto-guess; hand: a person fixed it in the kit file (a new guess keeps it).");
    const std::string tags = joinTags(p);
    ui::field("Tags", tags.empty() ? "-" : tags.c_str(), "The words of its name and the game words (interactable, pickup, garbage, openable, sittable ...).");
    if (!p.file.empty()) ui::field("File", p.file.c_str(), "Its path inside the pack (the pack stays on the PC: only the tags are in git).");
    char line[160];
    if (p.bounds.known) {
        const glm::vec3 s = p.bounds.size();
        std::snprintf(line, sizeof line, "%.2f x %.2f x %.2f m", static_cast<double>(s.x), static_cast<double>(s.y), static_cast<double>(s.z));
        ui::field("Size", line, "Measured from the model (width x height x depth, metres).");
        std::snprintf(line, sizeof line, "%d x %d cells of %.2f m%s", p.cells.x, p.cells.y, static_cast<double>(k.module), p.fitsCell ? ", whole cells" : "");
        ui::field("Footprint", line, "Its size on the pack's grid. Whole cells: within 15% of a whole number of cells, so it lines up with its neighbours.");
        ui::field("Pivot", p.pivot.empty() ? "-" : p.pivot.c_str(), "Where its origin is: centre, start (a wall's left end), corner, or offset.");
    } else {
        ui::field("Size", "not measured", "No bounds yet: ./kke kit guess --measure on the PC reads them from the pack.");
    }
    if (!p.sockets.empty()) {
        std::string s;
        for (const kit::Socket& so : p.sockets) s += (s.empty() ? "" : ", ") + so.name;
        ui::field("Sockets", s.c_str(), "Where it joins the next piece: a wall's start, end and top, a floor's four edges, a weapon's hilt.");
    }
    if (p.hasGrip) {
        const kit::Grip& g = p.grip;
        static const char* axes[] = { "x", "y", "z" };
        std::snprintf(line, sizeof line, "%s, along %s, handle at the %s end", g.kind.c_str(), axes[std::clamp(g.axis, 0, 2)],
                      g.handleEnd > 0 ? "high" : g.handleEnd < 0 ? "low" : "middle");
        ui::field("Grip", line, "The weapon's kind and its long axis; the handle's end from the model's pivot or shape.");
        std::snprintf(line, sizeof line, "%.0f%% to %.0f%%, %s hand, %s", static_cast<double>(g.hiltFrom * 100.0f), static_cast<double>(g.hiltTo * 100.0f),
                      g.hand.c_str(), g.hands.c_str());
        ui::field("Hilt", line, "Where the hand holds it, as a share of its length from the handle's end; the hand shape (158-6) and how many hands.");
        if (g.guard >= 0.0f) {
            std::snprintf(line, sizeof line, "%.0f%%", static_cast<double>(g.guard * 100.0f));
            ui::field("Guard", line, "The cross guard, as a share of its length from the handle's end.");
        }
        std::snprintf(line, sizeof line, "%s, %.0f%% to %.0f%%%s", g.strike.c_str(), static_cast<double>(g.strikeFrom * 100.0f),
                      static_cast<double>(g.strikeTo * 100.0f), g.measured ? " (measured)" : " (from its kind)");
        ui::field("Strikes with", line, "What of it hits (task 196's strike surfaces): edge, face or point, and where along it.");
    }
}

} // namespace

bool EditorModule::showKit() {
    openView(Workspace::Procedural, editor_windows::kKit);
    m_showKit = true;
    focusWindow(editor_windows::kKit);
    return true;
}

void EditorModule::kitPanel() {
    if (!m_showKit) return;
    const std::string title = std::string(ui::utf8(nf::CodTag).s) + "  Kit" + editor_windows::kKit;
    if (!ImGui::Begin(title.c_str(), &m_showKit)) {
        ImGui::End();
        return;
    }
    KitView& v = view();
    const std::vector<const kit::Kit*> kits = kit::all();
    if (kits.empty()) {
        ImGui::TextWrapped("No kit files found (assets/kits/*.kit.json next to the program, or KKE_KITS_DIR). `./kke kit guess --pack NAME "
                           "--folder assets/synty/NAME --measure` makes one (docs/KITS.md).");
        if (!kit::lastProblem().empty()) ImGui::TextWrapped("A file failed: %s", kit::lastProblem().c_str());
        ImGui::End();
        return;
    }
    // First open: the dungeon's pack when it is there (what the generators ask first).
    if (v.pack.empty() && kit::find("POLYGON_Dungeon")) v.pack = kit::find("POLYGON_Dungeon")->pack;
    const kit::Kit* k = kits.front();
    for (const kit::Kit* c : kits)
        if (c->pack == v.pack) k = c;
    v.pack = k->pack;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
    const bool open = ImGui::BeginCombo("Pack", k->pack.c_str());
    ui::tip("Which pack's kit: one file a pack in assets/kits. Generators ask it for pieces by role and tag.");
    if (open) {
        for (const kit::Kit* c : kits)
            if (ImGui::Selectable(c->pack.c_str(), c == k)) v.pack = c->pack;
        ImGui::EndCombo();
    }
    const kit::Report r = kit::report(*k);
    ImGui::SameLine();
    ImGui::Text("%d pieces, hit rate %.1f%%, %d measured, %d by hand, %d grips", r.pieces, static_cast<double>(r.hitRate()) * 100.0, r.measured, r.byHand, r.grips);
    ui::tip("Hit rate: the share of pieces a rule named from the name's words; the rest are props until a person says. Measured: their "
            "bounds were read from the model files on the PC.");
    if (k->module > 0.0f) {
        ImGui::Text("Grid: %.2f m cells, %.2f m storeys", static_cast<double>(k->module), static_cast<double>(k->height));
        ui::tip("The pack's module: the plainest wall's width and height, rounded to half a metre. The dungeon generator uses it as its cell.");
    }
    // What each scenario still lacks, on its own line.
    ImGui::TextUnformatted("Generators:");
    ui::tip("Whether this pack has every piece each generator asks for (a weapons pack is not meant to have a dungeon).");
    for (const std::string& s : kit::scenarios()) {
        const auto miss = kit::missing(*k, s);
        ImGui::SameLine();
        if (miss.empty()) ImGui::TextColored(ImVec4(0.5f, 0.85f, 0.5f, 1.0f), "%s: all there", s.c_str());
        else ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.3f, 1.0f), "%s: %zu missing", s.c_str(), miss.size());
        std::string why = "What a " + s + " generator asks this kit for. ";
        for (const std::string& m : miss) why += "Missing " + m + ". ";
        ui::tip(why.c_str());
    }
    // Filters.
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
    const char* roleLabel = v.role < 0 ? "every role" : kit::roleName(static_cast<kit::Role>(v.role));
    const bool roles = ImGui::BeginCombo("Role", roleLabel);
    ui::tip("Show only the pieces of one role.");
    if (roles) {
        if (ImGui::Selectable("every role", v.role < 0)) v.role = -1;
        for (int i = 0; i < static_cast<int>(kit::Role::Count); ++i) {
            const char* name = kit::roleName(static_cast<kit::Role>(i));
            const auto it = r.perRole.find(name);
            if (it == r.perRole.end()) continue;
            char label[64];
            std::snprintf(label, sizeof label, "%s (%d)", name, it->second);
            if (ImGui::Selectable(label, v.role == i)) v.role = i;
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
    ImGui::InputTextWithHint("##kitfilter", "name or tag", v.filter, sizeof v.filter);
    ui::tip("Show only the pieces whose name or tags have this in them.");
    ImGui::SameLine();
    ImGui::Checkbox("Only unknown names", &v.onlyGuessed);
    ui::tip("Only the pieces no rule knew (props by default): the ones a person should look at and fix in the kit file.");

    const std::string want = lowerOf(v.filter);
    const float detailsWidth = ImGui::GetFontSize() * 22.0f;
    const float tableWidth = std::max(ImGui::GetContentRegionAvail().x - detailsWidth, ImGui::GetFontSize() * 20.0f);
    const kit::Piece* picked = nullptr;
    if (ImGui::BeginTable("kitpieces", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV,
                          ImVec2(tableWidth, 0.0f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Piece", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Role", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Cells", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("By", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("Tags", ImGuiTableColumnFlags_WidthStretch, 4.0f);
        ImGui::TableHeadersRow();
        for (const kit::Piece& p : k->pieces) {
            if (v.role >= 0 && static_cast<int>(p.role) != v.role) continue;
            if (v.onlyGuessed && !p.fallback) continue;
            const std::string tags = joinTags(p);
            if (!want.empty() && lowerOf(p.name).find(want) == std::string::npos && tags.find(want) == std::string::npos) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(p.name.c_str(), v.picked == p.name, ImGuiSelectableFlags_SpanAllColumns)) v.picked = p.name;
            ui::tip("Pick it: its size, pivot, sockets and grip show on the right.");
            ImGui::TableNextColumn();
            if (p.fallback) ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.3f, 1.0f), "%s?", kit::roleName(p.role));
            else ImGui::TextUnformatted(kit::roleName(p.role));
            ImGui::TableNextColumn();
            if (p.bounds.known) ImGui::Text("%dx%d%s", p.cells.x, p.cells.y, p.fitsCell ? "" : "~");
            else ImGui::TextDisabled("-");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(p.by.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(tags.c_str());
        }
        ImGui::EndTable();
    }
    if (!v.picked.empty()) picked = k->find(v.picked);
    ImGui::SameLine();
    ImGui::BeginChild("kitpiece", ImVec2(0.0f, 0.0f));
    if (picked) pieceDetails(*k, *picked);
    else {
        ImGui::TextWrapped("Pick a piece to see its size, pivot, sockets and grip. A '?' role is the guess's default (a prop): no rule "
                           "knew the name. '~' cells: measured, but not whole cells. Fix a piece in this pack's file in assets/kits "
                           "with \"by\": \"hand\".");
        for (const std::string& n : k->notes) ImGui::TextWrapped("Note: %s", n.c_str());
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace kke
