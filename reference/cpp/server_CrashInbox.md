# khy/server/CrashInbox.h

Crash reports sent to a khy_server with the "crashes" role (docs/CRASH_REPORTS.md "A server for them"). A game sends each report file (crash-<time>-<pid>.txt, and on Windows its .dmp) in parts, as a verified run is sent; the server keeps it in <saveDir>/crashes and answers once with CrashResult. Nothing is sent unless the player turned "send crash reports" on (khy::crash::setOptIn).

- `struct CrashUpload`: A crash report sent to the server: its file name and bytes.
- `struct CrashResult`: The answer to an upload.
- `enum class Status : uint8_t`: Stored or refused.
- `std::vector<CrashUpload> splitCrash(const std::string& file, uint32_t upload, const std::string& contents)`: A report file, cut into the parts to send (empty when it is too big to send at all).
- `std::vector<uint8_t> encode(const CrashUpload& m)`: one part as an event payload
- `std::vector<uint8_t> encode(const CrashResult& m)`: an answer as an event payload
- `[[nodiscard]] std::optional<CrashUpload> decodeCrashUpload(const std::vector<uint8_t>& payload)`: Reads a part; nullopt when the payload is malformed (it comes off the network).
- `[[nodiscard]] std::optional<CrashResult> decodeCrashResult(const std::vector<uint8_t>& payload)`: Reads an answer; nullopt when the payload is malformed.
- `class CrashInbox`: Where the server keeps what it was sent, and how much it takes. Plain file work, no networking: DedicatedServer feeds it, tests call it directly.
- `struct Limits`: How big one file and the whole folder may get.
- `static bool validFileName(const std::string& file)`: Only what a game's reporter writes: crash-<digits>-<digits>.txt or .dmp.
- `[[nodiscard]] std::optional<std::string> refuse(const std::string& file, size_t bytes) const`: Refuses (and says why) a name that isn't a report's or a size past the limits, before the parts come.
- `std::string store(const std::string& player, const std::string& file, const std::string& contents, uint64_t unixTime, std::string* why = nullptr)`: Writes it as <folder>/<YYYY-MM-DD>/<player>/<file>; returns that path, or "" and `why` when it couldn't.
- `size_t bytesStored() const`: Bytes in the folder now (counted once, then kept up to date by store()).
- `const std::string& folder() const`: where the reports go
