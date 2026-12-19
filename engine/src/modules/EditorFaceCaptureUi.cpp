// The editor's Face capture panel (G893, docs/FACIAL_ANIMATION.md "Face capture"): a face capture take moved onto a
// character's blend shapes through a table edited here, previewed on the character, saved as a clip it plays.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/FaceCapture.h"
#include "khy/Gui.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/Morph.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/ModelModule.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct EditorModule::FaceCaptureState {
    ModelModule::InstanceId character = 0; // the picked character (an instance with blend shapes)
    std::vector<std::string> morphs;        // its model's morph names
    std::string takeFile = "anim/take.face.csv"; // inside the game's folder
    std::string clipName = "face_take";
    FaceTake take;
    bool loaded = false;
    FaceRetarget table;
    std::string tableFile; // where the table was read from or saved to
    bool playing = false;
    float time = 0.0f;
    bool previewing = false; // the character's weights are the preview's (given back when it stops)
    std::string note;
    // A slider being dragged: the table before it (one undo step).
    bool dragging = false;
    FaceRetarget dragBefore;
};

namespace {

std::filesystem::path gameFolderPath() { return khy::currentProjectFolder(); }

bool readText(const std::filesystem::path& p, std::string& out) {
    isolation::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool writeText(const std::filesystem::path& p, const std::string& text) {
    // Through the isolation guard (khy/Isolation.h): a table or clip lands in the project, never elsewhere.
    std::error_code ec;
    isolation::makeFolders(p.parent_path(), ec);
    isolation::ofstream out(p, std::ios::binary);
    if (!out) return false;
    out << text;
    return bool(out);
}

// The first row of `table` taking from `shape`, or -1.
int rowOf(const FaceRetarget& table, const char* shape) {
    for (size_t i = 0; i < table.rows.size(); ++i)
        if (table.rows[i].from == shape) return int(i);
    return -1;
}

} // namespace

EditorModule::FaceCaptureState& EditorModule::faceCapture() const {
    if (!m_faceCapture) m_faceCapture = std::make_shared<FaceCaptureState>();
    return *m_faceCapture;
}

void EditorModule::faceCapturePanel() {
    FaceCaptureState& c = faceCapture();
    auto* models = m_app->getModule<ModelModule>();
    // Closed (or no models): the character gets its own weights back.
    if (!m_showFaceCapture || !models) {
        if (c.previewing && models) models->setMorphWeights(c.character, {});
        c.previewing = false;
        return;
    }
    const std::string title = std::string(ui::utf8(tb::MoodSmile).s) + "  Face capture" + kFaceCapture;
    if (!gui::begin(title.c_str(), &m_showFaceCapture)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    // The characters that have blend shapes.
    std::vector<ModelModule::InstanceId> faces;
    std::vector<std::string> labels;
    for (const ModelModule::InstanceId id : models->instanceIds()) {
        const ModelData* d = models->model(models->instanceModel(id));
        if (!d || morphNames(*d).empty()) continue;
        faces.push_back(id);
        labels.push_back(std::filesystem::path(d->sourcePath).filename().string() + " #" + std::to_string(id));
    }
    if (faces.empty()) {
        gui::textDisabled("No character in the scene has blend shapes (morph targets): a face take has nothing to move.");
        gui::end();
        return;
    }
    if (std::find(faces.begin(), faces.end(), c.character) == faces.end()) {
        c.character = faces.front();
        c.morphs.clear();
    }
    const ModelData* model = models->model(models->instanceModel(c.character));
    if (c.morphs.empty() && model) {
        c.morphs = morphNames(*model);
        c.table = guessFaceRetarget(c.morphs);
    }
    const size_t picked = size_t(std::find(faces.begin(), faces.end(), c.character) - faces.begin());
    ui::fieldLabel("Character");
    gui::setNextItemWidth(-fs * 7.5f);
    if (gui::beginCombo("##face character", labels[picked].c_str())) {
        for (size_t i = 0; i < faces.size(); ++i)
            if (gui::selectable(labels[i].c_str(), i == picked) && faces[i] != c.character) {
                if (c.previewing) models->setMorphWeights(c.character, {});
                c.previewing = false;
                c.character = faces[i];
                c.morphs.clear(); // guessed again next frame
            }
        gui::endCombo();
    }
    ui::explain("Character", "The character whose blend shapes the take moves. Its table is guessed from its morph names (OpenXR, ARKit, VRoid, "
                "VRM) until you open or change one.");

    // The take.
    ui::fieldLabel("Take");
    gui::setNextItemWidth(-fs * 7.5f);
    gui::inputText("##face take", c.takeFile);
    ui::explain("Take", "A *.face.csv inside the game's folder, written by tools/face/capture_face.py (MediaPipe from a webcam or video, or "
                "Google GNM from a video): the 68 OpenXR face shapes, or ARKit names, one line per frame.");
    if (ui::button(tb::FolderOpen, "Open##face take", "Reads the take file.")) {
        std::string text, error;
        if (!readText(gameFolderPath() / c.takeFile, text)) c.note = "Can't read " + c.takeFile;
        else if (!readFaceTake(text, c.take, &error)) c.note = c.takeFile + ": " + error;
        else {
            holdUnconfidentFaceRegions(c.take);
            c.loaded = true;
            c.time = 0.0f;
            c.clipName = std::filesystem::path(c.takeFile).stem().stem().string();
            c.note = "Opened " + c.takeFile + ": " + std::to_string(c.take.frames.size()) + " frames";
        }
    }
    gui::sameLine();
    if (ui::button(tb::FolderOpen, "Open table##face", "Reads <take>.face-retarget.json beside the take, if there is one.")) {
        const std::filesystem::path p = (gameFolderPath() / c.takeFile).parent_path() / (std::filesystem::path(c.takeFile).stem().stem().string() + ".face-retarget.json");
        std::string text, error;
        FaceRetarget t;
        if (!readText(p, text)) c.note = "No table at " + p.filename().string();
        else if (!readFaceRetarget(text, t, &error)) c.note = error;
        else {
            const FaceRetarget before = c.table;
            c.table = t;
            c.tableFile = p.string();
            auto s = m_faceCapture;
            m_undo.push({ "Face table: open", [s, before] { s->table = before; }, [s, t] { s->table = t; } });
            c.note = "Opened " + p.filename().string();
        }
    }
    if (c.loaded) {
        gui::textDisabled("%zu frames at %.0f fps (%.1f s), from %s", c.take.frames.size(), double(c.take.rate), double(c.take.duration()),
                          c.take.source.empty() ? "an unnamed tool" : c.take.source.c_str());
        gui::checkbox("Play on the character", &c.playing);
        gui::sameLine();
        gui::setNextItemWidth(-fs * 7.5f);
        gui::sliderFloat("##face time", &c.time, 0.0f, std::max(c.take.duration(), 0.0f), "%.2f s");
        if (c.playing) {
            c.time += float(gui::deltaTime());
            if (c.time > c.take.duration()) c.time = 0.0f;
        }
    }

    // The table's switches, one undo step each.
    gui::separatorText("How the take moves this character");
    auto pushTable = [&](const char* what, const FaceRetarget& before) {
        auto s = m_faceCapture;
        const FaceRetarget after = c.table;
        m_undo.push({ what, [s, before] { s->table = before; }, [s, after] { s->table = after; } });
    };
    if (ui::button(tb::Wand, "Guess again##face", "Fills the table from the character's morph names again (your changes are one undo away).")) {
        const FaceRetarget before = c.table;
        c.table = guessFaceRetarget(c.morphs);
        pushTable("Face table: guess", before);
    }
    gui::sameLine();
    bool mirror = c.table.mirror;
    if (gui::checkbox("Mirror left and right", &mirror)) {
        const FaceRetarget before = c.table;
        c.table.mirror = mirror;
        pushTable("Face table: mirror", before);
    }
    ui::explain("Mirror left and right", "For a take that came out as a mirror image (the left eye closing the right one's).");
    {
        const FaceRetarget before = c.table;
        gui::setNextItemWidth(-fs * 7.5f);
        const bool edited = gui::sliderFloat("Smoothing", &c.table.smoothing, 0.0f, 0.3f, "%.2f s");
        if (gui::isItemActivated() && !c.dragging) {
            c.dragging = true;
            c.dragBefore = before;
        }
        if (gui::isItemDeactivatedAfterEdit() || (edited && !c.dragging)) {
            pushTable("Face table: smoothing", c.dragging ? c.dragBefore : before);
            c.dragging = false;
        }
        ui::explain("Smoothing", "Seconds: capture jitters, and this evens it out in the saved clip (forwards and back, so nothing lags). 0: as captured.");
    }

    // The 68 rows: the shape, its weight in the take now, the character's morph it moves and how much.
    std::array<float, kFaceShapes> now{};
    if (c.loaded && !c.take.frames.empty())
        now = c.take.frames[std::min(c.take.frames.size() - 1, size_t(std::lround(c.time * c.take.rate)))];
    const std::vector<std::string> unmapped = faceShapesUnmapped(c.table);
    gui::textDisabled("%zu of 68 shapes move this character.", kFaceShapes - unmapped.size());
    if (gui::beginTable("##face rows", 4, gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::SizingStretchProp, gui::Vec2(0.0f, fs * 18.0f))) {
        for (size_t s = 0; s < kFaceShapes; ++s) {
            const char* shape = faceShapeNames()[s];
            const int r = rowOf(c.table, shape);
            gui::pushId(int(s));
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::textUnformatted(shape);
            gui::tableNextColumn();
            gui::progressBar(now[s], gui::Vec2(fs * 5.0f, 0.0f), "");
            gui::tableNextColumn();
            gui::setNextItemWidth(-1.0f);
            const char* preview = r >= 0 ? c.table.rows[size_t(r)].to.c_str() : "(none)";
            if (gui::beginCombo("##to", preview)) {
                if (gui::selectable("(none)", r < 0) && r >= 0) {
                    const FaceRetarget before = c.table;
                    c.table.rows.erase(c.table.rows.begin() + r);
                    pushTable("Face table: row", before);
                }
                for (const std::string& m : c.morphs)
                    if (gui::selectable(m.c_str(), r >= 0 && c.table.rows[size_t(r)].to == m) && (r < 0 || c.table.rows[size_t(r)].to != m)) {
                        const FaceRetarget before = c.table;
                        if (r >= 0) c.table.rows[size_t(r)].to = m;
                        else c.table.rows.push_back({ shape, m, 1.0f });
                        pushTable("Face table: row", before);
                    }
                gui::endCombo();
            }
            gui::tableNextColumn();
            if (r >= 0) {
                const FaceRetarget before = c.table;
                gui::setNextItemWidth(-1.0f);
                const bool edited = gui::sliderFloat("##scale", &c.table.rows[size_t(r)].scale, 0.0f, 2.0f, "x%.2f");
                if (gui::isItemActivated() && !c.dragging) {
                    c.dragging = true;
                    c.dragBefore = before;
                }
                if (gui::isItemDeactivatedAfterEdit() || (edited && !c.dragging)) {
                    pushTable("Face table: scale", c.dragging ? c.dragBefore : before);
                    c.dragging = false;
                }
            }
            gui::popId();
        }
        gui::endTable();
    }

    // The preview: the take's weights at this time on the character (smoothing only shows in the saved clip).
    if (c.loaded) {
        const std::vector<std::string> targets = faceRetargetMorphs(c.table);
        const std::vector<float> w = retargetFaceFrame(now, c.table, targets);
        std::map<std::string, float> byName;
        for (size_t i = 0; i < targets.size(); ++i) byName[targets[i]] = w[i];
        models->setMorphWeights(c.character, byName);
        c.previewing = true;
    }

    // Saving: the table beside the take, and the clip (added to the model so it plays now, and written as a face clip).
    gui::separatorText("Save");
    ui::fieldLabel("Clip name");
    gui::setNextItemWidth(-fs * 7.5f);
    gui::inputText("##face clip name", c.clipName);
    if (ui::button(tb::DeviceFloppy, "Save table##face", "Writes <take>.face-retarget.json beside the take (models.faceClip reads it).")) {
        const std::filesystem::path p = (gameFolderPath() / c.takeFile).parent_path() / (std::filesystem::path(c.takeFile).stem().stem().string() + ".face-retarget.json");
        c.note = writeText(p, writeFaceRetarget(c.table)) ? "Saved " + p.filename().string() : "Can't write " + p.string();
        c.tableFile = p.string();
    }
    gui::sameLine();
    if (c.loaded && model && ui::button(tb::DeviceFloppy, "Save clip##face", "Bakes the take onto this character: anim/<clip name>.face.csv in the game's folder, "
                                                                           "and the clip added to the model (it plays at once, by name).")) {
        ModelAnimation clip = faceClip(c.take, c.table, *model, c.clipName);
        const std::filesystem::path p = gameFolderPath() / "anim" / (c.clipName + ".face.csv");
        const bool ok = writeText(p, writeFaceClip(clip));
        std::vector<ModelAnimation> one;
        one.push_back(std::move(clip));
        const int index = models->addAnimations(models->instanceModel(c.character), std::move(one));
        c.note = (ok ? "Saved anim/" + c.clipName + ".face.csv" : "Can't write " + p.string()) + ", clip " + std::to_string(index + 1) +
                 " of the model (models.faceClip(model, \"anim/" + c.clipName + ".face.csv\") adds it in the game)";
        log::get(name())->info("face capture: {}", c.note);
    }
    if (!unmapped.empty()) {
        std::string list;
        for (const std::string& u : unmapped) list += (list.empty() ? "" : ", ") + u;
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Not shown on this character: %s", list.c_str());
        gui::popTextWrapPos();
    }
    if (!c.note.empty()) gui::textDisabled("%s", c.note.c_str());
    gui::end();
}

} // namespace khy
