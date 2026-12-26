# khy/SaveSlots.h

Save slots (ENG-F53, docs/SAVING.md): the "Continue / Load game" menu's files. Each slot holds one save (the game's own bytes) with what a menu shows about it: a title, when it was saved, how long the player has played, and the game's save version, so an old save can be brought up to date when it is read (Lua: saves.migrate) and a newer one is refused instead of read wrongly.

- `struct SaveInfo`: What a menu shows for a save: its slot, title and time.
- `struct SaveFile`: A save: its info and its data.
- `class SaveSlots`: The save slots in a folder.
- `const std::string& collection() const`: The name of the collection.
- `void setVersion(uint32_t version)`: The version write() stamps (1 by default). Raise it when the shape of what the game saves changes.
- `uint32_t version() const`: the version write() stamps now
- `[[nodiscard]] bool write(const std::string& slot, const std::string& data, const std::string& title, double playSeconds, std::string* error = nullptr)`: Writes `data` to `slot` (1-64 characters: letters, digits, space _ - .), replacing what was there. False with a reason: a bad name, too much data, kMaxSlots slots already used, or the store failed.
- `[[nodiscard]] std::optional<SaveFile> read(const std::string& slot, std::string* error = nullptr)`: What `slot` holds, or nothing with a reason (empty, damaged). The version is the one it was saved with; the caller decides what to do with an older or newer one.
- `std::vector<SaveInfo> list()`: Every slot's info, newest first (damaged ones are left out).
- `bool remove(const std::string& slot, std::string* error = nullptr)`: the slot and its info gone (onRemoved called)
- `bool exists(const std::string& slot)`: the slot holds a save
- `std::function<void(const SaveInfo&, const std::string& file)> onWritten`: The cloud hook. onWritten gets the slot's whole file after each write (upload it as it is); onRemoved the slot's name after a remove.
- `std::function<void(const std::string& slot)> onRemoved`: 
- `[[nodiscard]] std::optional<std::string> fileOf(const std::string& slot)`: The slot's whole file (to upload one that was written before the hook was set), or nothing.
- `enum class Import : uint8_t`: A file from elsewhere (a download): kept in its slot when it is intact and saved later than what the slot holds (or the slot is empty).
- `Import importFile(const std::string& file, std::string* error = nullptr)`: Taken, or why not (`error` says more)
- `static std::string encode(const SaveInfo& info, const std::string& data)`: The file format, for tests and tools.
- `[[nodiscard]] static std::optional<SaveFile> decode(const std::string& file, std::string* error = nullptr)`: nothing when it is not intact
- `static bool validSlot(const std::string& slot)`: 1-64 letters, digits, spaces, _ - or ., not starting or ending with a space
- `static uint32_t crc32(const void* data, size_t size)`: the checksum the file ends with (CRC-32, 0xEDB88320)
- `std::function<int64_t()> now`: The clock write() stamps with (milliseconds since 1970); tests set it.
