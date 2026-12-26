# khy/modules/SoundVisualizerModule.h

Sound made visible, for deaf and hard-of-hearing players (docs/AUDIO.md "Accessibility"). Every playing sound becomes a mark on a ring around the screen centre, in the direction it comes from (top = ahead), sized by loudness, coloured by category, drawn hollow when it comes through a wall; optional captions name the material ("Metal impact"). Sounds with no position (UI, music) are captioned at the bottom.

- `class SoundVisualizerModule : public Module`: A separate module from AudioModule on purpose: its overlay has to stay on when engine panels are hidden, and a game can swap it for its own. The overlay is RmlUi (needs a UiModule), drawn in frameStart: it shows with the ImGui developer panels hidden, in shipping builds, and whatever setUiVisible says (that hides only the settings window). The settings window itself is still ImGui ("Customize..." in the Audio panel).
- `struct Settings`: 
- `bool showCategory[size_t(SoundCategory::Count)] =`: Which categories of sound are shown.
- `glm::vec3 color[size_t(SoundCategory::Count)] =`: The colour of each category.
- `bool load()`: Reads the settings from a file. false: no file or a bad one (logged); the defaults stay
- `bool save() const`: Saves the settings to a file. false is logged
- `static glm::vec2 ringPoint(float azimuth, glm::vec2 center, float radius)`: Where a sound at `azimuth` lands on the ring (screen pixels): exposed for tests; 0 = straight up, +pi/2 = right.
- `static std::string bottomCaption(const ActiveSound& s, const std::string& materialName, uint32_t moodBed)`: The caption a sound with no place (UI, music) gets at the bottom of the screen: "Metal Impact", or the category alone for the default material ("Music", not "Default Music"). Empty for the mood's own ambience loop (`moodBed`, AudioModule::ambienceVoice): it is the air of the place and never stops, so a caption for it would never leave the screen (task 128c: "[Default Ambient]" floated over the editor).
- `static std::string captionMaterial(uint32_t material, const std::string& name)`: A material's name as a caption shows it: empty for the default material (id 0, or a table entry named "Default"), which says nothing about the sound.
- `static std::string ringCaption(const std::vector<std::string>& materials, SoundCategory category, bool muffled)`: The caption beside a mark on the ring: the materials heard from that direction and the category, "Wood + Stone Impact", "(muffled)" when every one of them came through a wall. The caller leaves the default material out of `materials`, so a plain hit reads "Impact", not "Default Impact" (task 152).
