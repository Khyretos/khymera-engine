# khy/modules/VoiceHudModule.h

Proximity voice made visible (docs/NETWORKING.md "Voice"): where each voice comes from, and who to mute.

- `class VoiceHudModule : public Module`: Shows where each voice comes from, and who is talking.
- `enum class Corner : uint8_t`: Which corner the list is in.
- `struct Settings`: The settings: markers, list and corner.
- `struct Slot`: One slot: whether it is used, and who talks.
- `const std::array<Slot, kMaxSlots>& slots() const`: The list as shown (slot i is number i + 1).
- `void addToPanel(DemoPanelModule& panel, const std::string& section = "")`: Pause menu rows (shown while online): a mute per slot, how to talk, markers on/off, headphones.
- `static void assignSlots(std::array<Slot, kMaxSlots>& slots, const std::vector<VoiceModule::Talker>& talkers, int count, bool frozen)`: Pure helpers, public for the tests. Keeps each talker in the slot it had, fills free slots nearest first, frees a slot when its talker left the list (not while frozen).
- `static bool project(const Camera& camera, float aspect, const glm::vec3& point, glm::vec2& ndc)`: A world point on screen: false when it's behind the camera. `ndc` is -1..1 left to right and top to bottom.
- `static glm::vec2 edgePoint(float azimuth, glm::vec2 size, float inset)`: Where an arrow for `azimuth` (0 = up, +pi/2 = right) sits on a rectangle `inset` pixels inside a `size` screen.
- `static const char* directionWord(float azimuth)`: "ahead", "left", "behind right"...
