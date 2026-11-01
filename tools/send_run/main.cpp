// kke_send_run host:port board run.kkereplay [--name N] [--game ID] [--password X] [--wait S]
//
// Joins a kke_server like a player, sends the replay to a verified board
// (kEventRunUpload) and prints what the server says: queued, then verified
// with the score and place, or rejected and why. Exit code 0 verified,
// 1 rejected, 2 refused or no answer, 3 bad arguments.

#include "kke/net/EnetTransport.h"
#include "kke/net/NetSession.h"
#include "kke/net/SecureTransport.h"
#include "kke/server/Leaderboard.h"
#include "kke/server/ServerConfig.h"
#include "kke/server/ServerFiles.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>
#include <thread>
#include <vector>

using namespace kke;

int main(int argc, char** argv) {
    std::vector<std::string> pos;
    std::string name = "runner", game = "kke", password;
    double wait = 600.0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--name") name = next();
        else if (a == "--game") game = next();
        else if (a == "--password") password = next();
        else if (a == "--wait") wait = std::atof(next().c_str());
        else if (a == "--help" || a == "-h") pos.clear(), pos.resize(9);
        else pos.push_back(a);
    }
    std::string host;
    uint16_t port = 0;
    if (pos.size() != 3 || !server::splitHostPort(pos[0], host, port)) {
        std::fprintf(stderr, "usage: kke_send_run host:port board run.kkereplay [--name N] [--game ID] [--password X] [--wait seconds]\n");
        return 3;
    }
    const std::string board = pos[1];
    std::string text;
    if (!server::readFile(pos[2], text)) {
        std::fprintf(stderr, "can't read %s\n", pos[2].c_str());
        return 3;
    }

    net::EnetTransport udp;
    net::SecureTransport secure(udp);
    net::NetConfig nc;
    nc.gameId = game;
    nc.password = password;
    net::NetClient client(secure, nc);
    std::deque<server::RunResult> results;
    client.onEvent = [&](const net::GameEventMsg& e) {
        if (e.kind != server::kEventRunResult) return;
        if (auto r = server::decodeRunResult(e.payload); r && r->board == board) results.push_back(*r);
    };
    std::string error;
    if (!client.connect(host, port, name, "", &error)) {
        std::fprintf(stderr, "can't connect: %s\n", error.c_str());
        return 2;
    }
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    auto seconds = [&] { return std::chrono::duration<double>(clock::now() - start).count(); };
    const uint32_t upload = static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count() & 0x7FFFFFFF) | 1u;
    std::vector<server::RunUpload> parts = server::splitRun(board, upload, text);
    size_t sent = 0;
    double sendStart = -1;
    bool queued = false;
    while (seconds() < wait) {
        client.update(seconds());
        if (client.status() == net::NetClient::Status::Rejected || client.status() == net::NetClient::Status::Disconnected) {
            std::fprintf(stderr, "the server turned us away: %s\n", client.statusText().c_str());
            return 2;
        }
        if (client.status() == net::NetClient::Status::Connected && sent < parts.size()) {
            // kRunPartsPerSecond: a server drops a player's events past 60 a second.
            const size_t due = static_cast<size_t>((seconds() - sendStart) * server::kRunPartsPerSecond) + 1;
            if (sendStart < 0) sendStart = seconds();
            while (sent < parts.size() && sent < due) client.sendEvent(server::kEventRunUpload, server::encode(parts[sent++]));
            if (sent == parts.size()) std::printf("sent %zu KB in %zu part(s)\n", text.size() / 1024, parts.size());
        }
        while (!results.empty()) {
            const server::RunResult r = results.front();
            results.pop_front();
            switch (r.status) {
            case server::RunResult::Status::Queued:
                queued = true;
                std::printf("queued: the server is verifying the run\n");
                break;
            case server::RunResult::Status::Verified:
                std::printf("verified: %d on %s, place %u\n", r.score, board.c_str(), r.rank);
                client.disconnect();
                return 0;
            case server::RunResult::Status::Rejected:
                std::printf("rejected: %s\n", r.reason.c_str());
                client.disconnect();
                return 1;
            case server::RunResult::Status::Refused:
                std::printf("refused: %s\n", r.reason.c_str());
                client.disconnect();
                return 2;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    std::fprintf(stderr, "%s after %.0f s\n", queued ? "no verdict yet" : "no answer", wait);
    client.disconnect();
    return 2;
}
