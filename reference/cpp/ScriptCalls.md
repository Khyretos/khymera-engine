# khy/ScriptCalls.h

net.call / net.handle (docs/SCRIPTING.md "Calls"): a player's script asks the server something and gets an answer, the way SpacetimeDB's reducers answer (docs/NETWORKING.md "Calls"). net.send stays for fire-and-forget.

- `class ScriptCalls`: Calls from a player's script to the server (net.call) and the handlers that answer them.
- `enum class Status : uint8_t`: How a call ended: fine, refused, no handler, failed or busy.
- `struct Call`: Wire format, a game event's payload: call   id (u32, little endian), name, 0, value (ScriptVM::encodeValue) reply  id (u32, little endian), status (u8), value (the answer, or the reason as a string)
- `struct Reply`: The server's answer to a call: its id, status and value.
- `static std::vector<uint8_t> encodeCall(const Call& c)`: A call as bytes.
- `static std::vector<uint8_t> encodeReply(const Reply& r)`: A reply as bytes.
- `[[nodiscard]] static std::optional<Call> decodeCall(const std::vector<uint8_t>& bytes)`: nullopt: malformed (they come off the network).
- `[[nodiscard]] static std::optional<Reply> decodeReply(const std::vector<uint8_t>& bytes)`: as decodeCall, for a reply
- `struct Link`: How this machine reaches the others; unset parts are absent.
- `std::function<bool()> serves`: calls run here (server, host, offline)
- `std::function<bool(const std::vector<uint8_t>&)> sendCall`: to the server; false: not connected
- `std::function<void(int player, const std::vector<uint8_t>&)> sendReply`: to the player that called
- `std::function<int()> localPlayer`: `from` for a call made here
- `std::function<bool(const std::function<bool()>&)> atomically`: Runs a handler (the function returns true when the call succeeded); false from either undoes it. Unset: just runs it.
- `void bind()`: net.call, net.handle
- `void callReceived(int fromPlayer, const std::vector<uint8_t>& payload)`: From the network (the owner routes the event kinds here).
- `void replyReceived(const std::vector<uint8_t>& payload)`: kept only while its call still waits
- `void update(double now)`: Runs waiting calls, delivers answers, times out old calls. `now` in seconds, monotonic.
- `void disconnected(const std::string& why)`: The connection went: every waiting call answers false, `why`.
- `void release(const std::string& source)`: A script was unloaded: its handlers and waiting callbacks go.
- `std::function<void(const std::string& line)> warn`: Called with a warning line.
- `size_t waiting() const`: How many calls are waiting.
- `size_t handlers() const`: How many handlers are set.
