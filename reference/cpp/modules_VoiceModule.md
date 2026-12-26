# khy/modules/VoiceModule.h

Voice chat (docs/NETWORKING.md "Voice"): the microphone, coded with Opus, sent through NetModule, played back where each speaker stands.

- `class VoiceModule : public Module`: Voice chat: the microphone is coded with Opus and sent through the net.
- `enum class TalkMode : uint8_t`: When the microphone is on: push to talk, by voice, or always.
- `struct Settings`: The voice settings: mode, channel and volumes.
- `bool microphoneOpen() const`: True when the microphone is open.
- `const std::string& microphoneName() const`: The name of the microphone.
- `bool talking() const`: sending this frame
- `bool speaking(uint8_t playerId) const`: heard in the last 0.3 s
- `void mute(uint8_t playerId, bool muted)`: Mutes or unmutes one player for you.
- `void setEnabled(bool on)`: Voice chat off for this player: nothing is sent (the microphone's sound is dropped) and nobody is heard, until it's turned back on.
- `bool enabled() const`: Whether voice chat is on for this player.
- `bool muted(uint8_t playerId) const`: Whether you muted a player.
- `void setVolume(uint8_t playerId, float gain)`: A player's voice volume for you (0..4).
- `float inputLevelDb() const`: The microphone's level now (dB).
- `float voiceProbability() const`: The cleaner's view of the last microphone frame: speech probability (-1: noise suppression off) and how much echo it took out (dB).
- `float echoReductionDb() const`: That echo reduction (dB).
- `bool processing() const`: True while the microphone is cleaned and coded: voice chat on and someone to hear it (online with another player, or "Hear myself"), or online alone while talking.
- `uint64_t framesProcessed() const`: Microphone frames (20 ms) cleaned and coded so far, on whichever thread.
- `void feedCapture(const float* samples, size_t count)`: Tests and tools: microphone samples (mono, 48 kHz) as if captured.
- `uint64_t framesSent() const`: What was sent / played so far.
- `uint64_t framesPlayed() const`: Frames decoded and played so far.
- `uint64_t framesConcealed() const`: Frames made up for lost packets so far.
- `AudioStreamHandle streamOf(uint8_t playerId) const`: A speaker's stream (tests read what would be heard).
- `std::function<bool(uint8_t playerId, glm::vec3& mouth)> speakerPosition`: Where a speaker's voice comes from, when the game knows better than the player's network state + mouthHeight (a bean's head, a seat). Return false to fall back to the state.
- `struct Talker`: Someone heard lately, as a speaking indicator or a mute list sees them. Direction and distance are from the listener (the audio module's ears, else the camera): azimuth 0 = straight ahead, +pi/2 = right, +-pi = behind.
- `std::vector<Talker> talkers(float recentSeconds = 5.0f) const`: Everyone heard in the last `recentSeconds`, nearest first (voices with no place last).
- `std::string nameOf(uint8_t playerId) const`: A player's name (or "Player N" when they're not in the list any more).
