# khy/net/SecureTransport.h

Encryption for every connection (docs/NETWORKING.md "Encryption", issue #44): an ITransport that wraps another (ENet, loopback) and encrypts everything the game sends, so nobody on the path (a café's Wi-Fi, a relay, the ISP) can read or change a player's password, chat, voice or moves.

- `struct ServerIdentity`: A server's long-term key pair (X25519). khy_server keeps one in saveDir/server.key; a game hosting makes a new one each time.
- `static bool generate(ServerIdentity& out, std::string* error = nullptr)`: From the OS's secure random source; false when there is none.
- `static ServerIdentity fromSecret(const std::array<uint8_t, 32>& secret)`: The pair for `secret` (the public key worked out from it).
- `[[nodiscard]] static bool loadOrCreate(const std::string& path, ServerIdentity& out, std::string* error = nullptr)`: Loads the key in `path` (64 hex characters), or makes one there (owner-only permissions) when the file doesn't exist.
- `std::string fingerprint() const`: Short form to compare by eye: "3f9a-c2e1-77b0-19d4".
- `std::string fingerprint(const std::array<uint8_t, 32>& publicKey)`: A short text that identifies a public key.
- `class SecureTransport : public ITransport`: A transport that encrypts everything sent through another one.
- `void setIdentity(const ServerIdentity& id)`: Server: who we are (without one, host() makes a throwaway identity).
- `const ServerIdentity& identity() const`: Server: the identity in use.
- `void expectServerKey(const std::optional<std::array<uint8_t, 32>>& key)`: Client: the next connect() only accepts a server with this key (nullopt: any key).
- `[[nodiscard]] std::optional<std::array<uint8_t, 32>> serverKey(PeerId peer) const`: Client: the key of the server we're connected to (after Connected).
- `const std::string& failure() const`: Why the last connection failed at this layer ("" = it didn't).
- `size_t rejectedPackets() const`: failed checks (tampered, replayed, junk)
- `size_t failedHandshakes() const`: Peers dropped for a failed handshake.
- `size_t dataBeforeHello() const`: Encrypted data packets a joining side got while waiting for the server's hello, and set aside (a session the host still holds for an earlier run of this game on the same computer and port: it ends when the host times it out).
