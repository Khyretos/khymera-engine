#pragma once

// The replay's "net" stream as a TapeIo (khy/net/TapeTransport.h): while
// a replay plays and holds that stream, a reader (play the recording, no
// network); otherwise a writer (record this session). NetModule uses it,
// and so does a game that runs its own connection (RollbackOnlineConfig::tape).
// docs/DETERMINISM.md "Online games".

#include "khy/Application.h"
#include "khy/net/TapeTransport.h"

#include <string>

namespace khy::net {

inline constexpr const char* kReplayNetStream = "net";

// Makes the tape for the replay's network stream.
inline TapeIo replayTapeIo(Application& app, const std::string& stream = kReplayNetStream) {
    TapeIo io;
    Application* a = &app;
    if (app.replayHasData(stream)) {
        io.next = [a, stream] { return a->replayData(stream); };
        io.take = [a, stream] { a->takeReplayData(stream); };
    } else {
        io.recording = [a] { return a->recordingReplayData(); };
        io.write = [a, stream](const std::string& line) { a->recordReplayData(stream, line); };
    }
    return io;
}

} // namespace khy::net
