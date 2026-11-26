// Sound and video preview and the table view (docs/EDITOR.md "Sounds and tables"): double-clicking a sound in the Files list
// plays it and opens a small player (Play, Stop, length); double-clicking a .webm video opens the video player (its pictures,
// Play/Pause, a time bar, its sound; kke/Video.h); double-clicking a .csv opens it as a table of cells you can edit, add rows
// and columns to, and save (kke/Csv.h).
#include "kke/Isolation.h"
#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/Csv.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/Video.h"
#include "kke/modules/AudioModule.h"

#include "kke/Gui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace kke {

namespace tb = ui::icons::tb;
namespace nf = ui::icons::nf;
namespace fs = std::filesystem;

struct MediaState {
    // sound
    std::string soundPath;
    uint32_t voice = 0;
    float speed = 1.0f; // the player's playback speed (0.05 to 10 by dragging, more or less by typing: the mixer keeps 0.05..16)
    bool soundOpen = false;
    // table
    std::string tablePath;
    csv::Table table;
    char separator = ',';
    bool tableOpen = false, tableDirty = false;
    std::string tableNote;
    int editRow = -1, editCol = -1;
    std::string editText;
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

bool EditorModule::previewSound(const std::string& path, std::string* error) {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    m.soundPath = path;
    m.soundOpen = true;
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
    d.spatial = false;
    d.pitch = m.speed;
    d.category = SoundCategory::Ui;
    m.voice = audio->mixer().play(d);
    return true;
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
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "can't read " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    MediaState& m = media();
    m.tablePath = path;
    m.separator = fs::path(path).extension() == ".tsv" ? '\t' : csv::detectSeparator(ss.str());
    m.table = csv::parse(ss.str(), m.separator);
    m.tableOpen = true;
    m.tableDirty = false;
    m.tableNote.clear();
    m.editRow = m.editCol = -1;
    return true;
}

void EditorModule::mediaWindows() {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    const float fs = gui::fontSize();
    if (m.soundOpen) {
        static const std::string title = ui::title(nf::SetiAudio, "Sound");
        gui::setNextWindowSize(glm::vec2(fs * 24.0f, fs * 6.0f), gui::Cond::Appearing);
        if (gui::begin(title.c_str(), &m.soundOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
            gui::textUnformatted(fs::path(m.soundPath).filename().string().c_str());
            const bool playing = audio && m.voice && audio->mixer().isPlaying(m.voice);
            if (audio && m.voice) gui::textDisabled("%.2f s%s", audio->mixer().voiceLength(m.voice), playing ? ", playing" : "");
            if (ui::button(tb::PlayerPlay, "Play##sound", "Play it from the start.")) previewSound(m.soundPath);
            gui::sameLine();
            if (ui::button(tb::PlayerStop, "Stop##sound", "Stop it.") && audio && m.voice) audio->mixer().stop(m.voice);
            gui::sameLine();
            ui::inlineLabel("Speed");
            gui::setNextItemWidth(fs * 6.0f);
            if (gui::dragFloat("##Speed##sound", &m.speed, 0.02f, 0.05f, 10.0f, "%.2fx")) {
                m.speed = std::clamp(m.speed, kMinPitch, kMaxPitch);
                if (playing) previewSound(m.soundPath); // the new speed from the start
            }
            gui::setItemTooltip("How fast it plays: 1 is as recorded. Drag from 0.05 to 10, or Ctrl+click to type any value up to 16.");
        }
        gui::end();
        if (!m.soundOpen && audio && m.voice) audio->mixer().stop(m.voice);
    }
    if (m.videoOpen) videoWindow();
    if (!m.tableOpen) return;
    static const std::string title = ui::title(tb::Table, "Table");
    gui::setNextWindowSize(glm::vec2(fs * 40.0f, fs * 24.0f), gui::Cond::Appearing);
    if (gui::begin((title + "###table").c_str(), &m.tableOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
        gui::textUnformatted(fs::path(m.tablePath).filename().string().c_str());
        gui::sameLine();
        gui::textDisabled("%zu rows, %zu columns%s", m.table.size(), csv::columns(m.table), m.tableDirty ? ", not saved" : "");
        const size_t cols = std::max<size_t>(csv::columns(m.table), 1);
        if (ui::button(tb::DeviceFloppy, "Save##table", "Write the table back to the file.")) {
            kke::isolation::ofstream out(m.tablePath, std::ios::binary | std::ios::trunc);
            out << csv::write(m.table, m.separator);
            m.tableDirty = !out.good();
            m.tableNote = out.good() ? "Saved " + m.tablePath : "Not saved: can't write " + m.tablePath;
            log::get(name())->info("{}", m.tableNote);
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
                        std::string& cell = m.table[size_t(r)].size() > c ? m.table[size_t(r)][c] : m.table[size_t(r)].emplace_back();
                        char buf[512];
                        std::snprintf(buf, sizeof buf, "%s", cell.c_str());
                        gui::pushId(r * 4096 + int(c));
                        gui::setNextItemWidth(-FLT_MIN);
                        if (r == 0) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Orange));
                        if (gui::inputText("##c", buf, sizeof buf)) {
                            cell = buf;
                            m.tableDirty = true;
                        }
                        if (r == 0) gui::popStyleColor();
                        gui::popId();
                    }
                }
            gui::endTable();
        }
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

} // namespace kke
