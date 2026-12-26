# khy/server/CrashUploader.h

Sends crash report files to a khy_server with the "crashes" role over a connected NetClient, a few parts a frame (docs/CRASH_REPORTS.md). One file at a time; update() moves it along and says when everything queued is done.

- `class CrashSender`: Sends crash report files to a khy_server with the "crashes" role over a connected NetClient, a few parts a frame (docs/CRASH_REPORTS.md). One file at a time; update() moves it along and says when everything queued is done.
- `void hook()`: Takes the client's onEvent: the server's answers come through it.
- `void queue(const std::string& fileName, const std::string& contents)`: Adds a report file to send after the ones already queued.
- `bool update(double now)`: False while files are being sent or waited on.
- `bool idle() const`: nothing queued or on the way
- `int stored() const`: files the server kept
- `int refused() const`: files refused (too big, or by the server)
- `const std::string& lastError() const`: why the last one was refused
- `crash::Uploader crashServerUploader(const std::string& address, const std::string& gameId, const std::string& password = {}, double timeoutSeconds = 120.0)`: For khy::crash::setUploader: each call connects to `address` ("host:port") as a player of `gameId`, sends the one file and waits for the server's word (`timeoutSeconds` at most). True when the server stored it. Only built with KHY_ENABLE_NET (not in a browser); without it the uploader always says no.
