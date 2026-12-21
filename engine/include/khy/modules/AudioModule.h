#pragma once
// Credit: see khy/SteamAudioSpatializer.h.

#include "khy/AudioBackend.h"
#include "khy/InputEvent.h"
#include "khy/AudioMixer.h"
#include "khy/BackgroundJobs.h"
#include "khy/Capabilities.h"
#include "khy/EngineSettings.h"
#include "khy/ImpactSynth.h"
#include "khy/Module.h"
#include "khy/RoomAcoustics.h"
#include "khy/ReverbZones.h"
#include "khy/SoundLibrary.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace khy {

// The audio engine as a module (docs/ACTION_PLAN.md 2.2, docs/AUDIO.md).
//
// - Output: miniaudio (public domain / MIT-0) opens the platform's device
//   and pulls blocks from khy::AudioMixer on its own thread. No device (CI,
//   servers, a VM with no sound card): the module keeps running "silent",
//   still mixing on the game thread, so the sound visualizer and every
//   test behave the same with or without speakers.
// - Physics: every Jolt contact of the frame (RigidBodyModule::
//   frameContacts) above a speed threshold becomes an impact of both
//   materials, synthesized (khy::ImpactSynth), with a per-pair cooldown
//   and a per-frame cap so a collapsing pile can't flood the mixer.
//   FEMFX objects hitting each other or the floor
//   (PhysicsModule::frameImpacts) sound the same way. FEMFX breaks
//   (PhysicsModule::frameBreaks) play as a crack of the
//   object's material (Material::audioMaterial, or guessed).
// - Occlusion: one ray per playing sound from the listener, re-cast every
//   0.1 s; a wall in between lets through its material's `transmission`
//   and muffles the highs. Replaceable: set occlusionQuery.
// - Room: a few dozen rays around the listener every 0.25 s
//   (khy::probeRoom) set the reverb: a stone hall rings, a padded room
//   is dry, a field has none. An occluded sound that has a way around the
//   wall (an opening the probe found) is heard from the opening.
// - Footsteps (playFootstep, fed by khy::CharacterFootsteps), UI earcons
//   (playEarcon, fed by UiModule) and navigation pings (ping(), bound to
//   an action): docs/AUDIO.md "Accessibility".
// - Sounds are recordings (task 145, docs/AUDIO.md "Sound library"): each
//   impact, footstep, break, menu sound and ambience is an event of the
//   sound library (khy::SoundLibrary: assets/sounds/sound_events.yaml and
//   the packs next to it, local only). An event with no file is silent,
//   with one log line the first time; generatedSounds brings back the
//   synthesized ones for that case. Navigation pings stay synthesized:
//   their pitch is the distance.
// - Listener: the camera the last frame was drawn from (Application::lastShownCamera: a script's held
//   or directed shot when one ran), unless listenerOverride is set.
class AudioModule : public Module, public ISettingsListener {
public:
    // How the module starts: the mixer's size, the device, the library, reverb and the budgets below.
    struct Settings {
        int sampleRate = 48000;
        int maxVoices = 32;
        bool openDevice = true;          // false (or KHY_AUDIO=off): always silent mode (see wantsDevice)
        float impactThreshold = 0.8f;    // m/s: slower contacts make no sound
        float impactFullSpeed = 9.0f;    // m/s: loudest impact
        int maxImpactsPerFrame = 8;      // strongest first
        float pairCooldown = 0.08f;      // s between sounds from the same two bodies
        // Physics contacts sound by how much energy the blow had (1/2 x the two bodies' reduced mass x speed^2), not by
        // speed alone (Kees 2026-12-05: "the pinging noises of the wood falling down is very annoying": every 0.1 kg chip
        // landing played the same full knock as a plank). Below impactQuietJoules: silent; at impactFullJoules: loudest;
        // between: on a log scale. A heavy thing also sounds lower (pitch x (mass / impactPitchMass)^-1/6, a bigger body
        // rings lower; kept within impactPitchRange).
        bool impactByEnergy = true;
        float impactQuietJoules = 0.4f;  // a 0.2 kg chip at 2 m/s
        float impactFullJoules = 400.0f; // a 20 kg plank landing at 6 m/s
        float impactPitchMass = 5.0f;    // kg that plays at its own pitch
        float impactPitchLow = 0.78f, impactPitchHigh = 1.08f;
        // A heap landing: at most this many sounds of one material start in any 0.1 s (the loudest win, strongest first),
        // and one body sounds again only after bodyCooldown s (a piece rattling to rest is one knock, not a drum roll).
        int impactsPerMaterial = 3;
        float bodyCooldown = 0.18f;
        // Row 28: breakables coming apart (khy::RigidBreakables: scripts' breakables, props) play break.<kind>: the
        // crumble of stone, brick, concrete and plaster (break.stone), wood (break.wood), metal (break.metal), the
        // shatter of glass (break.glass). As loud as the loose pieces are heavy (silent at breakQuietKg, full at
        // breakFullKg, on a log scale), at most maxBreaksPerFrame a frame, the heaviest first; breaks of one kind within
        // breakMerge m of each other in a frame are one sound. Off: breakSounds false or KHY_OPTION_BREAK_SOUNDS=off.
        bool breakSounds = true;
        int maxBreaksPerFrame = 4;
        float breakMerge = 2.0f;           // m
        float breakQuietKg = 0.3f, breakFullKg = 300.0f;
        // Row 28: the volume of each kind of destruction sound, 0 (off) to 2, 1 = as recorded (eventVolume): impacts
        // (impact.*), crumbling (break.*), glass breaking (break.glass), gunfire (gun.*, <game>.gun.*), explosions.
        float impactVolume = 1.0f, crumbleVolume = 1.0f, glassVolume = 1.0f, gunfireVolume = 1.0f, explosionVolume = 1.0f;
        bool occlusion = true;
        bool reverb = true;              // ray-traced room reverb
        bool openings = true;            // occluded sounds come through doors/windows the probe found
        bool diffraction = true;         // and round the edges of what is in the way (ENG-F41)
        bool echoes = true;              // early reflections off the walls around you
        float roomProbeInterval = 0.25f; // s
        // Rays the audio may cast in one frame for occlusion rechecks
        // (the room probe and new sounds always get theirs). Past it,
        // sounds keep their last value a frame longer: the cost stays flat
        // however many sounds play.
        int maxRaysPerFrame = 160;
        SpatialMode spatial = SpatialMode::Stereo; // KHY_AUDIO_BINAURAL=1 starts in Binaural, KHY_AUDIO_HRTF=1 in Hrtf
        // Hrtf (Steam Audio builds): a SOFA file of measured HRTFs to use
        // instead of Steam Audio's default. KHY_AUDIO_HRTF=file.sofa.
        std::string hrtfSofaFile;
        bool earcons = true;             // UI sounds on focus/click/change
        float pingRange = 12.0f;         // m, navigation pings
        // The sound mapping to use; empty: SoundLibrary::findMappingFile
        // (KHY_SOUNDS_DIR, then assets/sounds up the folder tree).
        std::string soundLibrary;
        // An event the library has no file for: false (default) plays
        // nothing; true plays the synthesized impact, footstep or menu
        // sound instead (KHY_GENERATED_SOUNDS=1).
        bool generatedSounds = false;
        // A library recording not decoded yet is decoded on a worker while
        // the voice waits silently (a one-shot gives up after
        // VoiceDesc::maxLoadWait): a long file decoded inside the frame cost
        // 60 to 100 ms (task 162e). Only while an audio device plays: a
        // silent run (tests, CI, headless captures) decodes at once, so it
        // is the same every time.
        bool decodeOnWorker = true;
        int pingRays = 8;                // around you, one ping each
    };

    // With the default settings.
    AudioModule();
    // With `settings`; nothing starts before init().
    explicit AudioModule(const Settings& settings);
    // Stops the output device if shutdown() never ran.
    ~AudioModule() override;

    // "Audio".
    const char* name() const override { return "Audio"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing; the GL tier keeps it
    // Makes the mixer and impact bank, loads the sound library and opens the output device when one is wanted.
    void init(Application& app) override;
    // Moves the listener to the camera (or listenerOverride), picks up finished loads, plays contact, break and ping sounds, rechecks occlusion and the room, keeps the mood's ambience playing.
    void update(const UpdateContext& ctx) override;
    // Window focus: mutes or unmutes when the player's settings mute an unfocused window.
    void onInput(const InputEvent& event) override;
    // The Audio panel: output device, voices, impact and library counts, room and settings.
    void renderUi() override;
    // Logs the run's sound counts and stops the output device.
    void shutdown() override;

    // The player's volumes (EngineSettings::audio, applied by SettingsModule).
    void onSettingsChanged(const EngineSettings& s) override;
    // Sets the mixer's master and category gains from the player's
    // volumes (0-100 each): music -> Music; effects -> impacts,
    // footsteps, UI, alerts and ambience; voice chat follows master only.
    // Everything is 0 while the window is unfocused if muteWhenUnfocused.
    // gameSilenced: every category but Ui is 0 (the editor's sound previews play as Ui).
    static void applyVolumes(AudioMixer& mixer, const EngineSettings::Audio& volumes, bool focused, bool gameSilenced = false);
    // The editor silences the game while it is paused or while its Sound button is off (G550, Kees 10 Dec: the music
    // went on after he left the game, with no way to mute it). Its own previews still play.
    void setGameSilenced(bool silenced);
    // True while setGameSilenced holds the game's sound at 0.
    bool gameSilenced() const { return m_gameSilenced; }

    // The mixer.
    AudioMixer& mixer() { return *m_mixer; }
    // Stereo, Binaural or Hrtf. Hrtf starts Steam Audio the first time
    // (KHY_ENABLE_STEAM_AUDIO builds); if it can't, the reason is logged
    // and Binaural is used. Returns the mode now in use.
    SpatialMode setSpatialMode(SpatialMode mode);
    // The spatial mode in use.
    SpatialMode spatialMode() const { return settings.spatial; }
    // Whether this build has an HRTF backend (Steam Audio) at all.
    static bool hrtfAvailable();
    // Whether to open the output device. Never without openDevice or with
    // KHY_AUDIO (audioEnv) "off"/"0"; "on"/"1" does; otherwise a fixed frame time
    // (KHY_FIXED_DT, fixedDtEnv) keeps the run silent, so sound plays on
    // the game's clock and not the sound card's: music bars, stingers and
    // the end of a sound land in the same frame on every machine, however
    // much faster or slower than real time the frames are drawn.
    static bool wantsDevice(bool openDevice, const char* audioEnv, const char* fixedDtEnv);
    // Whether recordings are decoded on the worker: only with a device, never in a fixed-step run.
    [[nodiscard]] static bool decodesOnWorker(bool wanted, bool deviceRunning, const char* fixedDtEnv);
    // The audio materials impacts and footsteps are played by.
    AudioMaterialTable& materials() { return m_materials; }
    // The synthesized impact sounds, cached per material.
    ImpactBank& impacts() { return *m_bank; }
    // Whether an output device is playing (false in headless and fixed-step runs).
    bool deviceRunning() const { return m_deviceRunning; }
    // The output device's name, for the panel and logs.
    const std::string& deviceName() const { return m_deviceName; }

    // An impact sound of `material` at `position`. intensity 0..1.
    uint32_t playImpact(const glm::vec3& position, uint32_t material, float intensity, uint32_t seed = 0, float gain = 1.0f, float pitch = 1.0f);
    // Plays `desc`, occluded from its first sample (see soundPath).
    uint32_t play(const VoiceDesc& desc);
    // A footstep on `material` (khy::CharacterFootsteps calls this).
    uint32_t playFootstep(const glm::vec3& position, uint32_t material, float intensity, uint32_t seed = 0, float gain = 0.8f);
    // A UI sound, centred (not spatial): the library's ui.<earcon> event.
    uint32_t playEarcon(Earcon e, float gain = 0.6f);
    // A sound the person asked for (the editor's Assistant ping, G138): the library's ui.<earcon> event when there is
    // one, else the generated earcon, whatever generatedSounds and earcons say. A new project has no sound library.
    uint32_t playChime(Earcon e, float gain = 0.6f);
    // A sound event of the library (khy::SoundLibrary) at `position`:
    // "gun.rifle", "explosion", "tree.chop". intensity 0..1 picks the heavy
    // files from the event's heavyFrom up. 0 when the event has no file
    // (silent; logged once per event).
    uint32_t playEvent(std::string_view event, const glm::vec3& position, float gain = 1.0f, float intensity = 0.5f,
                       float range = 50.0f, SoundCategory category = SoundCategory::Impact, uint32_t seed = 0);
    // The same, centred (menus, the player's own gun reload).
    uint32_t playEvent2D(std::string_view event, float gain = 1.0f, SoundCategory category = SoundCategory::Ui, uint32_t seed = 0);
    // The sound library (assets/sounds/sound_events.yaml).
    SoundLibrary& library() { return m_library; }
    // The library's file for `event` into `d` (sound, gain, pitch), to play
    // it your own way (looping, following something: Lua's audio.event);
    // false when it has none (logged once, as playEvent).
    bool eventVoice(std::string_view event, float intensity, uint32_t seed, VoiceDesc& d) { return fromLibrary(event, intensity, seed, d); }
    // Row 28: the volume settings' share for `event` (0..2): impactVolume for impact.*, glassVolume for break.glass,
    // crumbleVolume for the other break.*, gunfireVolume for any event with a "gun" part, explosionVolume for one with
    // an "explosion" part; 1 for every other event. Library sounds get it already; a game playing its own fallback
    // sound for an event multiplies by it.
    float eventVolume(std::string_view event) const;
    // Row 28 round 2: KHY_OPTION_BREAK_SOUNDS's value as init reads it ("off" or "0": 2, "breaks": 1, anything else: 0), and
    // the level kept whatever a script or the editor sets later (m_forceDestructionOff; 2 also silences playImpact's made knocks).
    static int breakSoundsOption(std::string_view value) { return (value == "off" || value == "0") ? 2 : value == "breaks" ? 1 : 0; }
    // Keeps destruction sounds off from now on (a level of breakSoundsOption; 0 lets the settings decide again).
    void forceDestructionOff(int level) {
        m_forceDestructionOff = level;
        if (level) settings.breakSounds = false;
    }
    // How many destruction sounds forceDestructionOff kept quiet so far.
    uint64_t forcedQuiet() const { return m_forcedQuiet; }
    // Row 28: a breakable coming apart as handleRigidBreaks hears it (from khy::RigidBreakables::Break): where, its
    // fracture material's name (empty: the audio material's), its audio material, the kg that came loose.
    struct BreakHeard {
        glm::vec3 at{0.0f};
        std::string material;
        uint32_t audioMaterial = 0;
        float mass = 0.0f;
    };
    // A break sound to play: the event (break.<kind>), where, the kg it stands for, the audio material (its hit sound
    // when the library has no recording of the event) and how hard, 0..1.
    struct BreakSound {
        std::string event;
        glm::vec3 at{0.0f};
        float mass = 0.0f;
        uint32_t audioMaterial = 0;
        float intensity = 0.0f;
    };
    // The sounds a frame's breaks make (settings.break*): break.<breakKind> per material; breaks of one kind within
    // breakMerge m of the first are one sound as heavy as all of them; heaviest first; only those over breakQuietKg;
    // at most maxBreaksPerFrame; intensity on a log scale, 0 at breakQuietKg to 1 at breakFullKg.
    std::vector<BreakSound> planBreakSounds(const std::vector<BreakHeard>& breaks) const;
    // A material's break sound from its name, any case ("brick", "safety_glass", "Wood"): glass (glass, window,
    // mirror), wood (wood, timber, plank, plywood, osb, lumber), metal (steel, metal, iron, rebar, alumin, copper),
    // plastic (plastic, pvc, vinyl, foam, cardboard, rubber), and stone for the rest.
    static std::string breakKind(std::string material);
    // Events asked for that had no file (each logged once).
    const std::unordered_set<std::string>& missingEvents() const { return m_missingEvents; }
    // The line logged once for an event with no file: whether there is no library at all, and whether a generated sound
    // plays in its place (impacts, footsteps and earcons with generatedSounds on, and every playChime: G953, the
    // Assistant's ping said "silent" while its chime played). A library that lacks the event with nothing in its place
    // is a real gap: a warning; the rest is info.
    struct MissingSound {
        std::string line;     // "No sound for '<event>' (no sound library): silent" and the like
        bool warning = false; // logged as a warning (else info)
    };
    // That line for `event` (fromLibrary logs it).
    static MissingSound missingSoundLine(std::string_view event, bool noLibrary, bool generatedPlays);
    // Navigation pings: `pingRays` rays around the listener, level with it;
    // each wall within pingRange pings from its direction, higher the
    // closer; a direction with nothing in range sounds "open". Staggered
    // clockwise from straight ahead, 70 ms apart.
    void ping();

    // The listener's room, as last probed (steadied over the last probes).
    const RoomAcoustics& room() const { return m_room; }
    // Authored reverb zones (ENG-F42, khy/ReverbZones.h): inside one its
    // reverb replaces the probed room's, blending across its fade margin.
    ReverbZones& reverbZones() { return m_zones; }
    // The reverb the listener hears now (zones applied); the zone it's in, 0 = none.
    const ReverbParams& reverbNow() const { return m_reverbNow; }
    // The reverb zone the listener is in now, 0 = none.
    uint32_t reverbZoneNow() const { return m_zoneNow; }
    // What probes the listener's room (echoes, the steadied room).
    RoomTracker& roomTracker() { return m_tracker; }
    // How a sound at `source` reaches the listener: through the walls in
    // between (their materials and thickness), or round them through an
    // opening. What play() and the rechecks use.
    struct SoundPath {
        float transmission = 1.0f;
        bool viaOpening = false;
        glm::vec3 via{0.0f};
        float pathLength = 0.0f;
    };
    // The path a sound takes from a source to the listener.
    SoundPath soundPath(const glm::vec3& listener, const glm::vec3& source);
    // How many rays it cast in the last frame.
    int raysLastFrame() const { return m_raysLastFrame; }
    // What the room probe and pings cast. Jolt by default; replaceable.
    AcousticRayFn roomRay;

    // How loud the mood's ambience loop plays (Application::setMood,
    // assets/ambience), before the Ambient category's gain. 0 = off.
    float ambienceGain = 0.5f;
    // The mood's ambience loop's voice id (0 when none plays), so a game
    // counting its own sounds in mixer().activeSounds() can leave it out.
    // mixer().stopAll() stops it too; it starts again on the next update.
    uint32_t ambienceVoice() const { return m_ambienceVoice; }

    // Decodes WAV / FLAC / MP3 (miniaudio) to mono at the mixer's rate.
    // Null on failure (logged).
    SoundHandle loadSound(const std::string& path);
    // The same, kept: the second call for a path returns the first one's
    // sound (failures are not kept). At most kMaxCachedSounds; past that
    // the cache is emptied (sounds that play keep their buffer).
    SoundHandle cachedSound(const std::string& path);
    // Starts decoding `path` on the worker (when decodes go there, loadsOnWorker) so a later cachedSound finds it in the
    // cache; true when started, decoded or decoding already, false when not (cachedSound decodes it then, as before).
    bool preloadSound(const std::string& path);
    static constexpr size_t kMaxCachedSounds = 256;
    // Decodes `path` like loadSound, from any thread, without logging (why
    // it failed into `why`).
    static SoundHandle decodeSound(const std::string& path, int sampleRate, std::string* why);
    // Recordings being decoded on the worker now (Settings::decodeOnWorker).
    size_t soundsLoading() const { return m_loading.size(); }
    // How many decoded sounds the cache holds (at most kMaxCachedSounds).
    size_t cachedSoundCount() const { return m_soundCache.size(); }

    // Music (docs/AUDIO.md "Sounds and music from scripts"): one track loops at a time, centred, in
    // the Music category. A new track crossfades: the old one fades out over
    // `fade` seconds while the new one fades in. The same sound again only
    // changes its gain. Returns the track's voice (0 when it didn't start).
    uint32_t playMusic(SoundHandle track, float fade = 1.5f, float gain = 0.8f);
    // Fades the music out over `fade` seconds and ends it.
    void stopMusic(float fade = 1.5f);
    // The music track's voice, 0 when none plays.
    uint32_t musicVoice() const { return m_musicVoice; }

    // Records everything the mixer outputs (device or silent) until
    // stopRecording(), which writes it to `path` as a 16-bit stereo WAV.
    // KHY_AUDIO_RECORD=file.wav records the whole run. For hearing what a
    // headless run (CI, a server) played, and for comparing changes.
    void startRecording(const std::string& path);
    // False (and logged) when nothing was recording or the file couldn't
    // be written.
    bool stopRecording();
    // Whether startRecording() is recording.
    [[nodiscard]] bool recording() const { return !m_recordPath.empty(); }

    // Returns 0..1, how much sound gets from `source` to `listener`.
    std::function<float(const glm::vec3& listener, const glm::vec3& source)> occlusionQuery;
    // True and the first hit when something is between the two: what the
    // search for a way round an edge casts (Jolt by default; replaceable).
    std::function<bool(const glm::vec3& from, const glm::vec3& to, glm::vec3& hit)> blockQuery;
    // Set to use something other than the camera as the ears.
    std::function<Listener()> listenerOverride;

    Settings settings;

    // Plays each material in turn, walking around the listener (front,
    // right, back, left), one every 0.6 s: for hearing/seeing directions
    // and materials without setting anything up. KHY_AUDIO_TOUR=1 or the
    // panel's checkbox.
    bool tour = false;

private:
    // Per voice: seconds until its occlusion is checked again.
    struct Tracked { float recheckIn = 0.0f; };
    // A navigation ping waiting `in` seconds to play.
    struct PendingPing { float in; glm::vec3 position; SoundHandle sound; };

    // Impact sounds for this frame's rigid-body contacts, strongest first, capped.
    void handleContacts();
    void handleSoftImpacts();  // FEMFX objects hitting each other or the floor
    // Break sounds for this frame's soft-body breaks.
    void handleBreaks();
    // Row 28: crumble and shatter sounds for the rigid breakables that came apart since last frame (breakSounds).
    void handleRigidBreaks();
    // Rechecks occlusion of the playing spatial sounds that are due, within the frame's ray budget.
    void updateOcclusion(float dt);
    // Probes the listener's room now and then (at once after a jump) and sets the reverb and echoes.
    void updateRoom(float dt);
    // Plays the pings whose wait is over.
    void updatePings(float dt);
    // Keeps the mood's ambience loop playing (starts, swaps or stops it).
    void updateAmbience();
    // A point by an opening that `source` can be heard through, or false.
    bool findOpening(const glm::vec3& listener, const glm::vec3& source, glm::vec3& via, float& pathLength);
    // Plays `d` with its sound path (occlusion, the opening it comes through) worked out first.
    uint32_t playTracked(VoiceDesc d);
    // The library's file for `event` into `d` (sound, gain, pitch); false
    // when it has none (logged once, saying a generated sound plays in its place when `generatedInstead`: the caller does).
    [[nodiscard]] bool fromLibrary(std::string_view event, float intensity, uint32_t seed, VoiceDesc& d, bool generatedInstead = false);
    // playEarcon and playChime: the library's sound, else the generated one when `generated`.
    uint32_t earconVoice(Earcon e, float gain, bool generated);
    // True for a file a web export is still bringing (khy/LateFiles.h): silent for now, tried again later.
    static bool onItsWay(const std::string& path);
    // Loads the sound library (settings, KHY_SOUNDS_DIR, or the one next to the program); logs why when there is none.
    void loadLibrary();

    Application* m_app = nullptr;
    std::unique_ptr<AudioMixer> m_mixer;
    // Full volume until a SettingsModule says otherwise.
    EngineSettings::Audio m_volumes{100, 100, 100, false};
    bool m_focused = true;
    bool m_gameSilenced = false; // setGameSilenced
    // The mood's looping background sound (Mood::ambience).
    std::string m_ambienceName;
    uint32_t m_ambienceVoice = 0;
    std::unordered_map<std::string, SoundHandle> m_soundCache;
    uint32_t m_musicVoice = 0;
    SoundHandle m_musicTrack;
    bool m_ambienceFailed = false; // no file / can't load: don't retry every frame
    bool m_ambienceWaiting = false; // the mood's recording is still on its way to a web export
    unsigned m_lateFiles = 0;       // khy::lateFilesArrived() when the ambience was last picked
    AudioMaterialTable m_materials;
    std::unique_ptr<ImpactBank> m_bank;
    std::unique_ptr<AudioOutput> m_device;
    bool m_deviceRunning = false;
    bool m_shutDown = false;
    std::string m_deviceName = "none (silent)";
    std::vector<float> m_scratch;
    double m_silentBacklog = 0.0;
    double m_time = 0.0;
    uint32_t m_seedCounter = 1;
    std::unordered_map<uint64_t, double> m_pairLastSound;
    std::unordered_map<uint32_t, double> m_bodyLastSound;    // impact sounds per body (bodyCooldown)
    std::unordered_map<uint32_t, std::vector<double>> m_materialSounds; // impact sound starts per material, the last 0.1 s
    std::unordered_map<uint32_t, Tracked> m_tracked;
    uint64_t m_impactsPlayed = 0, m_impactsSkipped = 0, m_breaksPlayed = 0;
    // Row 28 round 2 (BUILD 149e44c85: the "off" film still had the pieces' knocks): KHY_OPTION_BREAK_SOUNDS, read at init and
    // kept whatever a script or the editor sets later. 0: nothing forced. 1 (=breaks): the crumble and shatter sounds (break.*) only,
    // as round 1's off. 2 (=off or 0): every destruction sound: break.*, impact.* (the pieces' and bodies' knocks, recorded or
    // made), gun and explosion events. m_forcedQuiet: the sounds it kept quiet (the end-of-run "Audio:" line).
    int m_forceDestructionOff = 0;
    mutable uint64_t m_forcedQuiet = 0;
    float m_tourTimer = 0.0f;
    int m_tourStep = 0;
    RoomAcoustics m_room;
    RoomTracker m_tracker;
    ReverbZones m_zones;
    ReverbParams m_reverbNow;
    uint32_t m_zoneNow = 0;
    void applyReverb(); // m_room + the zones -> the mixer, when it changed
    uint32_t m_probeCount = 0;
    glm::vec3 m_lastProbeAt{0.0f};
    float m_roomProbeIn = 0.0f;
    int m_raysThisFrame = 0, m_raysLastFrame = 0;
    std::vector<PendingPing> m_pings;
    SoundHandle m_earcons[size_t(Earcon::Count)];
    SoundLibrary m_library;
    std::unordered_set<std::string> m_missingEvents;
    std::unordered_set<std::string> m_badFiles; // mapped files that would not load: not tried again
    uint64_t m_footsteps = 0;
    std::string m_recordPath;
    bool m_hrtfFailed = false;
    // Settings::decodeOnWorker: one worker, the recordings it is decoding by
    // path (the voices waiting share the handle), picked up in update().
    struct Loading {
        LoadingHandle sound;
        std::shared_ptr<BackgroundJobs::TypedTicket<std::string>> ticket; // the result: why it failed, "" when it loaded
    };
    std::unordered_map<std::string, Loading> m_loading;
    // Whether recordings are decoded on the worker now (see decodesOnWorker).
    [[nodiscard]] bool loadsOnWorker() const;
    // Starts decoding `path` on the worker, or joins the decode already running.
    LoadingHandle loadOnWorker(const std::string& path);
    // Moves finished decodes into the cache; failed files are logged and not tried again.
    void pickUpLoads();
    std::unique_ptr<BackgroundJobs> m_loader; // last: stopped first, while what its jobs fill still exists
};

} // namespace khy
