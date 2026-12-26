# khy/PackSeal.h

Tamper evidence for game data (docs/ANTI_CHEAT.md "Sealed game data").

- `struct KeyPair`: A secret and a public key to sign with.
- `bool randomBytes(uint8_t* out, size_t size, std::string* error = nullptr)`: Bytes from the OS's secure random source (getrandom, arc4random, BCryptGenRandom); false (with `error`) when that isn't available.
- `bool generateKeyPair(KeyPair& out, std::string* error = nullptr)`: A fresh key pair from the OS's secure random source; false (with `error`) when that isn't available.
- `KeyPair keyPairFromSeed(const std::array<uint8_t, 32>& seed)`: The key pair a 32-byte seed makes (the same seed, the same keys).
- `Hash hashBytes(const void* data, size_t size)`: A hash of bytes.
- `bool hashFile(const std::filesystem::path& file, Hash& out, std::string* error = nullptr)`: A hash of a file; false (with a reason) when it can't be read.
- `struct Manifest`: The list of a pack's files and their hashes, and a signature.
- `[[nodiscard]] bool build(const std::filesystem::path& root, Manifest& out, std::string* error = nullptr)`: Hashes every regular file under `root` (recursively, symlinks not followed, the seal file itself skipped). False with `error` when the folder or a file can't be read.
- `std::string canonical(const Manifest& m)`: The exact bytes that are signed: format line, then "path\thash\n" per file in path order. Stable across platforms.
- `Hash digest(const Manifest& m)`: One hash for the whole data set (of canonical()): what a client sends a server, what two builds compare.
- `void sign(Manifest& m, const SecretKey& secret)`: Signs the manifest with a secret key.
- `bool signatureValid(const Manifest& m, const PublicKey& publicKey)`: True when the manifest's signature fits the public key.
- `std::string toJson(const Manifest& m)`: khy.seal is JSON: {"format": "khy-seal-1", "files": {path: hex}, "signature": hex}.
- `[[nodiscard]] bool fromJson(const std::string& json, Manifest& out, std::string* error = nullptr)`: Reads that text (YAML too: the signature covers the fields); false and why when it isn't a khy-seal-1 seal.
- `[[nodiscard]] bool save(const Manifest& m, const std::filesystem::path& file, std::string* error = nullptr)`: Writes toJson(m) to `file`; false and why when it can't.
- `[[nodiscard]] bool load(const std::filesystem::path& file, Manifest& out, std::string* error = nullptr)`: Reads `file` with fromJson; false and why when it can't.
- `struct Report`: What a check found: the seal, the signature, and files changed, missing or added.
- `bool ok() const`: True when the seal and signature are fine and no file changed.
- `std::string summary() const`: one line for logs
- `Report verify(const std::filesystem::path& root, const PublicKey& publicKey)`: Loads <root>/khy.seal, checks its signature with `publicKey`, then every file under `root` against it. Never throws.
- `std::string toHex(const uint8_t* data, size_t size)`: Bytes as hex text.
- `std::string toHex(const std::array<uint8_t, N>& a)`: A fixed array as hex text.
- `[[nodiscard]] bool fromHex(const std::string& hex, uint8_t* out, size_t size)`: False when `hex` isn't exactly 2*N hex digits.
- `bool fromHex(const std::string& hex, std::array<uint8_t, N>& out)`: into an array
