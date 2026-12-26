# khy/SteamAudioSpatializer.h

Learned from, uses as a library: Steam Audio (Valve, https://github.com/ValveSoftware/steam-audio, Apache-2.0): HRTF rendering, loaded at run time; the Intel IPP inside the binary is under Intel's own licence (docs/DEPENDENCIES.md). AES69-2015 (SOFA, Spatially Oriented Format for Acoustics, https://www.aes.org/publications/standards/search.cfm?docID=99): the file format of measured HRTFs.

- `class SteamAudioSpatializer : public Spatializer`: Only built with KHY_ENABLE_STEAM_AUDIO=ON (the SDK is a 150 MB download); create() then returns null, with the reason, if Steam Audio fails to start (no libphonon, a bad SOFA file).
- `struct Settings`: 
- `static std::shared_ptr<SteamAudioSpatializer> create(const Settings& settings, std::string* error)`: Makes the spatializer; none (with a reason) if it can't.
- `const Settings& settings() const`: The settings.
- `int voicesInUse() const`: How many voices it is using.
- `uint64_t overflowed() const`: blocks played unplaced: every effect was busy
