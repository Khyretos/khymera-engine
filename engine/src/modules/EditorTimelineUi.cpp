// The editor's Timeline panel (task 64, docs/EDITOR.md "The Timeline panel"): the timelines a game's scripts
// made with timeline.create / timeline.load (docs/TIMELINE.md), on a track view. Tracks show their keys as
// diamonds; events, markers, spans and clips have rows of their own. Click the ruler to scrub (the game's
// bound functions see the values), drag a key, event, marker, span or clip to move it, double-click a track
// row to add a key there. Record keys the game's camera while the timeline plays. Every edit is one undo
// step; Save writes the timeline back to its JSON file (timelines/timeline<id>.json for one made in Lua).
// Render to video writes the frame plan and prints the command line (fixed time step, one picture a frame).
//
// Test hooks (the build thread cannot click): KKE_EDITOR_TIMELINE_STEPS=step,step,... runs one step every 15 frames
// once the timeline is open, through the same calls the mouse uses: select:T:I, dragkey:T:I:seconds, addkey:T:seconds,
// deletekey:T:I, event:seconds:name, marker:seconds:name, keycamera, record:frames, undo, redo, save, render, scrub:seconds.
// KKE_EDITOR_TIMELINE=<id>[:<seconds>[:play][:select]] opens the panel on that timeline, scrubbed to that time
// (or playing), with the second key of the first track selected for :select.
#include "kke/modules/EditorModule.h"
#include "kke/Parse.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/Log.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/ScriptTimeline.h"
#include "kke/modules/ScriptModule.h"

#include <imgui.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;

namespace {

constexpr float kLabelWidth = 150.0f, kRowHeight = 22.0f, kRulerHeight = 24.0f, kKeyRadius = 6.0f;
constexpr float kRecordEvery = 0.25f; // seconds between the keys Record makes

// Selected things.
enum Sel { SelNone = -1, SelKey, SelEvent, SelMarker, SelSpan, SelClip };

// A track's value at a time, from its keys.
glm::vec4 sampleTrack(const TimelineTrack& tr, float t) {
    if (tr.keys.empty()) return glm::vec4(0.0f);
    if (t <= tr.keys.front().time) return tr.keys.front().value;
    if (t >= tr.keys.back().time) return tr.keys.back().value;
    size_t i = 0;
    while (i + 1 < tr.keys.size() && tr.keys[i + 1].time <= t) ++i;
    const TimelineKey &a = tr.keys[i], &b = tr.keys[i + 1];
    const float span = std::max(b.time - a.time, 1e-6f);
    const float k = applyEase(a.ease, (t - a.time) / span);
    if (tr.kind == ValueKind::Quat) {
        const glm::quat q = glm::slerp(glm::quat(a.value.w, a.value.x, a.value.y, a.value.z), glm::quat(b.value.w, b.value.x, b.value.y, b.value.z), k);
        return glm::vec4(q.x, q.y, q.z, q.w);
    }
    return glm::mix(a.value, b.value, k);
}

ImU32 rowColour(int row) { return row % 2 ? IM_COL32(255, 255, 255, 10) : IM_COL32(255, 255, 255, 4); }

} // namespace

bool EditorModule::showTimeline() {
    m_showTimeline = true;
    openView(Workspace::Animation, editor_windows::kTimeline);
    return true;
}

ScriptTimeline* EditorModule::scriptTimelines() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->timelines() : nullptr;
}

void EditorModule::timelineCommit(const char* label) {
    ScriptTimeline* st = scriptTimelines();
    Timeline* tl = st ? st->timeline(m_tlId) : nullptr;
    m_tlDirty = false;
    if (!tl || !m_tlSnap) return;
    auto before = std::make_shared<Timeline>(*m_tlSnap), after = std::make_shared<Timeline>(*tl);
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    const int id = m_tlId;
    auto put = [scripts, id](const std::shared_ptr<Timeline>& data) {
        ScriptTimeline* now = scripts ? scripts->timelines() : nullptr;
        if (Timeline* t = now ? now->timeline(id) : nullptr) {
            t->copyDataFrom(*data);
            now->seek(id, t->time()); // the game sees the values again
        }
    };
    m_undo.push({ std::string("Timeline: ") + label, [put, before] { put(before); }, [put, after] { put(after); } });
    m_tlEditedIds.insert(id);
    m_tlSnap = std::make_unique<Timeline>(*tl);
}

bool EditorModule::timelineSave(std::string* message) {
    ScriptTimeline* st = scriptTimelines();
    bool ok = true;
    std::string msg;
    for (int id : std::vector<int>(m_tlEditedIds.begin(), m_tlEditedIds.end())) {
        std::string where, err;
        if (st && st->save(id, &where, &err)) msg += (msg.empty() ? "" : "; ") + std::string("Saved timeline ") + where;
        else {
            ok = false;
            msg += (msg.empty() ? "" : "; ") + std::string("Timeline ") + std::to_string(id) + " not saved: " + (st ? err : "no scripts");
        }
    }
    if (ok) m_tlEditedIds.clear();
    if (message) *message = msg.empty() ? "No timeline changes to save." : msg;
    return ok;
}

// Hooks and test steps: they run every frame whatever view is up (the view only draws the panel).
void EditorModule::timelineTick() {
    ScriptTimeline* st = scriptTimelines();
    // The hook.
    if (!m_tlHookRead) {
        m_tlHookRead = true;
        if (const char* h = dev::env("KKE_EDITOR_TIMELINE"); h && *h) {
            std::string spec = h;
            m_showTimeline = true;
            m_tlHookId = kke::toInt(spec.c_str());
            const size_t c1 = spec.find(':');
            if (c1 != std::string::npos) {
                m_tlHookTime = float(kke::toDouble(spec.c_str() + c1 + 1));
                m_tlHookPlay = spec.find(":play", c1) != std::string::npos;
                m_tlHookSelect = spec.find(":select", c1) != std::string::npos;
            }
            m_tlHookPending = true;
        }
    }
    if (m_tlHookPending && st && m_open && ++m_tlHookFrames > 20) {
        if (Timeline* tl = st->timeline(m_tlHookId)) {
            m_tlHookPending = false;
            m_tlId = m_tlHookId;
            m_tlSnap = std::make_unique<Timeline>(*tl);
            if (m_tlHookSelect && !tl->tracks().empty() && tl->tracks()[0].keys.size() > 1) {
                m_tlSel = SelKey;
                m_tlTrack = 0;
                m_tlIndex = 1;
            }
            if (m_tlHookPlay) st->play(m_tlId);
            else st->seek(m_tlId, m_tlHookTime);
            openView(Workspace::Animation, editor_windows::kTimeline);
        } else if (m_tlHookFrames > 600) {
            m_tlHookPending = false;
        }
    }
    if (!m_tlStepsRead) {
        m_tlStepsRead = true;
        if (const char* h = dev::env("KKE_EDITOR_TIMELINE_STEPS"); h && *h) {
            std::string all = h, one;
            size_t from = 0;
            while (from <= all.size()) {
                const size_t comma = all.find(',', from);
                one = all.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty()) m_tlSteps.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            m_showTimeline = true;
            m_tlStepWait = 40;
        }
    }
    if (m_tlRecordFrames > 0 && --m_tlRecordFrames == 0 && st) { // a scripted record ends
        m_tlRecord = false;
        st->pause(m_tlId);
    }
    if (!m_tlSteps.empty() && st && !st->timeline(m_tlId) && !st->ids().empty()) m_tlId = st->ids().front();
    if (!m_tlSteps.empty() && st && !m_tlHookPending && m_open && m_tlStepWait-- <= 0 && st->timeline(m_tlId)) {
        m_tlStepWait = 15;
        std::vector<std::string> f;
        {
            std::stringstream ss(m_tlSteps.front());
            std::string part;
            while (std::getline(ss, part, ':')) f.push_back(part);
        }
        m_tlSteps.erase(m_tlSteps.begin());
        Timeline& tl = *st->timeline(m_tlId);
        auto num = [&](size_t i) { return i < f.size() ? float(kke::toDouble(f[i].c_str())) : 0.0f; };
        auto idx = [&](size_t i) { return i < f.size() ? size_t(std::max(0, kke::toInt(f[i].c_str()))) : size_t(0); };
        if (!m_tlDirty || !m_tlSnap) m_tlSnap = std::make_unique<Timeline>(tl);
        const std::string& cmd = f.empty() ? std::string() : f[0];
        bool edited = true;
        if (cmd == "select") {
            m_tlSel = SelKey;
            m_tlTrack = idx(1);
            m_tlIndex = idx(2);
            edited = false;
        } else if (cmd == "dragkey") {
            m_tlSel = SelKey;
            m_tlTrack = idx(1);
            m_tlIndex = tl.moveKey(idx(1), idx(2), num(3));
            m_tlLabel = "move key";
        } else if (cmd == "addkey" && idx(1) < tl.tracks().size()) {
            tl.addKey(idx(1), num(2), sampleTrack(tl.tracks()[idx(1)], num(2)), Ease::SmoothStep);
            m_tlLabel = "add key";
        } else if (cmd == "deletekey") {
            tl.removeKey(idx(1), idx(2));
            m_tlSel = SelNone;
            m_tlLabel = "delete key";
        } else if (cmd == "event") {
            tl.addEvent(num(1), f.size() > 2 ? f[2] : "cue");
            m_tlLabel = "add event";
        } else if (cmd == "marker") {
            tl.addMarker(num(1), f.size() > 2 ? f[2] : "cue");
            m_tlLabel = "add marker";
        } else if (cmd == "keycamera" && m_app) {
            const Camera& cam = m_app->gameCamera();
            for (const char* prop : { "position", "target" }) {
                size_t n = tl.tracks().size();
                for (size_t i = 0; i < tl.tracks().size(); ++i)
                    if (tl.tracks()[i].target == "camera" && tl.tracks()[i].property == prop) n = i;
                if (n == tl.tracks().size()) n = tl.addTrack("camera", prop, ValueKind::Vec3);
                tl.addVec3Key(n, tl.time(), std::string(prop) == "position" ? cam.position : cam.target, Ease::SmoothStep);
            }
            m_tlLabel = "key camera";
        } else if (cmd == "record") {
            m_tlRecord = true;
            m_tlRecordFrames = std::max(1, kke::toInt(f.size() > 1 ? f[1].c_str() : "120"));
            st->play(m_tlId);
            edited = false;
        } else if (cmd == "undo") {
            undo();
            edited = false;
        } else if (cmd == "redo") {
            redo();
            edited = false;
        } else if (cmd == "save") {
            m_tlEditedIds.insert(m_tlId);
            timelineSave(&m_tlMsg);
            edited = false;
        } else if (cmd == "render") {
            timelineRender(&m_tlMsg);
            edited = false;
        } else if (cmd == "scrub") {
            st->pause(m_tlId);
            st->seek(m_tlId, num(1));
            edited = false;
        } else {
            log::get(name())->warn("KKE_EDITOR_TIMELINE_STEPS: unknown step '{}'", cmd);
            edited = false;
        }
        if (edited) timelineCommit(m_tlLabel.c_str());
    }
}

void EditorModule::timelinePanel() {
    ScriptTimeline* st = scriptTimelines();
    if (!m_showTimeline) return;
    const std::string title = std::string(ui::utf8(nf::CodSymbolEvent).s) + "  Timeline" + editor_windows::kTimeline;
    if (!ImGui::Begin(title.c_str(), &m_showTimeline)) {
        ImGui::End();
        return;
    }
    const std::vector<int> ids = st ? st->ids() : std::vector<int>{};
    if (ids.empty()) {
        ImGui::TextWrapped("No timelines here: the game's scripts haven't called timeline.create or timeline.load (docs/TIMELINE.md). "
                           "The biomes game loads a flyover (scripts/timelines/flyover.json).");
        ImGui::End();
        return;
    }
    if (std::find(ids.begin(), ids.end(), m_tlId) == ids.end()) {
        m_tlId = ids.front();
        m_tlSel = SelNone;
        m_tlSnap.reset();
    }
    Timeline* tl = st->timeline(m_tlId);
    if (!m_tlDirty || !m_tlSnap) m_tlSnap = std::make_unique<Timeline>(*tl); // before whatever changes this frame

    // The timeline picked.
    {
        const std::string file = st->fileOf(m_tlId);
        const std::string now = "#" + std::to_string(m_tlId) + "  " + (file.empty() ? st->sourceOf(m_tlId) : file);
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::BeginCombo("##tlpick", now.c_str())) {
            for (int id : ids) {
                const std::string f = st->fileOf(id);
                const std::string label = "#" + std::to_string(id) + "  " + (f.empty() ? st->sourceOf(id) : f);
                if (ImGui::Selectable(label.c_str(), id == m_tlId)) {
                    m_tlId = id;
                    m_tlSel = SelNone;
                    m_tlSnap.reset();
                }
            }
            ImGui::EndCombo();
        }
        ui::tip("The timelines the game's scripts made. A name with a file was read by timeline.load and saves back to it.");
    }
    tl = st->timeline(m_tlId);
    const float length = std::max(tl->duration(), 0.1f);
    // Transport.
    ImGui::SameLine();
    if (ImGui::Button(tl->playing() ? "Pause" : "Play")) tl->playing() ? st->pause(m_tlId) : st->play(m_tlId);
    ui::itemTip("Plays the timeline in the running game: whatever its scripts bound to it moves.");
    ImGui::SameLine();
    if (ImGui::Button("Stop")) st->stop(m_tlId);
    ui::itemTip("Back to the start; what the timeline switched on goes off.");
    ImGui::SameLine();
    float time = tl->time();
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::SliderFloat("##tltime", &time, 0.0f, length, "%.2f s")) {
        st->pause(m_tlId);
        st->seek(m_tlId, time);
    }
    ui::itemTip("The playhead: drag to scrub. The game's bound functions get the values at that time.");
    ImGui::SameLine();
    ImGui::TextDisabled("%.1f s%s", double(length), tl->playing() ? ", playing" : "");

    // What can be added.
    bool changed = false;
    const char* kinds[] = { "scalar", "vec3", "quat", "color" };
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputText("##tltarget", m_tlTarget, sizeof(m_tlTarget));
    ui::itemTip("A track's target: the name the game's bind() function listens to (camera, door, sun ...).");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputText("##tlprop", m_tlProp, sizeof(m_tlProp));
    ui::itemTip("A track's property (position, height, color ...).");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70.0f);
    ImGui::Combo("##tlkind", &m_tlKindIdx, kinds, 4);
    ui::itemTip("What the track holds: a number, a vector, a turn or a colour.");
    ImGui::SameLine();
    if (ImGui::Button("Add track") && m_tlTarget[0] && m_tlProp[0]) {
        ValueKind k = ValueKind::Scalar;
        valueKindFromName(kinds[m_tlKindIdx], k);
        const size_t n = tl->addTrack(m_tlTarget, m_tlProp, k);
        glm::vec4 v(0.0f);
        if (k == ValueKind::Quat) v = glm::vec4(0, 0, 0, 1);
        if (k == ValueKind::Color) v = glm::vec4(1.0f);
        tl->addKey(n, tl->time(), v);
        changed = true;
        m_tlLabel = "add track";
    }
    ui::itemTip("A new track with one key at the playhead.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputText("##tlname", m_tlName, sizeof(m_tlName));
    ui::itemTip("The name of the event or marker to add.");
    ImGui::SameLine();
    if (ImGui::Button("Event") && m_tlName[0]) {
        tl->addEvent(tl->time(), m_tlName);
        changed = true;
        m_tlLabel = "add event";
    }
    ui::itemTip("An event at the playhead: the game hears TimelineEvent when playback passes it.");
    ImGui::SameLine();
    if (ImGui::Button("Marker") && m_tlName[0]) {
        tl->addMarker(tl->time(), m_tlName);
        changed = true;
        m_tlLabel = "add marker";
    }
    ui::itemTip("A named time to jump to (timeline.seekToMarker).");
    ImGui::SameLine();
    if (ImGui::Button("Key camera")) {
        auto keyCam = [&](const char* prop, const glm::vec3& v) {
            size_t n = tl->tracks().size();
            for (size_t i = 0; i < tl->tracks().size(); ++i)
                if (tl->tracks()[i].target == "camera" && tl->tracks()[i].property == prop) n = i;
            if (n == tl->tracks().size()) n = tl->addTrack("camera", prop, ValueKind::Vec3);
            tl->addVec3Key(n, tl->time(), v, Ease::SmoothStep);
        };
        const Camera& cam = m_app->gameCamera();
        keyCam("position", cam.position);
        keyCam("target", cam.target);
        changed = true;
        m_tlLabel = "key camera";
    }
    ui::itemTip("Keys the game camera's position and target at the playhead (tracks camera.position and camera.target).");
    ImGui::SameLine();
    ImGui::Checkbox("Record", &m_tlRecord);
    ui::itemTip("While the timeline plays, keys the game camera every quarter second: fly the camera in play, then edit the keys.");
    if (m_tlRecord && tl->playing()) {
        m_tlRecordAt += ImGui::GetIO().DeltaTime;
        if (m_tlRecordAt >= kRecordEvery) {
            m_tlRecordAt = 0.0f;
            auto keyCam = [&](const char* prop, const glm::vec3& v) {
                size_t n = tl->tracks().size();
                for (size_t i = 0; i < tl->tracks().size(); ++i)
                    if (tl->tracks()[i].target == "camera" && tl->tracks()[i].property == prop) n = i;
                if (n == tl->tracks().size()) n = tl->addTrack("camera", prop, ValueKind::Vec3);
                tl->addVec3Key(n, tl->time(), v, Ease::SmoothStep);
            };
            const Camera& cam = m_app->gameCamera();
            keyCam("position", cam.position);
            keyCam("target", cam.target);
            m_tlDirty = true; // one undo step when Record stops or the timeline does
            m_tlLabel = "record camera";
        }
    }

    // The track view.
    struct Row {
        int kind;
        size_t index;
        std::string label;
    };
    std::vector<Row> rows;
    rows.reserve(tl->tracks().size());
    for (size_t i = 0; i < tl->tracks().size(); ++i) rows.push_back({ SelKey, i, tl->tracks()[i].target + "." + tl->tracks()[i].property });
    rows.push_back({ SelEvent, 0, "events" });
    rows.push_back({ SelMarker, 0, "markers" });
    for (size_t i = 0; i < tl->spans().size(); ++i) rows.push_back({ SelSpan, i, "span: " + tl->spans()[i].target });
    for (size_t i = 0; i < tl->clips().size(); ++i) rows.push_back({ SelClip, i, "clip: " + tl->clips()[i].target });
    const float viewH = kRulerHeight + kRowHeight * float(rows.size()) + 4.0f;
    const float inspectorH = ImGui::GetTextLineHeightWithSpacing() * 4.5f + 30.0f;
    const float avail = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("##tltracks", ImVec2(0, std::max(60.0f, std::min(viewH, avail - inspectorH))), true);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float width = std::max(ImGui::GetContentRegionAvail().x, 200.0f);
        const float areaX = p0.x + kLabelWidth;
        const float areaW = width - kLabelWidth;
        if (m_tlPxPerSec <= 0.0f) m_tlPxPerSec = 60.0f;
        // Fit the whole timeline the first time.
        // (the first few frames again: a docked panel is still finding its size)
        if (!m_tlFitted || m_tlFitFrames < 10) {
            m_tlPxPerSec = std::clamp(areaW / std::max(length * 1.05f, 0.5f), 8.0f, 600.0f);
            m_tlScroll = 0.0f;
            m_tlFitted = true;
            ++m_tlFitFrames;
        }
        auto toX = [&](float t) { return areaX + (t - m_tlScroll) * m_tlPxPerSec; };
        auto toT = [&](float x) { return (x - areaX) / m_tlPxPerSec + m_tlScroll; };
        const ImVec2 size(width, viewH);
        ImGui::InvisibleButton("##tlcanvas", size, ImGuiButtonFlags_MouseButtonLeft);
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        // Zoom with the wheel, around the mouse.
        if (hovered && ImGui::GetIO().MouseWheel != 0.0f && mouse.x > areaX) {
            const float before = toT(mouse.x);
            m_tlPxPerSec = std::clamp(m_tlPxPerSec * (ImGui::GetIO().MouseWheel > 0 ? 1.15f : 1.0f / 1.15f), 4.0f, 2000.0f);
            m_tlScroll = std::max(0.0f, before - (mouse.x - areaX) / m_tlPxPerSec);
        }
        if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            m_tlScroll = std::max(0.0f, m_tlScroll - ImGui::GetIO().MouseDelta.x / m_tlPxPerSec);
        }
        // Backgrounds, ruler, grid.
        dl->AddRectFilled(p0, ImVec2(p0.x + width, p0.y + viewH), IM_COL32(0, 0, 0, 40));
        for (size_t r = 0; r < rows.size(); ++r) {
            const float y = p0.y + kRulerHeight + kRowHeight * float(r);
            dl->AddRectFilled(ImVec2(p0.x, y), ImVec2(p0.x + width, y + kRowHeight), rowColour(int(r)));
            dl->AddText(ImVec2(p0.x + 6.0f, y + 3.0f), ui::colour(ui::Colour::Warn, 0.9f), rows[r].label.c_str());
        }
        float step = 1.0f;
        for (float s : { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f, 60.0f })
            if (s * m_tlPxPerSec >= 48.0f) {
                step = s;
                break;
            }
        const float firstTick = std::floor(m_tlScroll / step) * step;
        for (int tick = 0;; ++tick) {
            const float t = firstTick + static_cast<float>(tick) * step;
            if (toX(t) >= p0.x + width) break;
            const float x = toX(t);
            if (x < areaX) continue;
            dl->AddLine(ImVec2(x, p0.y + kRulerHeight - 6.0f), ImVec2(x, p0.y + viewH), IM_COL32(255, 255, 255, 28));
            char buf[24];
            std::snprintf(buf, sizeof(buf), "%g", double(t));
            dl->AddText(ImVec2(x + 3.0f, p0.y + 3.0f), IM_COL32(255, 255, 255, 150), buf);
        }
        dl->PushClipRect(ImVec2(areaX, p0.y), ImVec2(p0.x + width, p0.y + viewH), true);
        // The end of the timeline.
        dl->AddLine(ImVec2(toX(length), p0.y), ImVec2(toX(length), p0.y + viewH), ui::colour(ui::Colour::Lilac, 0.6f), 1.0f);
        struct Hit {
            int kind = SelNone;
            size_t track = 0, index = 0;
            float d = kKeyRadius + 3.0f;
        } hit;
        auto consider = [&](int kind, size_t track, size_t index, float x, float y) {
            const float d = std::hypot(mouse.x - x, mouse.y - y);
            if (d < hit.d) hit = { kind, track, index, d };
        };
        auto diamond = [&](float x, float y, ImU32 col, bool sel) {
            const float r = kKeyRadius;
            dl->AddQuadFilled(ImVec2(x, y - r), ImVec2(x + r, y), ImVec2(x, y + r), ImVec2(x - r, y), col);
            if (sel) dl->AddQuad(ImVec2(x, y - r - 2), ImVec2(x + r + 2, y), ImVec2(x, y + r + 2), ImVec2(x - r - 2, y), IM_COL32(255, 255, 255, 255), 2.0f);
        };
        for (size_t r = 0; r < rows.size(); ++r) {
            const float cy = p0.y + kRulerHeight + kRowHeight * (float(r) + 0.5f);
            const Row& row = rows[r];
            if (row.kind == SelKey) {
                const TimelineTrack& tr = tl->tracks()[row.index];
                // The curve between keys, as a line.
                for (size_t k = 0; k < tr.keys.size(); ++k) {
                    const bool sel = m_tlSel == SelKey && m_tlTrack == row.index && m_tlIndex == k;
                    if (k + 1 < tr.keys.size())
                        dl->AddLine(ImVec2(toX(tr.keys[k].time), cy), ImVec2(toX(tr.keys[k + 1].time), cy), IM_COL32(255, 255, 255, tr.muted ? 20 : 60), 2.0f);
                    diamond(toX(tr.keys[k].time), cy, ui::colour(ui::Colour::Orange, tr.muted ? 0.4f : 1.0f), sel);
                    consider(SelKey, row.index, k, toX(tr.keys[k].time), cy);
                }
            } else if (row.kind == SelEvent) {
                for (size_t i = 0; i < tl->events().size(); ++i) {
                    const TimelineEvent& e = tl->events()[i];
                    const float x = toX(e.time);
                    diamond(x, cy, ui::colour(ui::Colour::Warn), m_tlSel == SelEvent && m_tlIndex == i);
                    dl->AddText(ImVec2(x + 9.0f, cy - 7.0f), IM_COL32(255, 255, 255, 190), e.name.c_str());
                    consider(SelEvent, 0, i, x, cy);
                }
            } else if (row.kind == SelMarker) {
                for (size_t i = 0; i < tl->markers().size(); ++i) {
                    const TimelineMarker& m = tl->markers()[i];
                    const float x = toX(m.time);
                    dl->AddLine(ImVec2(x, p0.y + kRulerHeight), ImVec2(x, p0.y + viewH), ui::colour(ui::Colour::Lilac, 0.35f));
                    diamond(x, cy, ui::colour(ui::Colour::Lilac), m_tlSel == SelMarker && m_tlIndex == i);
                    dl->AddText(ImVec2(x + 9.0f, cy - 7.0f), IM_COL32(255, 255, 255, 190), m.name.c_str());
                    consider(SelMarker, 0, i, x, cy);
                }
            } else if (row.kind == SelSpan || row.kind == SelClip) {
                const bool span = row.kind == SelSpan;
                const float start = span ? tl->spans()[row.index].start : tl->clips()[row.index].start;
                float end = span ? tl->spans()[row.index].end : tl->clips()[row.index].end;
                if (end < 0.0f) end = length;
                const bool sel = m_tlSel == row.kind && m_tlIndex == row.index;
                const ImVec2 a(toX(start), cy - 7.0f), b(std::max(toX(end), toX(start) + 4.0f), cy + 7.0f);
                dl->AddRectFilled(a, b, span ? ui::colour(ui::Colour::Warn, 0.55f) : ui::colour(ui::Colour::Lilac, 0.6f), 3.0f);
                if (sel) dl->AddRect(a, b, IM_COL32(255, 255, 255, 255), 3.0f, 2.0f);
                if (!span) dl->AddText(ImVec2(a.x + 4.0f, cy - 7.0f), IM_COL32(255, 255, 255, 220), tl->clips()[row.index].clip.c_str());
                if (mouse.x >= a.x && mouse.x <= b.x && std::fabs(mouse.y - cy) <= 8.0f && hit.kind == SelNone) hit = { row.kind, 0, row.index, 0.0f };
            }
        }
        // The playhead.
        const float px = toX(tl->time());
        dl->AddLine(ImVec2(px, p0.y), ImVec2(px, p0.y + viewH), ui::colour(ui::Colour::Orange), 2.0f);
        dl->AddTriangleFilled(ImVec2(px - 6.0f, p0.y), ImVec2(px + 6.0f, p0.y), ImVec2(px, p0.y + 9.0f), ui::colour(ui::Colour::Orange));
        dl->PopClipRect();
        // The mouse.
        auto snap = [&](float t) {
            if (ImGui::GetIO().KeyAlt) return std::max(t, 0.0f);
            const float s = 1.0f / 30.0f; // a frame of a 30 fps video
            return std::max(std::round(t / s) * s, 0.0f);
        };
        const bool inRuler = mouse.y < p0.y + kRulerHeight;
        if (ImGui::IsItemActivated()) {
            m_tlDragKind = SelNone;
            m_tlScrub = false;
            if (inRuler && mouse.x >= areaX) {
                m_tlScrub = true;
            } else if (hit.kind != SelNone) {
                m_tlSel = hit.kind;
                m_tlTrack = hit.track;
                m_tlIndex = hit.index;
                m_tlDragKind = hit.kind;
                m_tlGrabT = toT(mouse.x);
            } else {
                m_tlSel = SelNone;
            }
        }
        if (active && m_tlScrub) {
            st->pause(m_tlId);
            st->seek(m_tlId, std::clamp(snap(toT(mouse.x)), 0.0f, length));
        }
        if (active && m_tlDragKind != SelNone && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
            const float want = snap(toT(mouse.x));
            if (m_tlDragKind == SelKey) {
                if (const TimelineTrack* tr = tl->track(m_tlTrack); tr && m_tlIndex < tr->keys.size() && tr->keys[m_tlIndex].time != want) {
                    m_tlIndex = tl->moveKey(m_tlTrack, m_tlIndex, want);
                    m_tlDirty = true; // one undo step when the mouse is let go
                    m_tlLabel = "move key";
                }
            } else if (m_tlDragKind == SelEvent) {
                if (m_tlIndex < tl->events().size() && tl->events()[m_tlIndex].time != want) {
                    m_tlIndex = tl->moveEvent(m_tlIndex, want);
                    m_tlDirty = true; // one undo step when the mouse is let go
                    m_tlLabel = "move event";
                }
            } else if (m_tlDragKind == SelMarker) {
                if (m_tlIndex < tl->markers().size() && tl->markers()[m_tlIndex].time != want) {
                    m_tlIndex = tl->moveMarker(m_tlIndex, want);
                    m_tlDirty = true; // one undo step when the mouse is let go
                    m_tlLabel = "move marker";
                }
            } else if (m_tlDragKind == SelSpan || m_tlDragKind == SelClip) {
                const float delta = snap(toT(mouse.x)) - snap(m_tlGrabT);
                if (delta != 0.0f) {
                    if (m_tlDragKind == SelSpan) {
                        if (TimelineSpan* s = tl->spanAt(m_tlIndex)) {
                            const float start = std::max(s->start + delta, 0.0f), moved = start - s->start;
                            s->start = start;
                            if (s->end >= 0.0f) s->end += moved;
                        }
                    } else if (TimelineClip* c = tl->clipAt(m_tlIndex)) {
                        const float start = std::max(c->start + delta, 0.0f), moved = start - c->start;
                        c->start = start;
                        if (c->end >= 0.0f) c->end += moved;
                    }
                    m_tlGrabT = toT(mouse.x);
                    m_tlDirty = true;
                    m_tlLabel = "move";
                }
            }
        }
        // Double click on a track row: a key there.
        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !inRuler && mouse.x >= areaX && hit.kind == SelNone) {
            const int r = int((mouse.y - p0.y - kRulerHeight) / kRowHeight);
            if (r >= 0 && size_t(r) < rows.size() && rows[size_t(r)].kind == SelKey) {
                const size_t track = rows[size_t(r)].index;
                const float t = snap(toT(mouse.x));
                tl->addKey(track, t, sampleTrack(tl->tracks()[track], t), Ease::SmoothStep);
                m_tlSel = SelKey;
                m_tlTrack = track;
                for (size_t k = 0; k < tl->tracks()[track].keys.size(); ++k)
                    if (tl->tracks()[track].keys[k].time == t) m_tlIndex = k;
                changed = true;
                m_tlLabel = "add key";
            }
        }
        if (!active && m_tlDragKind != SelNone) m_tlDragKind = SelNone;
        if (!active) m_tlScrub = false;
    }
    ImGui::EndChild();
    if (ImGui::IsItemHovered() || ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) && m_tlSel != SelNone && !ImGui::GetIO().WantTextInput) {
            if (m_tlSel == SelKey) tl->removeKey(m_tlTrack, m_tlIndex);
            else if (m_tlSel == SelEvent) tl->removeEvent(m_tlIndex);
            else if (m_tlSel == SelMarker) tl->removeMarker(m_tlIndex);
            else if (m_tlSel == SelSpan) tl->removeSpan(m_tlIndex);
            else if (m_tlSel == SelClip) tl->removeClip(m_tlIndex);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete";
        }

    // The selected thing's fields.
    // A field was edited: one undo step once the widget is let go (a drag is one step, a checkbox is one).
    auto field = [&](bool edited, const char* label) {
        if (edited) {
            m_tlDirty = true;
            m_tlLabel = label;
        }
        if (m_tlDirty && !ImGui::IsItemActive() && (edited || ImGui::IsItemDeactivated())) timelineCommit(m_tlLabel.c_str());
    };
    ImGui::Separator();
    if (m_tlSel == SelKey && tl->track(m_tlTrack) && m_tlIndex < tl->track(m_tlTrack)->keys.size()) {
        TimelineTrack& tr = *tl->track(m_tlTrack);
        TimelineKey& k = tr.keys[m_tlIndex];
        ImGui::TextDisabled("%s.%s (%s), key %zu", tr.target.c_str(), tr.property.c_str(), valueKindName(tr.kind), m_tlIndex + 1);
        float t = k.time;
        ImGui::SetNextItemWidth(90.0f);
        const bool tEdited = ImGui::DragFloat("time", &t, 0.01f, 0.0f, 3600.0f, "%.2f s");
        if (tEdited && t != k.time) m_tlIndex = tl->moveKey(m_tlTrack, m_tlIndex, t);
        field(tEdited, "key time");
        TimelineKey& kk = tr.keys[std::min(m_tlIndex, tr.keys.size() - 1)];
        ImGui::SameLine();
        ImGui::SetNextItemWidth(260.0f);
        bool ve = false;
        if (tr.kind == ValueKind::Scalar) ve = ImGui::DragFloat("##v", &kk.value.x, 0.01f);
        else if (tr.kind == ValueKind::Vec3) ve = ImGui::DragFloat3("##v", &kk.value.x, 0.05f);
        else if (tr.kind == ValueKind::Quat) ve = ImGui::DragFloat4("##v", &kk.value.x, 0.01f);
        else ve = ImGui::ColorEdit4("##v", &kk.value.x);
        field(ve, "key value");
        ui::itemTip("The key's value: a number, a vector (x y z), a rotation (x y z w) or a colour.");
        ImGui::SameLine();
        int ease = int(kk.ease);
        ImGui::SetNextItemWidth(110.0f);
        const char* eases[] = { "linear", "step", "smooth", "in", "out", "inout" };
        const bool ee = ImGui::Combo("ease", &ease, eases, 6);
        if (ee) kk.ease = Ease(ease);
        field(ee, "key ease");
        ui::itemTip("The curve from this key to the next one.");
        ImGui::SameLine();
        if (ImGui::Button("Delete key")) {
            tl->removeKey(m_tlTrack, m_tlIndex);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete key";
        }
        bool muted = tr.muted, additive = tr.additive;
        if (ImGui::Checkbox("muted", &muted)) {
            tr.muted = muted;
            m_tlDirty = true;
            timelineCommit("mute track");
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("additive", &additive)) {
            tr.additive = additive;
            m_tlDirty = true;
            timelineCommit("additive track");
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete track")) {
            tl->removeTrack(m_tlTrack);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete track";
        }
    } else if (m_tlSel == SelEvent && tl->eventAt(m_tlIndex)) {
        TimelineEvent& e = *tl->eventAt(m_tlIndex);
        char name[64], data[128];
        std::snprintf(name, sizeof(name), "%s", e.name.c_str());
        std::snprintf(data, sizeof(data), "%s", e.data.c_str());
        ImGui::SetNextItemWidth(140.0f);
        const bool ne = ImGui::InputText("event", name, sizeof(name));
        if (ne) e.name = name;
        field(ne, "event name");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160.0f);
        const bool de = ImGui::InputText("data", data, sizeof(data));
        if (de) e.data = data;
        field(de, "event data");
        ImGui::SameLine();
        float t = e.time;
        ImGui::SetNextItemWidth(90.0f);
        const bool te = ImGui::DragFloat("at", &t, 0.01f, 0.0f, 3600.0f, "%.2f s");
        if (te && t != e.time) m_tlIndex = tl->moveEvent(m_tlIndex, t);
        field(te, "event time");
        ImGui::SameLine();
        if (ImGui::Button("Delete event")) {
            tl->removeEvent(m_tlIndex);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete event";
        }
    } else if (m_tlSel == SelMarker && tl->markerAt(m_tlIndex)) {
        TimelineMarker& m = *tl->markerAt(m_tlIndex);
        char name[64];
        std::snprintf(name, sizeof(name), "%s", m.name.c_str());
        ImGui::SetNextItemWidth(140.0f);
        const bool ne = ImGui::InputText("marker", name, sizeof(name));
        if (ne) m.name = name;
        field(ne, "marker name");
        ImGui::SameLine();
        float t = m.time;
        ImGui::SetNextItemWidth(90.0f);
        const bool te = ImGui::DragFloat("at", &t, 0.01f, 0.0f, 3600.0f, "%.2f s");
        if (te && t != m.time) m_tlIndex = tl->moveMarker(m_tlIndex, t);
        field(te, "marker time");
        ImGui::SameLine();
        if (ImGui::Button("Go to")) {
            st->pause(m_tlId);
            st->seek(m_tlId, tl->markerAt(m_tlIndex)->time);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete marker")) {
            tl->removeMarker(m_tlIndex);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete marker";
        }
    } else if (m_tlSel == SelSpan && tl->spanAt(m_tlIndex)) {
        TimelineSpan& s = *tl->spanAt(m_tlIndex);
        ImGui::TextDisabled("span: %s is on from start to end (end < 0: to the end)", s.target.c_str());
        ImGui::SetNextItemWidth(90.0f);
        field(ImGui::DragFloat("start", &s.start, 0.01f, 0.0f, 3600.0f, "%.2f s"), "span start");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        field(ImGui::DragFloat("end", &s.end, 0.01f, -1.0f, 3600.0f, "%.2f s"), "span end");
        ImGui::SameLine();
        if (ImGui::Button("Delete span")) {
            tl->removeSpan(m_tlIndex);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete span";
        }
    } else if (m_tlSel == SelClip && tl->clipAt(m_tlIndex)) {
        TimelineClip& c = *tl->clipAt(m_tlIndex);
        ImGui::TextDisabled("clip: %s plays %s", c.target.c_str(), c.clip.c_str());
        ImGui::SetNextItemWidth(80.0f);
        field(ImGui::DragFloat("start", &c.start, 0.01f, 0.0f, 3600.0f, "%.2f s"), "clip start");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        field(ImGui::DragFloat("end", &c.end, 0.01f, -1.0f, 3600.0f, "%.2f s"), "clip end");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f);
        field(ImGui::DragFloat("speed", &c.speed, 0.01f, 0.05f, 10.0f), "clip speed");
        ImGui::SameLine();
        field(ImGui::Checkbox("loop", &c.loop), "clip loop");
        ImGui::SameLine();
        if (ImGui::Button("Delete clip")) {
            tl->removeClip(m_tlIndex);
            m_tlSel = SelNone;
            changed = true;
            m_tlLabel = "delete clip";
        }
    } else {
        ImGui::TextDisabled("Click a key, event, marker, span or clip. Drag to move (Alt: no frame snap). Double-click a track row: new key. Wheel zooms, middle drag scrolls, Delete removes.");
    }

    // Length and wrap, saving, rendering.
    ImGui::Separator();
    float dur = tl->duration();
    ImGui::SetNextItemWidth(90.0f);
    const bool de = ImGui::DragFloat("length", &dur, 0.05f, 0.1f, 3600.0f, "%.2f s");
    if (de) tl->setDuration(dur);
    field(de, "length");
    ui::itemTip("How long the timeline is. Left alone it ends where its last key, event, span or clip does.");
    ImGui::SameLine();
    int wrap = int(tl->wrap);
    const char* wraps[] = { "once", "loop", "pingpong" };
    ImGui::SetNextItemWidth(100.0f);
    const bool we = ImGui::Combo("wrap", &wrap, wraps, 3);
    if (we) tl->wrap = WrapMode(wrap);
    field(we, "wrap");
    ImGui::SameLine();
    if (ImGui::Button("Save timeline")) {
        m_tlEditedIds.insert(m_tlId);
        timelineSave(&m_tlMsg);
    }
    ui::itemTip("Writes the timeline as JSON: back to the file timeline.load read, else timelines/timeline<id>.json in the game's scripts folder.");
    ImGui::SameLine();
    if (ImGui::Button("Render to video")) timelineRender(&m_tlMsg);
    ui::itemTip("Writes a frame plan (one picture a frame at a fixed time step) and shows the command to run: the game then plays the timeline from 0 and the pictures are the video.");
    if (!m_tlMsg.empty()) ImGui::TextWrapped("%s", m_tlMsg.c_str());

    if (changed) {
        m_tlDirty = true;
        timelineCommit(m_tlLabel.c_str());
    } else if (m_tlDirty && m_tlDragKind == SelNone && !ImGui::IsAnyItemActive() && !(m_tlRecord && tl->playing())) {
        timelineCommit(m_tlLabel.c_str()); // a drag ended, or Record stopped
    }
    if (changed || m_tlDirty) st->seek(m_tlId, tl->time()); // the game sees what the edit did
    ImGui::End();
}

void EditorModule::timelineRender(std::string* message) {
    ScriptTimeline* st = scriptTimelines();
    Timeline* tl = st ? st->timeline(m_tlId) : nullptr;
    if (!tl) return;
    constexpr int kFps = 30;
    const int frames = std::max(1, int(std::ceil(tl->duration() * float(kFps))) + 1);
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::path("renders") / ("timeline" + std::to_string(m_tlId));
    std::filesystem::create_directories(dir, ec);
    std::string plan;
    const int first = 22; // KKE_EDITOR_TIMELINE starts the timeline after 20 editor frames; picture i is taken i frames later
    for (int i = 0; i < frames; ++i) {
        char line[160];
        std::snprintf(line, sizeof(line), "%d:%s/f%05d.png\n", first + i, dir.string().c_str(), i);
        plan += line;
    }
    const std::filesystem::path planFile = dir / "shots.txt";
    std::ofstream out(planFile, std::ios::binary);
    out << plan;
    out.close();
    if (!out) {
        if (message) *message = "Could not write " + planFile.string();
        return;
    }
    char cmd[640];
    std::snprintf(cmd, sizeof(cmd),
                  "KKE_EDITOR=1 KKE_EDITOR_TIMELINE=%d:0:play KKE_FIXED_DT=%d KKE_SHOTS=@%s KKE_QUIT_AT_FRAME=%d <the game>; then: ffmpeg -framerate %d -i %s/f%%05d.png -pix_fmt yuv420p timeline%d.mp4",
                  m_tlId, kFps, std::filesystem::absolute(planFile).string().c_str(), first + frames + 3, kFps, dir.string().c_str(), m_tlId);
    if (message) *message = std::string("Frame plan: ") + planFile.string() + " (" + std::to_string(frames) + " frames at " + std::to_string(kFps) + " fps). Run: " + cmd;
}

} // namespace kke
