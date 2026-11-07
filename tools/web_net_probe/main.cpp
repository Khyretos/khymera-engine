// web_net_probe: the engine's online code in a browser, joining a game on
// a PC or a kke_server through WebSocket (cross-play, docs/WEB.md "Online
// play"). Built only by the web preset; tools/web_net_probe/run_probe.py
// serves it and opens it in headless Chromium.
//
//   web_net_probe.html?url=ws://127.0.0.1:27960/&name=Browser
//
// It joins, walks in a small circle for a few seconds, and writes one line
// to the console, the page title and a POST to /result (run_probe.py
// waits for that):
//   PROBE OK players=2 id=3   (players: the others it sees moving)
//   PROBE FAIL <why>
//
// With &directory=ws://host:27950/ it first asks that directory for the
// server list over WebSocket (a browser has no UDP), joins the first
// server there that takes browser players, and the line ends with
// "listed=N via=<server name>".
//
// Voice chat (&voice=send or &voice=listen): the sender opens the browser's
// microphone (kke::WebMicInput; run_probe.py gives Chromium a fake one, a
// beep), encodes it with Opus and sends it; the listener decodes what the
// server passes on. Their lines end with "mic=<samples> sent=<frames>" and
// "heard=<frames> level=<rms>".

#include "kke/net/NetSession.h"
#include "kke/net/SecureTransport.h"
#include "kke/net/WebSocketTransport.h"
#include "kke/server/DirectoryWeb.h"
#if KKE_ENABLE_VOICE
#include "kke/modules/WebMicInput.h"
#include "kke/voice/VoiceCodec.h"
#endif

#include <emscripten/emscripten.h>
#include <emscripten/val.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace {

struct Probe {
    kke::net::WebSocketTransport ws;
    std::unique_ptr<kke::net::SecureTransport> secure;
    std::unique_ptr<kke::net::NetClient> client;
    std::unique_ptr<kke::server::DirectoryWebBrowser> directory; // while asking for the list
    std::string listedNote;
    std::string voiceMode; // "", "send", "listen"
#if KKE_ENABLE_VOICE
    kke::WebMicInput mic;
    kke::voice::VoiceEncoder encoder;
    kke::voice::VoiceDecoder decoder;
    std::vector<float> pending;
    size_t micSamples = 0, sent = 0, heard = 0;
    double sumSquares = 0.0;
    size_t decodedSamples = 0;
    uint16_t seq = 0;
#endif
    double startedAt = 0.0, connectedAt = 0.0;
    bool finished = false, joining = false;
};
Probe* g_probe = nullptr;

std::string query(const char* key, const char* fallback) {
    const emscripten::val params = emscripten::val::global("URLSearchParams").new_(emscripten::val::global("location")["search"]);
    const emscripten::val v = params.call<emscripten::val>("get", std::string(key));
    return v.isNull() ? std::string(fallback) : v.as<std::string>();
}

double seconds() { return emscripten_get_now() / 1000.0; }

void finish(const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
    emscripten::val::global("document").set("title", line);
    emscripten::val init = emscripten::val::object();
    init.set("method", std::string("POST"));
    init.set("body", line);
    emscripten::val::global("fetch")(std::string("result"), init); // run_probe.py's server takes it
    g_probe->finished = true;
    if (g_probe->joining) g_probe->client->disconnect();
}

bool join(const std::string& url, uint16_t port) {
    std::string error;
    if (!g_probe->client->connect(url, port, query("name", "Browser"), "", &error)) {
        finish("PROBE FAIL " + error);
        return false;
    }
    g_probe->joining = true;
    std::printf("connecting to %s\n", url.c_str());
    return true;
}

void frame() {
    Probe& p = *g_probe;
    if (p.finished) {
        std::vector<kke::net::NetEvent> ignored;
        p.secure->poll(ignored); // the goodbye goes out
        return;
    }
    const double t = seconds();
    const double age = t - p.startedAt;
    if (p.directory) {
        // Step 1: the server list, over WebSocket.
        p.directory->update();
        if (!p.directory->done()) {
            if (age > 15.0) finish("PROBE FAIL the directory didn't answer in 15 s");
            return;
        }
        const auto servers = p.directory->servers();
        const std::string why = p.directory->error();
        p.directory.reset();
        if (!why.empty()) {
            finish("PROBE FAIL directory: " + why);
            return;
        }
        std::printf("the directory lists %zu server(s)\n", servers.size());
        for (const auto& e : servers) {
            std::printf("  %s  %u/%u  %s:%u%s\n", e.name.c_str(), e.players, e.maxPlayers, e.address.c_str(), e.port, e.browsers ? "" : "  (no browser players)");
            if (e.browsers && !p.joining) {
                p.listedNote = " listed=" + std::to_string(servers.size()) + " via=" + e.name;
                join(e.address, e.port);
            }
        }
        if (!p.joining) finish("PROBE FAIL no server in the list takes browser players");
        return;
    }
    if (!p.joining) return;
    kke::net::NetPlayerState me;
    me.position = glm::vec3(std::cos(age) * 2.0f, 0.0f, std::sin(age) * 2.0f);
    p.client->setLocalState(me);
    p.client->update(t);
    using S = kke::net::NetClient::Status;
    if (p.client->status() == S::Rejected || p.client->status() == S::Disconnected) {
        finish("PROBE FAIL " + p.client->statusText());
        return;
    }
    if (p.client->status() == S::Connected && p.connectedAt == 0.0) {
        p.connectedAt = t;
        std::printf("joined as player %u\n", p.client->playerId());
    }
#if KKE_ENABLE_VOICE
    if (p.voiceMode == "send" && p.connectedAt > 0.0) {
        p.mic.drain([&](const float* x, size_t n) {
            p.micSamples += n;
            p.pending.insert(p.pending.end(), x, x + n);
        });
        while (p.pending.size() >= kke::voice::kFrameSamples) {
            const auto frame = p.encoder.encode(p.pending.data());
            p.pending.erase(p.pending.begin(), p.pending.begin() + kke::voice::kFrameSamples);
            if (!frame.empty()) {
                p.client->sendVoice(kke::net::VoiceChannel::All, p.seq++, frame);
                ++p.sent;
            }
        }
    }
#endif
    const double runFor = p.voiceMode.empty() ? 3.0 : 8.0;
    if (p.connectedAt > 0.0 && t - p.connectedAt > runFor) {
        size_t withState = 0;
        for (const auto& r : p.client->players(t)) withState += r.hasState ? 1 : 0;
        char line[200];
        std::snprintf(line, sizeof line, "PROBE OK players=%zu id=%u", withState, p.client->playerId());
        std::string voice;
#if KKE_ENABLE_VOICE
        char v[120] = {};
        if (p.voiceMode == "send") std::snprintf(v, sizeof v, " mic=%zu sent=%zu (%s)", p.micSamples, p.sent, p.mic.state().c_str());
        if (p.voiceMode == "listen")
            std::snprintf(v, sizeof v, " heard=%zu level=%.3f", p.heard, p.decodedSamples ? std::sqrt(p.sumSquares / double(p.decodedSamples)) : 0.0);
        voice = v;
#endif
        finish(line + p.listedNote + voice);
        return;
    }
    if (age > 15.0 + runFor) finish("PROBE FAIL no connection in 15 s (" + p.client->statusText() + ")");
}

} // namespace

int main() {
    static Probe probe;
    g_probe = &probe;
    probe.secure = std::make_unique<kke::net::SecureTransport>(probe.ws);
    kke::net::NetConfig config;
    config.gameId = query("game", "kke");
    probe.client = std::make_unique<kke::net::NetClient>(*probe.secure, config);
    probe.startedAt = seconds();
    probe.voiceMode = query("voice", "");
#if KKE_ENABLE_VOICE
    if (probe.voiceMode == "send") {
        std::string error;
        if (!probe.mic.start(kke::voice::kSampleRate, &error)) {
            std::printf("PROBE FAIL microphone: %s\n", error.c_str());
            return 1;
        }
    } else if (probe.voiceMode == "listen") {
        probe.client->onVoice = [](const kke::net::VoiceMsg& m) {
            float out[kke::voice::kFrameSamples];
            if (!g_probe->decoder.decode(m.data, out)) return;
            ++g_probe->heard;
            for (float x : out) g_probe->sumSquares += double(x) * x;
            g_probe->decodedSamples += kke::voice::kFrameSamples;
        };
    }
#else
    if (!probe.voiceMode.empty()) {
        std::printf("PROBE FAIL this web build has no voice chat (KKE_ENABLE_VOICE)\n");
        return 1;
    }
#endif
    if (const std::string dir = query("directory", ""); !dir.empty()) {
        probe.directory = std::make_unique<kke::server::DirectoryWebBrowser>();
        std::string error;
        if (!probe.directory->query(dir, 27950, config.gameId, &error)) {
            std::printf("PROBE FAIL directory: %s\n", error.c_str());
            return 1;
        }
        std::printf("asking %s for the server list\n", dir.c_str());
    } else if (!join(query("url", "ws://127.0.0.1:27960/"), 27960)) {
        return 1;
    }
    emscripten_set_main_loop(frame, 0, false);
    return 0;
}
