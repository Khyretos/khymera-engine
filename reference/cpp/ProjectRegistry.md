# khy/ProjectRegistry.h

ProjectRegistry: the hidden `.khy/` folder every project keeps (tasks 234 and 233, docs/PROJECT_REGISTRY.md).

- `std::filesystem::path khyDir(const std::filesystem::path& projectDir)`: <project>/.khy
- `struct Info`: What `.khy/project.json` holds.
- `[[nodiscard]] std::optional<Info> readInfo(const std::filesystem::path& projectDir)`: Reads project.json; nullopt when there is none or it is damaged.
- `bool insideProgramFiles(const std::filesystem::path& folder)`: True when the folder is the build tree or the download the program runs from, or inside it (programsRoot()): shared files that no project owns. The registry, the history and the snapshots are never written there (R7): a project keeps them in its own folder.
- `[[nodiscard]] std::optional<Info> ensureInfo(const std::filesystem::path& projectDir, std::string* error = nullptr)`: Reads it, or makes it (and the .gitignore beside it). nullopt and why when the folder cannot be written, or is the program's own files (insideProgramFiles).
- `Uuid idOf(const std::filesystem::path& projectDir, bool create)`: The project's id: the file's, or nil when there is no file (`create` makes one).
- `std::string nowIso()`: Now, as "2026-11-25T00:12:03Z".
