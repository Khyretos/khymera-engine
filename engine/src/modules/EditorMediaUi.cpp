// Sound and video preview and the table view (docs/EDITOR.md "Sounds and tables"): double-clicking a sound in the Files list
// plays it, and the Inspector shows its player (Play/Pause, Stop, Loop, a time bar, speed: soundPlayer); double-clicking a .webm video opens the video player (its pictures,
// Play/Pause, a time bar, its sound; khy/Video.h); double-clicking a .csv opens it as a table of cells you can edit, add rows
// and columns to, and save (khy/Csv.h).
//
// The sound player learned from (ideas only, no code copied): Unity's AudioClip preview in the Inspector
// (https://docs.unity3d.com/Manual/class-AudioClip.html) and Godot's AudioStream player in the Inspector
// (https://docs.godotengine.org/en/stable/classes/class_audiostream.html): play, pause and a time bar beside the file's facts.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/Csv.h"
#include "khy/EditorIcons.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Video.h"
#include "khy/modules/AudioModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

struct MediaState {
    // sound
    std::string soundPath;
    uint32_t voice = 0;
    float speed = 1.0f; // the player's playback speed (0.05 to 10 by dragging, more or less by typing: the mixer keeps 0.05..16)
    double pausedAt = -1.0;  // seconds into the sound while paused; -1 when not paused
    double length = 0.0;     // the sound's length in seconds (known once it has played)
    bool loop = false;
    // table
    std::string tablePath;
    csv::Table table;
    char separator = ',';
    bool tableOpen = false, tableDirty = false;
    std::string tableNote;
    bool tableFocused = false; // it has the keyboard: Ctrl+S is for it
    bool tableAsk = false;     // the "unsaved cells" question is up; tableNext is what to open after it ("" = just close)
    std::string tableNext;
    // video
    std::string videoPath, videoError;
    std::unique_ptr<video::Player> player;
    video::Frame frame;          // the picture showing
    bool frameNew = false;       // not on the GPU yet
    gui::TextureId videoTexture = 0;
    bool videoOpen = false, videoPlaying = false, videoLoop = false;
    double videoAt = 0.0;        // seconds into the video
    double playedFrom = 0.0, playedAt = 0.0; // gui::time() when Play was pressed, and videoAt then
    SoundHandle videoSound;      // its sound track, mono (decoded once)
    uint32_t videoVoice = 0;
};

MediaState& EditorModule::media() const {
    if (!m_media) m_media = std::make_shared<MediaState>();
    return *m_media;
}

bool EditorModule::previewSound(const std::string& path, std::string* error) { return playSoundFrom(path, 0.0, error); }

// Plays `path` from `seconds` in (the Inspector's player: Play, a seek on the time bar, the end of a pause).
bool EditorModule::playSoundFrom(const std::string& path, double seconds, std::string* error) {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    if (m.soundPath != path) m.length = 0.0;
    m.soundPath = path;
    m.pausedAt = -1.0;
    if (!audio) {
        if (error) *error = "this game has no audio module";
        return false;
    }
    if (m.voice) audio->mixer().stop(m.voice);
    VoiceDesc d;
    d.sound = audio->cachedSound(path);
    if (!d.sound) {
        if (error) *error = "can't decode " + path;
        m.voice = 0;
        return false;
    }
    m.length = double(d.sound->seconds());
    d.spatial = false;
    d.pitch = m.speed;
    d.loop = m.loop;
    d.startSeconds = float(std::clamp(seconds, 0.0, std::max(0.0, m.length - 0.001)));
    d.category = SoundCategory::Ui;
    m.voice = audio->mixer().play(d);
    return true;
}

// The Inspector's sound player (E5, Kees's b68 review): Play or Pause, Stop, Loop, a time bar to see and move where it
// is, and the speed; no window of its own. Like Unity's AudioClip preview and Godot's AudioStream player in the Inspector.
void EditorModule::soundPlayer(const std::string& path) {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    const float fs = gui::fontSize();
    const bool mine = m.soundPath == path;
    const bool playing = mine && audio && m.voice && audio->mixer().isPlaying(m.voice);
    const bool paused = mine && m.pausedAt >= 0.0;
    double at = playing ? audio->mixer().voiceSeconds(m.voice) : paused ? m.pausedAt : 0.0;
    double length = mine ? m.length : 0.0;
    if (length <= 0.0 && audio) // not played yet: its length from the decoded sound (decoded once, kept in the cache)
        if (SoundHandle s = audio->cachedSound(path)) length = double(s->seconds());
    if (playing) {
        if (ui::button(tb::PlayerPause, "Pause##soundInspect", "Stops it where it is; Play goes on from there.")) {
            m.pausedAt = at;
            audio->mixer().stop(m.voice);
            m.voice = 0;
        }
    } else if (ui::button(tb::PlayerPlay, "Play##soundInspect", paused ? "Goes on from where it was paused." : "Plays it from the start, here in the editor.")) {
        std::string why;
        if (!playSoundFrom(path, paused ? m.pausedAt : 0.0, &why)) {
            m_status = "Can't play it: " + why;
            m_statusUntil = float(gui::time()) + 6.0f;
        }
    }
    gui::sameLine();
    gui::beginDisabled(!playing && !paused);
    if (ui::button(tb::PlayerStop, "Stop##soundInspect", "Stops it and goes back to the start.")) {
        if (audio && m.voice) audio->mixer().stop(m.voice);
        m.voice = 0;
        m.pausedAt = -1.0;
        at = 0.0;
    }
    gui::endDisabled();
    gui::sameLine();
    if (ui::toggle(tb::Repeat, "Loop##soundInspect", &m.loop, "Loop", "Plays it again and again until Stop; how a music loop or an ambience sounds.") && playing)
        playSoundFrom(path, at);
    // The time bar: where it is, minutes:seconds; drag or click to move there.
    float pos = float(at);
    char label[64];
    std::snprintf(label, sizeof label, "%d:%05.2f / %d:%05.2f", int(at) / 60, std::fmod(at, 60.0), int(length) / 60, std::fmod(length, 60.0));
    gui::setNextItemWidth(-FLT_MIN);
    if (gui::sliderFloat("##soundTime", &pos, 0.0f, float(std::max(length, 0.001)), label)) {
        if (playing) playSoundFrom(path, double(pos));
        else {
            m.soundPath = path;
            m.pausedAt = double(pos);
        }
    }
    gui::setItemTooltip("Where it is (minutes:seconds) and how long it is. Click or drag to move there.");
    ui::inlineLabel("Speed");
    gui::setNextItemWidth(fs * 6.0f);
    if (gui::dragFloat("##Speed##soundInspect", &m.speed, 0.02f, 0.05f, 10.0f, "%.2fx")) {
        m.speed = std::clamp(m.speed, kMinPitch, kMaxPitch);
        if (playing) playSoundFrom(path, at); // the new speed from where it is
    }
    gui::setItemTooltip("How fast it plays: 1 is as recorded (a higher speed sounds higher). Drag from 0.05 to 10, or Ctrl+click to type any value up to 16.");
    gui::sameLine();
    if (ui::button(tb::Refresh, "1x##soundInspect", "Back to the speed it was recorded at.")) {
        m.speed = 1.0f;
        if (playing) playSoundFrom(path, at);
    }
}

bool EditorModule::previewVideo(const std::string& path, std::string* error) {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    if (audio && m.videoVoice) audio->mixer().stop(m.videoVoice);
    m.videoVoice = 0;
    m.videoPath = path;
    m.videoOpen = true;
    m.videoPlaying = false;
    m.videoAt = 0.0;
    m.videoTexture = 0;
    m.videoSound.reset();
    m.frame = {};
    m.videoError.clear();
    m.player = video::Player::open(path, &m.videoError);
    if (!m.player) {
        if (error) *error = m.videoError;
        return false;
    }
    m.frameNew = m.player->next(m.frame); // the first picture shows at once
    if (m.player->info().hasSound) {
        const std::vector<float> pcm = m.player->sound();
        auto buffer = std::make_shared<SoundBuffer>();
        const size_t ch = size_t(std::max(1, m.player->info().soundChannels));
        buffer->samples.resize(pcm.size() / ch);
        for (size_t i = 0; i < buffer->samples.size(); ++i) {
            float sum = 0.0f;
            for (size_t c = 0; c < ch; ++c) sum += pcm[i * ch + c];
            buffer->samples[i] = sum / float(ch);
        }
        buffer->sampleRate = 48000;
        buffer->name = path;
        m.videoSound = buffer;
    }
    return true;
}

bool EditorModule::openTable(const std::string& path, std::string* error) {
    MediaState& m = media();
    if (m.tableOpen && m.tableDirty) { // its cells aren't saved: the same file just comes forward, another one asks first
        if (m.tablePath != path) {
            m.tableAsk = true;
            m.tableNext = path;
        }
        return true;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "can't read " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    m.tablePath = path;
    m.separator = fs::path(path).extension() == ".tsv" ? '\t' : csv::detectSeparator(ss.str());
    m.table = csv::parse(ss.str(), m.separator);
    m.tableOpen = true;
    m.tableDirty = false;
    m.tableNote.clear();
    return true;
}

bool EditorModule::tableDirty() const { return m_media && m_media->tableOpen && m_media->tableDirty; }

bool EditorModule::saveTable(std::string* message) {
    MediaState& m = media();
    khy::isolation::ofstream out(m.tablePath, std::ios::binary | std::ios::trunc);
    out << csv::write(m.table, m.separator);
    out.close();
    m.tableDirty = !out.good();
    m.tableNote = out.good() ? "Saved " + m.tablePath : "Not saved: can't write " + m.tablePath;
    log::get(name())->info("{}", m.tableNote);
    if (message) *message = m.tableNote;
    return !m.tableDirty;
}

void EditorModule::tableMoved(const fs::path& from, const fs::path& to) {
    if (m_media && !m_media->tablePath.empty()) m_media->tablePath = editor::movedPath(m_media->tablePath, from, to);
}

bool EditorModule::saveFront() {
    if (m_media && m_media->tableOpen && m_media->tableFocused) return saveTable();
    if (m_tab == Tab::Graph) return saveGraph();
    if (m_tab == Tab::Ui) return saveUi();
    if (m_tab == Tab::Code) return saveCode();
    return save();
}

void EditorModule::mediaWindows() {
    MediaState& m = media();
    const float unit = gui::fontSize();
    if (m.videoOpen) videoWindow();
    if (!m.tableOpen) {
        m.tableFocused = false;
        return;
    }
    static const std::string title = ui::title(tb::Table, "Table");
    gui::setNextWindowSize(glm::vec2(unit * 40.0f, unit * 24.0f), gui::Cond::Appearing);
    if (gui::begin((title + "###table").c_str(), &m.tableOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
        gui::textUnformatted(fs::path(m.tablePath).filename().string().c_str());
        gui::sameLine();
        gui::textDisabled("%zu rows, %zu columns%s", m.table.size(), csv::columns(m.table), m.tableDirty ? ", not saved" : "");
        const size_t cols = std::max<size_t>(csv::columns(m.table), 1);
        if (ui::button(tb::DeviceFloppy, "Save##table", "Write the table back to the file.")) {
            saveTable();
        }
        gui::sameLine();
        if (ui::button(tb::Plus, "Row##table", "Add an empty row at the end.")) {
            m.table.emplace_back(cols);
            m.tableDirty = true;
        }
        gui::sameLine();
        if (ui::button(tb::Plus, "Column##table", "Add an empty column at the end.")) {
            for (auto& r : m.table) r.resize(cols + 1);
            if (m.table.empty()) m.table.emplace_back(cols + 1);
            m.tableDirty = true;
        }
        if (!m.tableNote.empty()) gui::textDisabled("%s", m.tableNote.c_str());
        if (gui::beginTable("##cells", int(cols), gui::TableFlags::Borders | gui::TableFlags::RowBg | gui::TableFlags::ScrollX | gui::TableFlags::ScrollY | gui::TableFlags::Resizable)) {
            gui::ListClipper clip;
            clip.begin(int(m.table.size()));
            while (clip.step())
                for (int r = clip.displayStart; r < clip.displayEnd; ++r) {
                    gui::tableNextRow();
                    for (size_t c = 0; c < cols; ++c) {
                        gui::tableSetColumnIndex(int(c));
                        std::string text = csv::cell(m.table, size_t(r), c);
                        gui::pushId(r * 4096 + int(c));
                        gui::setNextItemWidth(-FLT_MIN);
                        if (r == 0) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Orange));
                        if (gui::inputText("##c", text)) {
                            csv::setCell(m.table, size_t(r), c, std::move(text));
                            m.tableDirty = true;
                        }
                        if (r == 0) gui::popStyleColor();
                        gui::popId();
                    }
                }
            gui::endTable();
        }
    }
    m.tableFocused = gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    if (!m.tableOpen && m.tableDirty) { // the window's X: ask first
        m.tableOpen = true;
        m.tableAsk = true;
        m.tableNext.clear();
    }
    static const char* const kAsk = "Unsaved cells##table";
    if (std::exchange(m.tableAsk, false)) gui::openPopup(kAsk);
    if (gui::beginPopupModal(kAsk, nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        gui::textUnformatted((fs::path(m.tablePath).filename().string() + " has cells that are not saved.").c_str());
        bool go = false;
        if (ui::button(tb::DeviceFloppy, "Save", "Write the table to its file, then go on.")) {
            go = saveTable();
            if (!go) gui::closeCurrentPopup(); // the window says why
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Don't Save", "Throw the changed cells away.")) go = true;
        gui::sameLine();
        if (ui::button(tb::X, "Keep Editing", "Leave the table open.")) gui::closeCurrentPopup();
        if (go) {
            gui::closeCurrentPopup();
            m.tableDirty = m.tableOpen = false;
            if (const std::string next = std::exchange(m.tableNext, {}); !next.empty())
                if (std::string why; !openTable(next, &why)) log::get(name())->warn("table: {}", why);
        }
        gui::endPopup();
    }
    gui::end();
}

void EditorModule::videoWindow() {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    const float fs = gui::fontSize();
    auto stopSound = [&] {
        if (audio && m.videoVoice) audio->mixer().stop(m.videoVoice);
        m.videoVoice = 0;
    };
    auto startSound = [&] {
        stopSound();
        if (!audio || !m.videoSound) return;
        VoiceDesc d;
        d.sound = m.videoSound;
        d.spatial = false;
        d.category = SoundCategory::Ui;
        d.startSeconds = float(m.videoAt);
        m.videoVoice = audio->mixer().play(d);
    };
    // Goes to `seconds`: the picture showing then, the sound from there when playing.
    auto seekTo = [&](double seconds) {
        if (!m.player) return;
        m.videoAt = std::clamp(seconds, 0.0, std::max(0.0, m.player->info().seconds));
        m.player->seek(m.videoAt);
        m.frameNew = m.player->next(m.frame);
        m.playedFrom = gui::time();
        m.playedAt = m.videoAt;
        if (m.videoPlaying) startSound();
    };
    // Playing: the pictures follow the clock (a slow decode skips none; it falls behind and catches up).
    if (m.player && m.videoPlaying) {
        m.videoAt = m.playedAt + (gui::time() - m.playedFrom);
        const double frameTime = m.player->info().fps > 0.0 ? 1.0 / m.player->info().fps : 1.0 / 30.0;
        for (int i = 0; i < 4 && m.frame.seconds + frameTime <= m.videoAt; ++i) {
            if (!m.player->next(m.frame)) {
                if (m.videoLoop) {
                    m.videoPlaying = true;
                    seekTo(0.0);
                } else {
                    m.videoPlaying = false;
                    m.videoAt = m.player->info().seconds;
                    stopSound();
                }
                break;
            }
            m.frameNew = true;
        }
    }
    if (m.frameNew && !m.frame.rgba.empty()) {
        m.videoTexture = gui::imagePixels("editor-video", m.frame.rgba.data(), m.frame.width, m.frame.height);
        m.frameNew = false;
    }

    static const std::string title = ui::title(tb::Movie, "Video");
    gui::setNextWindowSize(glm::vec2(fs * 34.0f, fs * 26.0f), gui::Cond::Appearing);
    if (gui::begin((title + "###video").c_str(), &m.videoOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
        gui::textUnformatted(fs::path(m.videoPath).filename().string().c_str());
        if (!m.player) {
            gui::pushTextWrapPos(0.0f);
            ui::message(ui::Colour::Warn, ("It can't play: " + m.videoError +
                                           ". Select it in the Project panel and press Encode to AV1 in the Inspector for a copy the game plays.").c_str());
            gui::popTextWrapPos();
        } else {
            const video::Info& in = m.player->info();
            gui::textDisabled("%d x %d pixels, %.1f frames a second, %.2f s, AV1%s%s", in.width, in.height, in.fps, in.seconds,
                              in.bitDepth > 8 ? (" " + std::to_string(in.bitDepth) + "-bit").c_str() : "",
                              in.hasSound ? ", with sound" : ", no sound");
            // The picture, as big as the window allows, keeping its shape.
            const glm::vec2 avail = gui::contentRegionAvail() - glm::vec2(0.0f, fs * 3.2f);
            const float aspect = in.height > 0 ? float(in.width) / float(in.height) : 16.0f / 9.0f;
            glm::vec2 size(std::max(avail.x, fs * 4.0f), std::max(avail.x, fs * 4.0f) / aspect);
            if (size.y > avail.y && avail.y > fs * 3.0f) size = glm::vec2(avail.y * aspect, avail.y);
            if (m.videoTexture) gui::image(m.videoTexture, size);
            else gui::dummy(size);
            ui::explain("Picture", "The video's picture at the time on the bar below, decoded here by the engine as a game plays it.");
            if (ui::button(m.videoPlaying ? tb::PlayerPause : tb::PlayerPlay, m.videoPlaying ? "Pause##video" : "Play##video",
                           m.videoPlaying ? "Stop where it is." : "Play it from the time on the bar (from the start once it has ended).")) {
                if (m.videoPlaying) {
                    m.videoPlaying = false;
                    stopSound();
                } else {
                    m.videoPlaying = true;
                    seekTo(m.videoAt >= in.seconds - 1e-3 ? 0.0 : m.videoAt);
                }
            }
            gui::sameLine();
            if (ui::button(tb::PlayerStop, "Stop##video", "Stop and go back to the start.")) {
                m.videoPlaying = false;
                stopSound();
                seekTo(0.0);
            }
            gui::sameLine();
            gui::checkbox("Loop##video", &m.videoLoop);
            gui::setItemTooltip("Start again at the end.");
            float at = float(m.videoAt);
            gui::setNextItemWidth(-FLT_MIN);
            if (gui::sliderFloat("##time##video", &at, 0.0f, float(std::max(in.seconds, 0.01)), "%.2f s")) seekTo(double(at));
            gui::setItemTooltip("Where in the video it is. Drag to go to any time.");
        }
    }
    gui::end();
    if (!m.videoOpen) {
        stopSound();
        m.player.reset();
        m.videoSound.reset();
        m.videoTexture = 0;
    }
}

} // namespace khy
