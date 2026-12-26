# khy/net/ReplayTape.h

The replay's "net" stream as a TapeIo (khy/net/TapeTransport.h): while a replay plays and holds that stream, a reader (play the recording, no network); otherwise a writer (record this session). NetModule uses it, and so does a game that runs its own connection (RollbackOnlineConfig::tape). docs/DETERMINISM.md "Online games".

- `inline TapeIo replayTapeIo(Application& app, const std::string& stream = kReplayNetStream)`: Makes the tape for the replay's network stream.
