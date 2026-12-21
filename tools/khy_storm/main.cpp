// khy_storm: the network storm test (row 80, docs/NETWORKING.md "Storm test").
//
//   ./khy_storm serve --servers 4 --players 250 --seconds 300 --report serve.jsonl
//   ./khy_storm bots  --to game.example.org --servers 4 --count 1000 --join-rate 100 --report bots.jsonl
//   ./khy_storm bad   --to game.example.org --servers 4 --flood 50 --junk 500 --badmsg 20 --slow 50 --spam 8 --report bad.jsonl
//
// serve: hosts game servers (DedicatedServer, the same as khy_server) on
//        consecutive UDP ports, each on its own thread, and reports each
//        one's milliseconds per tick against its budget.
// bots:  headless players that walk, run, jump and play animation states
//        (khy::net::stormBotState), spread over the servers' ports,
//        encrypted like real players; reports bytes per player, round
//        trip, loss, refusals and drops.
// bad:   bad traffic: connections that never finish their handshake
//        (flood), raw junk datagrams (junk), encrypted connections that
//        send garbage messages (badmsg), players that read their
//        socket only every few seconds (slow), and players that say a
//        proper hello and then send far more valid packets than a player
//        may (spam: the server's flood guard, NetServer::floodDropped).
//
// Every option also comes from KHY_STORM_<OPTION> (--join-rate =
// KHY_STORM_JOIN_RATE); a flag wins. Reports carry no addresses.

#include "khy/net/EnetTransport.h"
#include "khy/net/NetSession.h"
#include "khy/net/SecureTransport.h"
#include "khy/net/Storm.h"
#include "khy/server/DedicatedServer.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <sys/resource.h>
#endif

namespace {

using namespace khy;
using Clock = std::chrono::steady_clock;

std::atomic<bool> g_stop{ false };
extern "C" void onSignal(int) { g_stop = true; }

// --name value pairs, with KHY_STORM_NAME from the environment under them.
class Options {
public:
    Options(const std::vector<std::string>& args, std::vector<std::string>& errors) {
        for (size_t i = 0; i < args.size(); ++i) {
            if (args[i].rfind("--", 0) != 0) {
                errors.push_back("unexpected '" + args[i] + "'");
                continue;
            }
            const std::string key = args[i].substr(2);
            if (i + 1 >= args.size()) {
                errors.push_back("--" + key + " needs a value");
                break;
            }
            m_values[key] = args[++i];
        }
    }
    std::string text(const std::string& key, const std::string& fallback) const {
        m_known.push_back(key);
        if (auto it = m_values.find(key); it != m_values.end()) return it->second;
        std::string env = "KHY_STORM_";
        for (char c : key) env += c == '-' ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (const char* v = std::getenv(env.c_str()); v && *v) return v;
        return fallback;
    }
    double number(const std::string& key, double fallback, double lo, double hi, std::vector<std::string>& errors) const {
        const std::string s = text(key, "");
        if (s.empty()) return fallback;
        char* end = nullptr;
        const double v = std::strtod(s.c_str(), &end);
        if (end == s.c_str() || *end || v < lo || v > hi) {
            errors.push_back("--" + key + " must be a number from " + std::to_string(lo) + " to " + std::to_string(hi));
            return fallback;
        }
        return v;
    }
    // Flags given that no mode read: typing mistakes.
    std::vector<std::string> unknown() const {
        std::vector<std::string> out;
        for (const auto& [k, v] : m_values)
            if (std::find(m_known.begin(), m_known.end(), k) == m_known.end()) out.push_back("--" + k);
        return out;
    }

private:
    std::map<std::string, std::string> m_values;
    mutable std::vector<std::string> m_known;
};

const char* kUsage =
    "khy_storm serve|bots|bad [options]   (docs/NETWORKING.md \"Storm test\")\n"
    "  common: --seconds S (0 = until Ctrl+C) --window S (report every S, 5) --report FILE (JSON lines) --label TEXT\n"
    "          --servers K (ports port..port+K-1, 1) --port P (27960) --game ID (khy) --password TEXT\n"
    "  serve:  --players N per server (1..254, 254) --tick HZ (60) --save DIR (storm-save) --verbose 1\n"
    "          --interest METRES (0 = off) --deltas 1 (row 81: nearby players only, players as changes)\n"
    "  bots:   --to HOST --count N (100) --join-rate N/s (50) --threads T (4) --hz HZ (30) --extra BYTES (0..32)\n"
    "          --area METRES (120) --seed N (1)\n"
    "  bad:    --to HOST --flood N/s --flood-hold S (8) --junk N/s --badmsg N --badmsg-rate N/s (20) --slow N --slow-every S (3)\n"
    "          --spam N --spam-rate N/s (3000)\n"
    "  Each option can also be set as KHY_STORM_<OPTION> (--join-rate: KHY_STORM_JOIN_RATE).\n";

// Report lines go to stdout (the short form) and the --report file (JSON).
class Reporter {
public:
    Reporter(const std::string& path, std::string label) : m_label(std::move(label)) {
        if (!path.empty()) m_file.open(path, std::ios::app);
    }
    bool ok(const std::string& path) const { return path.empty() || m_file.is_open(); }
    void line(const std::string& text, const std::string& json) {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::cout << text << '\n' << std::flush;
        if (m_file.is_open() && !json.empty()) m_file << json << '\n' << std::flush; // log lines go to the console only
    }
    const std::string& label() const { return m_label; }

private:
    std::mutex m_mutex;
    std::ofstream m_file;
    std::string m_label;
};

double seconds(Clock::time_point from) { return std::chrono::duration<double>(Clock::now() - from).count(); }

void raiseFileLimit() {
#if !defined(_WIN32)
    // A socket per bot: thousands of them want more than the usual 1024 descriptors.
    rlimit rl{};
    if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur < rl.rlim_max) {
        rl.rlim_cur = rl.rlim_max;
        setrlimit(RLIMIT_NOFILE, &rl);
    }
    if (getrlimit(RLIMIT_NOFILE, &rl) == 0)
        std::cout << "open files allowed: " << rl.rlim_cur << " (each bot needs one; raise the hard limit with ulimit -Hn)\n";
#endif
}

// --------------------------------------------------------------- serve

int serve(const Options& o, std::vector<std::string>& errors) {
    const int servers = static_cast<int>(o.number("servers", 1, 1, 256, errors));
    const int port = static_cast<int>(o.number("port", 27960, 1, 65535 - 256, errors));
    const int players = static_cast<int>(o.number("players", double(net::kMaxPlayers), 1, double(net::kMaxPlayers), errors));
    const int tick = static_cast<int>(o.number("tick", 60, 1, 240, errors));
    const double runFor = o.number("seconds", 0, 0, 86400, errors);
    const double window = o.number("window", 5, 0.5, 3600, errors);
    const std::string saveRoot = o.text("save", "storm-save");
    const std::string game = o.text("game", "khy"), password = o.text("password", "");
    const bool verbose = o.text("verbose", "0") != "0";
    // Row 81's savers, for the before/after ladder: the same run with and without them.
    const int interest = static_cast<int>(o.number("interest", 0, 0, 10000, errors));
    const bool deltas = o.text("deltas", "0") != "0";
    const std::string reportPath = o.text("report", "");
    Reporter report(reportPath, o.text("label", "serve"));
    for (const std::string& u : o.unknown()) errors.push_back("serve doesn't know " + u);
    if (!report.ok(reportPath)) errors.push_back("can't write " + reportPath);
    if (!errors.empty()) return 2;
    raiseFileLimit();

    const auto start = Clock::now();
    std::vector<std::thread> threads;
    std::atomic<int> failed{ 0 };
    std::mutex startMutex;
    threads.reserve(size_t(servers));
    for (int i = 0; i < servers; ++i) {
        threads.emplace_back([&, i] {
            server::ServerConfig c;
            c.name = "storm " + std::to_string(i);
            c.game = game;
            c.password = password;
            c.port = static_cast<uint16_t>(port + i);
            c.maxPlayers = static_cast<uint16_t>(players);
            c.tickRate = static_cast<uint16_t>(tick);
            c.roles = { "players" };
            c.browsers = false;
            c.saveDir = (std::filesystem::path(saveRoot) / ("server-" + std::to_string(i))).string();
            c.backups = 0;
            c.interestRadius = static_cast<uint16_t>(interest);
            c.playerDeltas = deltas;
            net::EnetTransport transport;
            server::DedicatedServer srv(c, transport);
            srv.log = [&, i](const std::string& s) {
                if (verbose) report.line("server " + std::to_string(i) + ": " + s, "");
            };
            srv.warn = [&, i](const std::string& s) { report.line("server " + std::to_string(i) + " warning: " + s, ""); };
            std::vector<std::string> errs;
            bool started = false;
            {
                std::lock_guard<std::mutex> lock(startMutex); // one at a time: start() opens files and keys
                started = srv.start(errs);
            }
            if (!started) {
                for (const std::string& e : errs) report.line("server " + std::to_string(i) + " not started: " + e, "");
                ++failed;
                return;
            }
            net::TickMeter meter(1000.0 / tick);
            const auto step = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / tick));
            auto next = Clock::now();
            double nextReport = window;
            while (!g_stop && (runFor <= 0 || seconds(start) < runFor)) {
                const auto t0 = Clock::now();
                srv.update(seconds(start));
                meter.add(std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
                const double now = seconds(start);
                if (now >= nextReport) {
                    nextReport += window;
                    net::StormServerWindow w;
                    w.server = i;
                    if (net::NetServer* g = srv.game()) {
                        w.players = g->clientCount();
                        w.badPackets = g->badPackets();
                        w.refusedMoves = g->refusedMoves();
                        w.corrections = g->corrections();
                        w.floodDropped = g->floodDropped();
                    }
                    w.ticks = meter.take();
                    report.line(net::stormServerText(w), net::stormServerJson(report.label(), now, w));
                }
                next += step;
                const auto after = Clock::now();
                if (next < after) next = after; // behind: the over-budget count says so; don't race to catch up
                std::this_thread::sleep_until(next);
            }
            srv.stop("the storm test is over");
        });
    }
    for (std::thread& t : threads) t.join();
    return failed ? 1 : 0;
}

// --------------------------------------------------------------- bots

// One headless player: its socket, the encryption over it, and the game's client.
struct Bot {
    uint32_t seed = 0;
    uint16_t port = 0;
    double joinAt = 0.0, joinedAt = -1.0;
    bool started = false, wasIn = false, gone = false, sentFirst = false;
    std::unique_ptr<net::EnetTransport> socket;
    std::unique_ptr<net::SecureTransport> secure;
    std::unique_ptr<net::NetClient> client;
};

// A thread's bots in numbers, refreshed about once a second for the reporter.
struct BotTally {
    size_t bots = 0, connected = 0, connecting = 0, refused = 0, dropped = 0, badPackets = 0;
    uint64_t bytesUp = 0, bytesDown = 0; // what connected bots sent and got so far
    double rttSum = 0.0, lossSum = 0.0, seenSum = 0.0;
    size_t seenCount = 0;
};

int bots(const Options& o, std::vector<std::string>& errors) {
    const std::string to = o.text("to", "");
    const int servers = static_cast<int>(o.number("servers", 1, 1, 256, errors));
    const int port = static_cast<int>(o.number("port", 27960, 1, 65535 - 256, errors));
    const size_t count = static_cast<size_t>(o.number("count", 100, 1, 100000, errors));
    const double joinRate = o.number("join-rate", 50, 0.1, 100000, errors);
    const int threadCount = static_cast<int>(o.number("threads", 4, 1, 256, errors));
    const double hz = o.number("hz", 30, 1, 120, errors);
    const double runFor = o.number("seconds", 0, 0, 86400, errors);
    const double window = o.number("window", 5, 0.5, 3600, errors);
    const uint32_t seedBase = static_cast<uint32_t>(o.number("seed", 1, 0, 4e9, errors));
    net::StormBotSettings settings;
    settings.extraBytes = static_cast<size_t>(o.number("extra", 0, 0, double(net::kMaxPlayerExtraBytes), errors));
    settings.areaRadius = static_cast<float>(o.number("area", 120, 5, 100000, errors));
    net::NetConfig nc;
    nc.gameId = o.text("game", "khy");
    nc.password = o.text("password", "");
    nc.stateHz = static_cast<uint16_t>(std::min(hz, 60.0));
    const std::string reportPath = o.text("report", "");
    Reporter report(reportPath, o.text("label", "bots"));
    if (to.empty()) errors.push_back("bots needs --to HOST (the machine the servers run on)");
    for (const std::string& u : o.unknown()) errors.push_back("bots doesn't know " + u);
    if (!report.ok(reportPath)) errors.push_back("can't write " + reportPath);
    if (!errors.empty()) return 2;
    raiseFileLimit();

    const auto start = Clock::now();
    std::vector<BotTally> tallies(static_cast<size_t>(threadCount));
    std::vector<std::unique_ptr<std::mutex>> locks;
    locks.reserve(size_t(threadCount));
    for (int i = 0; i < threadCount; ++i) locks.push_back(std::make_unique<std::mutex>());
    std::vector<std::thread> threads;
    threads.reserve(size_t(threadCount));
    for (int ti = 0; ti < threadCount; ++ti) {
        threads.emplace_back([&, ti] {
            std::vector<Bot> mine;
            for (size_t b = size_t(ti); b < count; b += size_t(threadCount)) {
                Bot bot;
                bot.seed = seedBase + static_cast<uint32_t>(b);
                bot.port = static_cast<uint16_t>(port + static_cast<int>(b % size_t(servers)));
                bot.joinAt = static_cast<double>(b) / joinRate;
                mine.push_back(std::move(bot));
            }
            size_t refused = 0, dropped = 0;
            const auto step = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / hz));
            auto next = Clock::now();
            double nextTally = 0.0;
            while (!g_stop && (runFor <= 0 || seconds(start) < runFor)) {
                const double now = seconds(start);
                for (size_t k = 0; k < mine.size(); ++k) {
                    Bot& b = mine[k];
                    if (b.gone) continue;
                    if (!b.started) {
                        if (now < b.joinAt) continue;
                        b.started = true;
                        b.socket = std::make_unique<net::EnetTransport>();
                        b.secure = std::make_unique<net::SecureTransport>(*b.socket);
                        b.client = std::make_unique<net::NetClient>(*b.secure, nc);
                        std::string err;
                        if (!b.client->connect(to, b.port, "bot" + std::to_string(b.seed), "", &err)) {
                            ++refused;
                            b.gone = true;
                            continue;
                        }
                    }
                    const auto status = b.client->status();
                    if (status == net::NetClient::Status::Connected) {
                        if (b.joinedAt < 0) b.joinedAt = now;
                        b.wasIn = true;
                        net::NetPlayerState s = net::stormBotState(b.seed, now - b.joinedAt, settings);
                        if (!b.sentFirst) s.flags |= net::kPlayerTeleported; // its first place is a spawn, not a move
                        b.sentFirst = true;
                        b.client->setLocalState(s);
                    }
                    b.client->update(now);
                    const auto after = b.client->status();
                    if (after == net::NetClient::Status::Rejected || after == net::NetClient::Status::Disconnected) {
                        ++(b.wasIn ? dropped : refused);
                        b.gone = true;
                        b.client.reset();
                        b.secure.reset();
                        b.socket.reset();
                    }
                }
                if (now >= nextTally) {
                    nextTally = now + 1.0;
                    BotTally t;
                    t.bots = mine.size();
                    t.refused = refused;
                    t.dropped = dropped;
                    size_t sampled = 0;
                    for (Bot& b : mine) {
                        if (!b.client) continue;
                        const auto status = b.client->status();
                        if (status == net::NetClient::Status::Connecting) ++t.connecting;
                        if (status != net::NetClient::Status::Connected) continue;
                        ++t.connected;
                        const net::PeerStats st = b.client->stats();
                        t.bytesUp += st.bytesSent;
                        t.bytesDown += st.bytesReceived;
                        t.rttSum += double(st.rttMs);
                        t.lossSum += double(st.lossPercent);
                        t.badPackets += b.client->badPackets();
                        if (sampled < 32) { // players() interpolates everyone: a sample is enough
                            ++sampled;
                            t.seenSum += static_cast<double>(b.client->players(now).size());
                            ++t.seenCount;
                        }
                    }
                    std::lock_guard<std::mutex> lock(*locks[size_t(ti)]);
                    tallies[size_t(ti)] = t;
                }
                next += step;
                const auto after = Clock::now();
                if (next < after) next = after;
                std::this_thread::sleep_until(next);
            }
            for (Bot& b : mine)
                if (b.client) b.client->disconnect();
            for (Bot& b : mine)
                if (b.socket) b.socket->close();
        });
    }

    uint64_t lastUp = 0, lastDown = 0;
    double lastAt = 0.0;
    while (!g_stop && (runFor <= 0 || seconds(start) < runFor)) {
        std::this_thread::sleep_for(std::chrono::duration<double>(window));
        net::StormBotWindow w;
        w.bots = count;
        BotTally all;
        size_t seenCount = 0;
        for (int ti = 0; ti < threadCount; ++ti) {
            std::lock_guard<std::mutex> lock(*locks[size_t(ti)]);
            const BotTally& t = tallies[size_t(ti)];
            all.connected += t.connected;
            all.connecting += t.connecting;
            all.refused += t.refused;
            all.dropped += t.dropped;
            all.badPackets += t.badPackets;
            all.bytesUp += t.bytesUp;
            all.bytesDown += t.bytesDown;
            all.rttSum += t.rttSum;
            all.lossSum += t.lossSum;
            all.seenSum += t.seenSum;
            seenCount += t.seenCount;
        }
        const double now = seconds(start);
        w.connected = all.connected;
        w.connecting = all.connecting;
        w.refused = all.refused;
        w.dropped = all.dropped;
        w.badPackets = all.badPackets;
        w.seconds = now - lastAt;
        // Totals of the bots in now; a bot that left takes its bytes along, so a window with drops can read low.
        w.bytesUp = all.bytesUp > lastUp ? all.bytesUp - lastUp : 0;
        w.bytesDown = all.bytesDown > lastDown ? all.bytesDown - lastDown : 0;
        lastUp = all.bytesUp;
        lastDown = all.bytesDown;
        lastAt = now;
        w.rttMs = all.connected ? all.rttSum / static_cast<double>(all.connected) : 0.0;
        w.lossPercent = all.connected ? all.lossSum / static_cast<double>(all.connected) : 0.0;
        w.playersSeen = seenCount ? all.seenSum / static_cast<double>(seenCount) : 0.0;
        report.line(net::stormBotText(w), net::stormBotJson(report.label(), now, w));
    }
    g_stop = true;
    for (std::thread& t : threads) t.join();
    return 0;
}

// --------------------------------------------------------------- bad traffic

// A connection that does something it shouldn't.
struct BadPeer {
    std::unique_ptr<net::EnetTransport> socket;
    std::unique_ptr<net::SecureTransport> secure; // badmsg: the garbage gets past the encryption to the game
    std::unique_ptr<net::NetClient> client;       // slow: a real player that reads rarely
    net::PeerId peer = net::kNoPeer;
    uint16_t port = 0;
    double since = 0.0, nextRead = 0.0;
    bool up = false;
};

int bad(const Options& o, std::vector<std::string>& errors) {
    const std::string to = o.text("to", "");
    const int servers = static_cast<int>(o.number("servers", 1, 1, 256, errors));
    const int port = static_cast<int>(o.number("port", 27960, 1, 65535 - 256, errors));
    const double flood = o.number("flood", 0, 0, 100000, errors);
    const double floodHold = o.number("flood-hold", 8, 0.1, 600, errors);
    const double junk = o.number("junk", 0, 0, 1000000, errors);
    const size_t badmsg = static_cast<size_t>(o.number("badmsg", 0, 0, 10000, errors));
    const double badmsgRate = o.number("badmsg-rate", 20, 0.1, 10000, errors);
    const size_t slow = static_cast<size_t>(o.number("slow", 0, 0, 10000, errors));
    const double slowEvery = o.number("slow-every", 3, 0.1, 600, errors);
    const size_t spam = static_cast<size_t>(o.number("spam", 0, 0, 10000, errors));
    const double spamRate = o.number("spam-rate", 3000, 0.1, 100000, errors);
    const double runFor = o.number("seconds", 0, 0, 86400, errors);
    const double window = o.number("window", 5, 0.5, 3600, errors);
    const uint32_t seed = static_cast<uint32_t>(o.number("seed", 1, 0, 4e9, errors));
    net::NetConfig nc;
    nc.gameId = o.text("game", "khy");
    nc.password = o.text("password", "");
    const std::string reportPath = o.text("report", "");
    Reporter report(reportPath, o.text("label", "bad"));
    if (to.empty()) errors.push_back("bad needs --to HOST (the machine the servers run on)");
    if (flood <= 0 && junk <= 0 && badmsg == 0 && slow == 0 && spam == 0)
        errors.push_back("bad needs at least one of --flood, --junk, --badmsg, --slow, --spam");
    for (const std::string& u : o.unknown()) errors.push_back("bad doesn't know " + u);
    if (!report.ok(reportPath)) errors.push_back("can't write " + reportPath);
    if (!errors.empty()) return 2;
    raiseFileLimit();

    const auto start = Clock::now();
    auto portOf = [&](uint64_t n) { return static_cast<uint16_t>(port + static_cast<int>(n % uint64_t(servers))); };
    // Counts since the start. floodGone counts --flood connections that ended (the server's hello timeout), not the
    // server's floodDropped: that one counts packets over a connection's allowance, which only --spam sends.
    uint64_t floodStarted = 0, floodUp = 0, floodGone = 0, junkSent = 0, badSent = 0, badKicked = 0, slowDropped = 0;
    uint64_t spamSent = 0, spamKicked = 0;
    uint32_t junkN = 0;
    double floodDue = 0.0, junkDue = 0.0;

    net::EnetTransport junkSocket;
    if (junk > 0) {
        std::string err;
        if (!junkSocket.open(&err)) {
            report.line("no junk: " + err, "");
        }
    }
    std::vector<BadPeer> floods, badPeers(badmsg), slowPeers(slow), spamPeers(spam);
    std::vector<net::NetEvent> events;
    auto openBad = [&](BadPeer& p, size_t i, double now) {
        p = BadPeer{};
        p.port = portOf(i);
        p.socket = std::make_unique<net::EnetTransport>();
        p.secure = std::make_unique<net::SecureTransport>(*p.socket);
        p.peer = p.secure->connect(to, p.port);
        p.since = now;
    };
    auto openSlow = [&](BadPeer& p, size_t i, double now) {
        p = BadPeer{};
        p.port = portOf(i);
        p.socket = std::make_unique<net::EnetTransport>();
        p.secure = std::make_unique<net::SecureTransport>(*p.socket);
        p.client = std::make_unique<net::NetClient>(*p.secure, nc);
        if (!p.client->connect(to, p.port, "slow" + std::to_string(i), "")) p.client.reset();
        p.since = now;
        p.nextRead = now;
    };
    for (size_t i = 0; i < badPeers.size(); ++i) openBad(badPeers[i], i, 0.0);
    for (size_t i = 0; i < slowPeers.size(); ++i) openSlow(slowPeers[i], i, 0.0);
    for (size_t i = 0; i < spamPeers.size(); ++i) openBad(spamPeers[i], i, 0.0);
    // A spammer's packet: a valid PlayerAck, the smallest message a player sends many of.
    net::PlayerAckMsg spamAck{ 1 };
    const std::vector<uint8_t> spamPacket = net::encode(net::MessageType::PlayerAck, spamAck);

    double nextReport = window;
    while (!g_stop && (runFor <= 0 || seconds(start) < runFor)) {
        const double now = seconds(start);
        // flood: connections that never say a word after ENet's own handshake; the server should drop each at its hello timeout.
        if (flood > 0) {
            while (floodDue <= now) {
                floodDue += 1.0 / flood;
                BadPeer p;
                p.socket = std::make_unique<net::EnetTransport>();
                p.port = portOf(floodStarted);
                p.peer = p.socket->connect(to, p.port);
                p.since = now;
                ++floodStarted;
                floods.push_back(std::move(p));
            }
            for (BadPeer& p : floods) {
                events.clear();
                p.socket->poll(events);
                for (const net::NetEvent& e : events) {
                    if (e.type == net::NetEvent::Type::Connected) {
                        p.up = true;
                        ++floodUp;
                    }
                    if (e.type == net::NetEvent::Type::Disconnected) {
                        ++floodGone;
                        p.socket.reset();
                        break;
                    }
                }
                if (p.socket && now - p.since > floodHold) p.socket.reset(); // gone without a goodbye
            }
            floods.erase(std::remove_if(floods.begin(), floods.end(), [](const BadPeer& p) { return !p.socket; }), floods.end());
        }
        // junk: raw datagrams that aren't ENet at all.
        if (junk > 0 && junkSocket.port()) {
            while (junkDue <= now) {
                junkDue += 1.0 / junk;
                if (junkSocket.sendRaw(to, portOf(junkN), net::stormGarbage(seed, junkN))) ++junkSent;
                ++junkN;
            }
            events.clear();
            junkSocket.poll(events);
        }
        // badmsg: a finished handshake, then garbage on both channels; the server should kick each after a few.
        for (size_t i = 0; i < badPeers.size(); ++i) {
            BadPeer& p = badPeers[i];
            events.clear();
            p.secure->poll(events);
            bool kicked = false;
            for (const net::NetEvent& e : events) {
                if (e.type == net::NetEvent::Type::Connected) {
                    p.up = true;
                    p.nextRead = now;
                }
                if (e.type == net::NetEvent::Type::Disconnected) kicked = true;
            }
            if (kicked || (!p.up && now - p.since > 10.0)) {
                if (kicked) ++badKicked;
                openBad(p, i + static_cast<size_t>(badKicked), now); // straight back in: keep the pressure on
                continue;
            }
            while (p.up && p.nextRead <= now) {
                p.nextRead += 1.0 / badmsgRate;
                const std::vector<uint8_t> g = net::stormGarbage(seed ^ 0x5a5a5a5au, static_cast<uint32_t>(badSent), 1, 200);
                p.secure->send(p.peer, badSent % 2 ? net::Channel::Unreliable : net::Channel::Reliable, g.data(), g.size());
                ++badSent;
            }
        }
        // spam: a proper hello, then valid packets at spamRate (FloodLimits allow 600 a second): the server drops what is over
        // the allowance unread (its floodDropped) and drops the connection after a few seconds of it ("flooding").
        for (size_t i = 0; i < spamPeers.size(); ++i) {
            BadPeer& p = spamPeers[i];
            events.clear();
            p.secure->poll(events);
            bool kicked = false;
            for (const net::NetEvent& e : events) {
                if (e.type == net::NetEvent::Type::Connected) {
                    p.up = true;
                    p.nextRead = now;
                    net::HelloMsg hello{ net::kProtocolVersion, nc.gameId, "spam" + std::to_string(i), "", nc.password };
                    const std::vector<uint8_t> h = net::encode(net::MessageType::Hello, hello);
                    p.secure->send(p.peer, net::Channel::Reliable, h.data(), h.size());
                }
                if (e.type == net::NetEvent::Type::Disconnected) kicked = true;
            }
            if (kicked || (!p.up && now - p.since > 10.0)) {
                if (kicked) ++spamKicked;
                openBad(p, i + static_cast<size_t>(spamKicked), now);
                continue;
            }
            // At most a quarter second's worth per pass, so a stalled loop doesn't burst.
            for (int n = 0; p.up && p.nextRead <= now && n < static_cast<int>(spamRate / 4) + 1; ++n) {
                p.nextRead += 1.0 / spamRate;
                p.secure->send(p.peer, net::Channel::Unreliable, spamPacket.data(), spamPacket.size());
                ++spamSent;
            }
            if (p.nextRead < now) p.nextRead = now;
        }
        // slow: real players that only read their socket every slowEvery seconds.
        size_t slowIn = 0;
        for (size_t i = 0; i < slowPeers.size(); ++i) {
            BadPeer& p = slowPeers[i];
            if (!p.client) continue;
            if (now >= p.nextRead) {
                p.nextRead = now + slowEvery;
                p.client->setLocalState(net::stormBotState(seed + 100000u + static_cast<uint32_t>(i), now - p.since));
                p.client->update(now);
                const auto s = p.client->status();
                if (s == net::NetClient::Status::Rejected || s == net::NetClient::Status::Disconnected) {
                    ++slowDropped;
                    openSlow(p, i, now);
                }
            }
            if (p.client && p.client->status() == net::NetClient::Status::Connected) ++slowIn;
        }

        if (now >= nextReport) {
            nextReport += window;
            char text[640], json[896];
            std::snprintf(text, sizeof text,
                          "bad: flood %llu started %llu up %llu ended by the server, %zu open; junk %llu sent; badmsg %llu sent %llu kicked; "
                          "slow %zu/%zu in, %llu dropped; spam %llu sent %llu kicked",
                          static_cast<unsigned long long>(floodStarted), static_cast<unsigned long long>(floodUp), static_cast<unsigned long long>(floodGone), floods.size(),
                          static_cast<unsigned long long>(junkSent), static_cast<unsigned long long>(badSent), static_cast<unsigned long long>(badKicked), slowIn, slowPeers.size(),
                          static_cast<unsigned long long>(slowDropped), static_cast<unsigned long long>(spamSent), static_cast<unsigned long long>(spamKicked));
            // "floodDropped" keeps its name for older report readers; it is floodGone, not the server's counter.
            std::snprintf(json, sizeof json,
                          "{\"kind\":\"bad\",\"t\":%.1f,\"floodStarted\":%llu,\"floodUp\":%llu,\"floodDropped\":%llu,\"floodOpen\":%zu,"
                          "\"junkSent\":%llu,\"badmsgSent\":%llu,\"badmsgKicked\":%llu,\"slowIn\":%zu,\"slow\":%zu,\"slowDropped\":%llu,"
                          "\"spamSent\":%llu,\"spamKicked\":%llu}",
                          now, static_cast<unsigned long long>(floodStarted), static_cast<unsigned long long>(floodUp), static_cast<unsigned long long>(floodGone), floods.size(),
                          static_cast<unsigned long long>(junkSent), static_cast<unsigned long long>(badSent), static_cast<unsigned long long>(badKicked), slowIn, slowPeers.size(),
                          static_cast<unsigned long long>(slowDropped), static_cast<unsigned long long>(spamSent), static_cast<unsigned long long>(spamKicked));
            std::string j = json;
            j.insert(1, "\"label\":\"" + report.label() + "\","); // labels are the operator's own words: keep them plain
            report.line(text, j);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    for (BadPeer& p : slowPeers)
        if (p.client) p.client->disconnect();
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "--help" || args[0] == "-h" || args[0] == "help") {
        std::cout << kUsage;
        return args.empty() ? 2 : 0;
    }
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::vector<std::string> errors;
    const Options options(std::vector<std::string>(args.begin() + 1, args.end()), errors);
    int code = 2;
    if (args[0] == "serve") code = serve(options, errors);
    else if (args[0] == "bots") code = bots(options, errors);
    else if (args[0] == "bad") code = bad(options, errors);
    else errors.push_back("unknown mode '" + args[0] + "': serve, bots or bad");
    for (const std::string& e : errors) std::cerr << "khy_storm: " << e << '\n';
    if (!errors.empty()) std::cerr << kUsage;
    return errors.empty() ? code : 2;
}
