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

#include "kke/net/NetSession.h"
#include "kke/net/SecureTransport.h"
#include "kke/net/WebSocketTransport.h"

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
    double startedAt = 0.0, connectedAt = 0.0;
    bool finished = false;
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
    g_probe->client->disconnect();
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
    if (p.connectedAt > 0.0 && t - p.connectedAt > 3.0) {
        size_t withState = 0;
        for (const auto& r : p.client->players(t)) withState += r.hasState ? 1 : 0;
        char line[160];
        std::snprintf(line, sizeof line, "PROBE OK players=%zu id=%u", withState, p.client->playerId());
        finish(line);
        return;
    }
    if (age > 15.0) finish("PROBE FAIL no connection in 15 s (" + p.client->statusText() + ")");
}

} // namespace

int main() {
    static Probe probe;
    g_probe = &probe;
    probe.secure = std::make_unique<kke::net::SecureTransport>(probe.ws);
    kke::net::NetConfig config;
    config.gameId = query("game", "kke");
    probe.client = std::make_unique<kke::net::NetClient>(*probe.secure, config);
    const std::string url = query("url", "ws://127.0.0.1:27960/");
    std::string error;
    probe.startedAt = seconds();
    if (!probe.client->connect(url, 27960, query("name", "Browser"), "", &error)) {
        std::printf("PROBE FAIL %s\n", error.c_str());
        return 1;
    }
    std::printf("connecting to %s\n", url.c_str());
    emscripten_set_main_loop(frame, 0, false);
    return 0;
}
