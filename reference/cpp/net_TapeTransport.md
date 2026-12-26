# khy/net/TapeTransport.h

Replays of online games (ENG-F54, docs/DETERMINISM.md "Online games").

- `struct TapeIo`: Where a TapeTransport's lines go, or come from: the replay (NetModule wires it to Application), or a vector in a test.
- `std::function<bool()> recording`: recording: write lines now (null: always)
- `std::function<void(const std::string&)> write`: recording
- `std::function<void()> take`: playing: move past it
- `class TapeTransport : public ITransport`: A transport that records the network to a tape or plays one back.
- `bool playing() const`: True while a tape plays.
- `const std::string& mismatch() const`: Playing: the game asked for something the tape doesn't hold where it asked (it took another path than the recording). The first one, or "".
- `static std::string eventLine(uint64_t poll, const NetEvent& e)`: The line formats, for tests and tools.
- `[[nodiscard]] static std::optional<NetEvent> parseEventLine(const std::string& line, uint64_t& poll)`: nullopt for a line that isn't an event line.
- `static std::string base64(const uint8_t* data, size_t size)`: "-" for no bytes
- `static bool unbase64(const std::string& text, std::vector<uint8_t>& out)`: false: not base64
