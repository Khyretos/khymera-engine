# khy/net/WebSocketTransport.h

WebSocket (RFC 6455) pieces that need no socket: the handshake's key, the frame format, a frame reader that takes bytes as they arrive. The transport below uses them; the tests check them against the RFC.

- `std::array<uint8_t, 20> sha1(const void* data, size_t size)`: The SHA-1 hash of bytes.
- `std::string base64(const uint8_t* data, size_t size)`: Bytes as base64 text.
- `std::string acceptKey(const std::string& clientKey)`: Sec-WebSocket-Accept for a client's Sec-WebSocket-Key (RFC 6455 4.2.2).
- `enum class Opcode : uint8_t`: The kind of WebSocket message.
- `void encodeFrame(std::vector<uint8_t>& out, Opcode op, const uint8_t* payload, size_t size, bool mask, uint32_t maskKey = 0)`: Appends one whole (FIN) frame. Clients mask what they send (RFC 6455 5.3), servers never do.
- `struct Message`: One WebSocket message: its kind and bytes.
- `class FrameReader`: Feed it bytes in any slices; it hands back whole messages. A server's reader requires masked frames and a client's unmasked ones; anything that breaks the RFC (or a message over maxMessage) makes feed() fail, and the connection should then be closed.
- `bool feed(const uint8_t* data, size_t size, std::vector<Message>& out, std::string* error = nullptr)`: Feeds bytes in; adds the whole messages to `out`; false (with a reason) when the data is wrong.
- `std::string headerValue(const std::string& head, const std::string& name)`: The value of an HTTP header (case-insensitive name), trimmed; "" if absent.
- `bool headerHasToken(const std::string& value, const std::string& token)`: True when a comma-separated header value holds `token` (case-insensitive).
- `std::string urlFor(const std::string& address, uint16_t port, bool secureByDefault)`: "ws://host:port/path" (or wss://) from what a player typed: a URL stays as it is, an address gets the scheme and port. secureByDefault picks wss for a bare address (a page served over https may only open wss).
- `bool isUrl(const std::string& address)`: True for "ws://..." and "wss://..." (any case).
- `class WebSocketTransport : public ITransport`: The desktop build hosts (plain ws://, on a TCP port) and connects (to another desktop, or to a server behind a TLS proxy). The web build only connects, through the browser's own WebSocket (wss:// works there). A host can't take wss:// itself: put a TLS proxy (Caddy, nginx) in front of a dedicated server for pages served over https (SERVER_HOSTING.md).
- `std::string requestPath(PeerId peer) const`: The path a connecting peer asked for ("/" or "/join/K7MQ2P/khy"): a relay reads a browser's join code from it. Host side only.
- `static bool pageIsSecure()`: True when this build runs in a page served over https (then only wss:// opens).
- `static bool canHost()`: True where this build can host (the desktop; never in a browser).
- `class MultiTransport : public ITransport`: Several transports as one: a host listens on all of them (ENet for PCs and phones, WebSocket for browsers) and the game sees one set of peers. connect() goes through the first member whose `claims` says yes (or the first member). Member 0 is the primary: host() fails only when it fails; another member that can't open is left out and named in warnings().
- `struct Member`: One transport and which addresses its connect() takes.
- `std::function<bool(const std::string& address)> claims`: empty: claims nothing
- `const std::vector<std::string>& warnings() const`: Members that couldn't host, with why ("WebSocket: port 27960 is taken").
- `int memberOf(PeerId peer) const`: Which member a peer came through (0 = the primary); -1 if unknown.
- `ITransport& member(size_t i)`: Member `i` (0 .. memberCount() - 1).
- `size_t memberCount() const`: How many transports it holds.
