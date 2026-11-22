// kke_send_run host:port board run.kkereplay [--name N] [--game ID] [--password X] [--wait S]
//
// Joins a kke_server like a player, sends the replay to a verified board
// (kEventRunUpload) and prints what the server says: queued, then verified
// with the score and place, or rejected and why. Exit code 0 verified,
// 1 rejected, 2 refused or no answer, 3 bad arguments.

#include "kke/server/RunSender.h"
#include "kke/Parse.h"
#include "kke/server/ServerConfig.h"
#include "kke/server/ServerFiles.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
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
        else if (a == "--wait") wait = kke::toDouble(next().c_str());
        else if (a == "--help" || a == "-h") pos.clear(), pos.resize(9);
        else pos.push_back(a);
    }
    std::string host;
    uint16_t port = 0;
    if (pos.size() != 3 || !server::splitHostPort(pos[0], host, port)) { // host:port, always, by hand
        std::fprintf(stderr, "usage: kke_send_run host:port board run.kkereplay [--name N] [--game ID] [--password X] [--wait seconds]\n");
        return 3;
    }
    const std::string board = pos[1];
    std::string text;
    if (!server::readFile(pos[2], text)) {
        std::fprintf(stderr, "can't read %s\n", pos[2].c_str());
        return 3;
    }

    server::RunSender sender;
    sender.verifyTimeout = wait;
    sender.password = password;
    std::string error;
    if (!sender.start(pos[0], game, name, board, text, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    auto seconds = [&] { return std::chrono::duration<double>(clock::now() - start).count(); };
    server::RunSender::State shown = server::RunSender::State::Idle;
    while (sender.busy()) {
        sender.update(seconds());
        if (sender.state() != shown && (sender.state() == server::RunSender::State::Verifying)) std::printf("sent %zu KB; %s\n", text.size() / 1024, sender.statusText().c_str());
        shown = sender.state();
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    const server::RunResult& r = sender.result();
    switch (sender.state()) {
    case server::RunSender::State::Verified: std::printf("verified: %d on %s, place %u\n", r.score, board.c_str(), r.rank); return 0;
    case server::RunSender::State::Rejected: std::printf("rejected: %s\n", r.reason.c_str()); return 1;
    default: std::printf("%s\n", sender.statusText().c_str()); return 2;
    }
}
