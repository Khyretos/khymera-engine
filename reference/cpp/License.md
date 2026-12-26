# khy/License.h

Kreative DRM (docs/DRM.md): optional licences for developers who want them. The engine never turns this on by itself and never requires it; a game without it runs everywhere, copied or not.

- `struct License`: And the developer keeps the game alive: an unlock licence (unlockAll) signed with the same key makes every copy valid without a server, for when the activation service shuts down.
- `enum class Status : uint8_t`: What a licence check found: valid, bad signature, wrong game, expired, new machine or malformed.
- `const char* toString(Status s)`: The status's name.
- `struct Check`: The result of a check: the status and the details.
- `bool ok() const`: True when the licence is valid.
- `std::string machineId(const std::string& game)`: This machine, as seen by one game: a hash of the OS's machine id (Linux /etc/machine-id, Windows MachineGuid, macOS hardware UUID) salted with the game id, so two games (or two developers) can't match players up, and the raw id never leaves the machine. Empty if none can be read.
- `std::string canonical(const License& l)`: The exact bytes that are signed (stable across platforms).
- `void sign(License& l, const seal::SecretKey& secret)`: fills l.signature over canonical(l)
- `Check verify(const License& l, const seal::PublicKey& publicKey, const std::string& game, const std::string& machine, int64_t now)`: Checks signature, game, expiry, then machine. `now` in unix seconds.
- `std::string toJson(const License& l)`: The licence as JSON.
- `[[nodiscard]] bool fromJson(const std::string& json, License& out, std::string* error = nullptr)`: Reads a licence from JSON; false (with a reason) when it is wrong.
- `[[nodiscard]] bool save(const License& l, const std::filesystem::path& file, std::string* error = nullptr)`: Saves a licence to a file.
- `[[nodiscard]] bool load(const std::filesystem::path& file, License& out, std::string* error = nullptr)`: Reads a licence from a file.
- `Check verifyFile(const std::filesystem::path& file, const seal::PublicKey& publicKey, const std::string& game)`: Loads `file` and verifies it for this machine and the current time; a missing or unreadable file is Malformed with the reason.
