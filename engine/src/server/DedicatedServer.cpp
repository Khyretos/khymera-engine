#include "khy/server/DedicatedServer.h"

#include "khy/DataFile.h"

#include "khy/net/Protocol.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/net/SyncedTables.h"
#include "khy/PackSeal.h"
#include "khy/server/RelayService.h"
#include "khy/server/ServerFiles.h"

#include <nlohmann/json.hpp>

#if KHY_ENABLE_LUA
#include "khy/ScriptCalls.h"
#include "khy/server/ServerScripts.h"
#endif

#if KHY_ENABLE_JOLT
#include "khy/AssetCatalog.h"
#include "khy/RigidWorld.h"
#include "khy/SceneFile.h"
#include "khy/SceneLoader.h"
#include "khy/net/WorldMoveCheck.h"
#include "khy/net/LevelSight.h"
#include "khy/net/Visibility.h"
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <sstream>

namespace khy::server {

namespace {

constexpr double kAutosaveSeconds = 60.0;
constexpr double kScriptTick = 1.0 / 60.0; // the scripts role steps its world like a game (Tick hook, physics)
constexpr double kServiceKeyWait = 5.0;    // a "service:" connection sends its key within this, or goes
constexpr int kMaxTicksPerUpdate = 8;      // behind by more (a paused VM): skip ahead rather than race

bool isServiceName(const std::string& name) { return name.rfind("service:", 0) == 0; }

uint64_t unixTime() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

std::vector<std::string> words(const std::string& line, size_t max, std::string& rest) {
    std::istringstream in(line);
    std::vector<std::string> out;
    std::string w;
    while (out.size() < max && in >> w) out.push_back(w);
    std::getline(in, rest);
    rest.erase(0, rest.find_first_not_of(" \t"));
    return out;
}

// "20260926-211500" (UTC): backups sort by name in time order.
std::string stamp() {
    const std::time_t t = std::time(nullptr);
    char buf[32] = {};
    if (const std::tm* u = std::gmtime(&t)) std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", u);
    return buf;
}

std::string toJson(const DedicatedServer::PlayerRecord& r) {
    nlohmann::json j{ { "name", r.name }, { "firstSeen", r.firstSeen }, { "lastSeen", r.lastSeen }, { "visits", r.visits },
                      { "playSeconds", static_cast<uint64_t>(r.playSeconds) } };
    if (r.hasPosition) j["position"] = { r.position.x, r.position.y, r.position.z };
    return j.dump();
}

std::optional<DedicatedServer::PlayerRecord> playerFromJson(const std::string& text) try {
    const nlohmann::json j = khy::datafile::parseJsonSafe(text);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    DedicatedServer::PlayerRecord r;
    r.name = j.value("name", std::string());
    r.firstSeen = j.value("firstSeen", uint64_t(0));
    r.lastSeen = j.value("lastSeen", uint64_t(0));
    r.visits = j.value("visits", uint32_t(0));
    r.playSeconds = static_cast<double>(j.value("playSeconds", uint64_t(0)));
    if (const auto p = j.find("position"); p != j.end() && p->is_array() && p->size() == 3 &&
                                          std::all_of(p->begin(), p->end(), [](const nlohmann::json& v) { return v.is_number(); })) {
        r.position = glm::vec3((*p)[0].get<float>(), (*p)[1].get<float>(), (*p)[2].get<float>());
        r.hasPosition = true;
    }
    return r;
} catch (const nlohmann::json::exception&) {
    return std::nullopt; // a damaged save, as one that isn't JSON
}

std::vector<uint8_t> text(const std::string& s) {
    return { s.begin(), s.begin() + static_cast<std::ptrdiff_t>(std::min(s.size(), net::kMaxEventBytes)) };
}

} // namespace

DedicatedServer::DedicatedServer(ServerConfig config, net::ITransport& transport, std::string assetsDir)
    : m_config(std::move(config)), m_transport(transport), m_assetsDir(std::move(assetsDir)) {}

DedicatedServer::~DedicatedServer() { stop(); }

std::string DedicatedServer::accessPath() const { return (std::filesystem::path(m_config.saveDir) / "access.json").string(); }
std::string DedicatedServer::joinCode() const { return m_relayHost ? m_relayHost->joinText() : std::string(); }

std::string DedicatedServer::relayedAddress(const std::string& host, uint16_t port) const {
    return m_relayHost ? m_relayHost->realAddress(host, port) : std::string();
}

std::string DedicatedServer::leaderboardPath() const { return (std::filesystem::path(m_config.saveDir) / "leaderboards.json").string(); }
std::string DedicatedServer::backupDir() const { return (std::filesystem::path(m_config.saveDir) / "backups").string(); }

bool DedicatedServer::start(std::vector<std::string>& errors) {
    const size_t before = errors.size();
    if (!m_config.validate(errors)) return false;

    std::error_code ec;
    std::filesystem::create_directories(m_config.saveDir, ec);
    if (ec) errors.push_back("saveDir '" + m_config.saveDir + "': can't make it: " + ec.message());

    // Owners edit the access list by hand. Running without the part that can't be read would let banned players in, and the next
    // save would write the short list over the file: so not started, and the file stays as it is.
    if (!m_access.load(accessPath(), errors)) {
        errors.push_back("the bans, admins and allow list in " + accessPath() + " can't all be read: mend the file, or move it away to start with empty lists");
        return false;
    }
    {
        const std::string url = m_config.storage.empty() ? "sqlite:" + (std::filesystem::path(m_config.saveDir) / "server.db").string() : m_config.storage;
        std::string error;
        m_store = storage::openStore(url, &error);
        if (!m_store) errors.push_back("storage: " + error);
        else {
            m_store->onNotice = [this](const std::string& m) { warning(m); };
            info(std::string("storage: ") + m_store->backendName());
        }
    }
    std::vector<std::string> fileProblems;
    if (m_config.hasRole("leaderboard") && m_store) {
        bool inStore = false;
        m_leaderboards.load(*m_store, fileProblems, &inStore);
        // Leaderboards used to be a file; the first start with a store takes it in.
        if (!inStore && std::filesystem::exists(leaderboardPath())) {
            std::string error;
            if (m_leaderboards.load(leaderboardPath(), fileProblems) && m_leaderboards.save(*m_store, &error)) {
                std::error_code rec;
                std::filesystem::rename(leaderboardPath(), leaderboardPath() + ".imported", rec);
                info("leaderboards: imported " + leaderboardPath() + " into the store" + (rec ? "" : " (the file is now leaderboards.json.imported)"));
            } else if (!error.empty()) {
                fileProblems.push_back(error);
            }
        }
    }
    for (const std::string& p : fileProblems) warning(p);
    if (m_config.hasRole("leaderboard") && !m_config.verify.boards.empty()) {
        for (const VerifiedBoard& b : m_config.verify.boards) m_leaderboards.setLowerIsBetter(b.board, b.lowerIsBetter);
        m_verifier = std::make_unique<RunVerifier>(m_config.verify, (std::filesystem::path(m_config.saveDir) / "runs").string());
        info("verified runs: " + std::to_string(m_config.verify.boards.size()) + " board(s), runs kept in " +
             (std::filesystem::path(m_config.saveDir) / "runs").string());
    }
    if (m_config.hasRole("crashes")) {
        CrashInbox::Limits limits;
        limits.maxFileKB = m_config.crashes.maxFileKB;
        limits.maxTotalMB = m_config.crashes.maxTotalMB;
        m_crashes = std::make_unique<CrashInbox>((std::filesystem::path(m_config.saveDir) / "crashes").string(), limits);
        info("crash reports: kept in " + m_crashes->folder() + " (" + std::to_string(m_crashes->bytesStored() / 1024) + " KB there now)");
    }
    m_backups = m_store && m_config.backups > 0 && m_store->canBackup();
    if (m_store && m_config.backups > 0 && !m_store->canBackup())
        info(std::string("backups: a ") + m_store->backendName() + " store is backed up with the database's own tools, not by the server");

    if (m_config.hasRole("physics") || (m_config.hasRole("scripts") && !m_config.scene.empty())) {
#if KHY_ENABLE_JOLT
        try {
            const SceneFile scene = SceneFile::load(m_config.scene);
            const AssetCatalog catalog = AssetCatalog::scan(m_assetsDir);
            RigidWorld::Settings st;
            st.threads = 0; // move checks are rays: no workers needed
            m_world = std::make_unique<RigidWorld>(st);
            const LoadedScene loaded = loadSceneCollision(scene, catalog, *m_world);
            m_collisionBodies = loaded.bodies.size();
            if (!loaded.missing.empty())
                warning("physics: " + std::to_string(loaded.missing.size()) + " models of the scene aren't in the asset folder ('" + m_assetsDir +
                        "'; set KHY_ASSETS_DIR); their walls won't stop anyone");
            if (m_config.hasRole("physics")) m_moveCheck = std::make_unique<net::WorldMoveCheck>(*m_world);
            if (m_config.fogOfWar) m_visibility = std::make_unique<net::Visibility>(net::levelSight(*m_world));
            info("physics: " + m_config.scene + ", " + std::to_string(m_collisionBodies) + " collision bodies, " +
                 std::to_string(loaded.collisionTriangles) + " triangles");
        } catch (const std::exception& e) {
            errors.push_back("scene '" + m_config.scene + "': " + e.what());
        }
#else
        if (m_config.hasRole("physics")) errors.push_back("roles: physics needs a build with Jolt (KHY_ENABLE_JOLT)");
#endif
    }
#if KHY_ENABLE_JOLT
    if (m_config.hasRole("scripts") && !m_world) {
        // Scripts without a level: an empty world (their bodies fall forever unless they build a floor).
        RigidWorld::Settings st;
        st.threads = 0;
        m_world = std::make_unique<RigidWorld>(st);
    }
#endif
#if !KHY_ENABLE_LUA
    if (m_config.hasRole("scripts")) errors.push_back("roles: scripts needs a build with Lua (ENGINE_ENABLE_LUA)");
#endif
    if (errors.size() != before) return false;

    if (m_config.hasGameSocket()) {
        // Encrypted, always: the key stays the same across restarts, so
        // players (and relays) can recognise this server.
        std::string keyError;
        const std::string keyPath = (std::filesystem::path(m_config.saveDir) / "server.key").string();
        if (!net::ServerIdentity::loadOrCreate(keyPath, m_identity, &keyError)) {
            errors.push_back("encryption key: " + keyError);
            return false;
        }
        info("encryption: every connection; this server's key is " + m_identity.fingerprint());
        m_secure = std::make_unique<net::SecureTransport>(m_transport);
        m_secure->setIdentity(m_identity);
        net::NetConfig nc;
        nc.gameId = m_config.game;
        nc.maxPlayers = m_config.maxPlayers;
        nc.password = m_config.password;
        nc.dedicated = true;
        nc.interestRadius = static_cast<float>(m_config.interestRadius); // row 81
        nc.playerDeltas = m_config.playerDeltas;
        m_net = std::make_unique<net::NetServer>(*m_secure, nc);
        std::string error;
        if (!m_net->start(m_config.port, m_config.name, {}, &error)) {
            errors.push_back("UDP port " + std::to_string(m_config.port) + ": " + error);
            m_net.reset();
            return false;
        }
        m_net->admit = [this](const std::string& name, const std::string& address) {
            // "service:" names are for game servers linking to a leaderboard server (below). Elsewhere it would be a
            // player the scripts never hear of (G1046).
            if (isServiceName(name) && !takesServices()) return std::string("names that start with \"service:\" are for linked game servers, and this server takes none");
            return m_access.admit(name, address);
        };
        if (!m_config.leaderboardServer.empty())
            // Every score that goes in here goes on to the shared leaderboard (queued while the link is down).
            m_leaderboards.onSubmit = [this](const std::string& board, const std::string& player, int32_t score, uint64_t time) {
                if (m_config.verify.find(board)) return; // verified here: stays here
                const ServiceSubmit s{ board, player, score, time };
                if (m_linked) sendLink(kEventServiceSubmit, encode(s));
                else if (m_linkQueue.size() < 1000) m_linkQueue.push_back(s);
            };
        m_net->onEvent = [this](const net::GameEventMsg& e) { onEvent(e); };
        m_net->onPlayer = [this](uint8_t id, bool joined) {
            if (m_moveCheck && !joined) m_moveCheck->forget(id);
            // A game server linking for the shared leaderboard isn't a player: no visit, no scripts' PlayerJoin.
            std::string who;
            for (const net::RemotePlayer& p : m_net->players(m_now))
                if (p.id == id) who = p.name;
            // Leaving goes by what the id was, not by its name: a player may have taken a new name since.
            if (!joined && m_services.erase(id)) {
                info("leaderboard: game server " + std::to_string(id) + " unlinked");
                return;
            }
            if (!joined && m_serviceWait.erase(id)) return;
            if (joined && isServiceName(who)) {
                m_serviceWait[id] = m_now + kServiceKeyWait;
                info("leaderboard: " + who + " connected (waiting for its key)");
                return;
            }
#if KHY_ENABLE_LUA
            if (m_scripts) {
                std::string name;
                for (const net::RemotePlayer& p : m_net->players(m_now))
                    if (p.id == id) name = p.name;
                if (joined) m_scripts->playerJoined(id, name);
                else m_scripts->playerLeft(id);
            }
#endif
            if (m_visibility && !joined) m_visibility->forget(id);
            if (!joined) m_net->voice.muted.erase(id); // the next player with this id starts unmuted
            if (!joined) { // a half-sent crash report goes with them; the next player with this id starts clean
                m_crashInbox.erase(id);
                m_crashRefused.erase(id);
            }
            if (joined) {
                seePlayer(id);
                returnPlayer(id);
            } else {
                savePlayer(id, true);
            }
            info("player " + std::to_string(id) + (joined ? " joined from " + m_net->address(id) : " left") + " (" + std::to_string(m_net->clientCount()) +
                 "/" + std::to_string(m_config.maxPlayers) + ")");
            if (joined && !m_config.motd.empty()) m_net->sendEventTo(id, net::kEventServerMessage, text(m_config.motd));
            if (m_publisher) m_publisher->setEntry(directoryEntry());
        };
#if KHY_ENABLE_JOLT
        if (m_moveCheck)
            m_net->checkMove = [this](uint8_t id, const net::NetPlayerState& from, const net::NetPlayerState& to, double dt) {
                return m_moveCheck->check(id, from, to, dt) == net::WorldMoveCheck::Verdict::Ok;
            };
        if (m_visibility || takesServices())
            m_net->sendPlayer = [this](uint8_t viewer, uint8_t subject) {
                if (m_serviceWait.count(subject)) return false; // it hasn't shown its key: nobody sees it
                return !m_visibility || m_visibility->visible(viewer, subject);
            };
#endif
    }
#if KHY_ENABLE_LUA
    if (m_config.hasRole("scripts") && m_net) {
        ServerScripts::Services sv;
        sv.world = m_world.get();
        sv.leaderboards = m_config.hasRole("leaderboard") || !m_config.leaderboardServer.empty() ? &m_leaderboards : nullptr;
        sv.serverName = m_config.name;
        sv.store = m_store.get();
        sv.game = m_config.game;
        sv.kick = [this](uint8_t id, const std::string& reason) { m_net->kick(id, reason); };
        m_scripts = std::make_unique<ServerScripts>(m_config.scripts, *m_net, std::move(sv));
        m_scripts->log = [this](const std::string& s) { info(s); };
        m_scripts->warn = [this](const std::string& s) { warning(s); };
        if (m_config.worldSave && m_store) {
            const std::optional<std::string> saved = m_store->get("world", "scripts");
            std::string why;
            if (!saved && !m_store->lastError().empty()) {
                m_worldHeld = true;
                warning("world save not read: " + m_store->lastError() + ". The world is not saved this run, so the save stays as it is");
            } else if (saved && !m_scripts->restoreWorld(*saved, &why)) {
                m_worldHeld = !m_store->setAside("world", "scripts", *saved);
                warning("world save not used: " + why + (m_worldHeld ? ". The world is not saved this run, so the save stays as it is"
                                                                     : ". It is kept in the store as world.bad / scripts"));
            }
        }
        std::string error;
        if (!m_scripts->load(&error)) {
            errors.push_back(error);
            m_scripts.reset();
            return false;
        }
        const auto files = m_scripts->scripts();
        std::string list;
        for (const std::string& f : files) list += (list.empty() ? "" : ", ") + f;
        info("scripts: " + std::to_string(files.size()) + " from '" + m_config.scripts + "'" + (list.empty() ? " (none: sv_*.lua, sh_*.lua)" : ": " + list));
    }
#endif
    if (m_config.hasRole("relay")) {
        m_relayService = std::make_unique<RelayService>();
        m_relayService->log = [this](const std::string& s) { info(s); };
        std::string error;
        if (!m_relayService->start(m_config.relayPort, m_config.relaySlots, &error, m_config.browsers)) {
            errors.push_back(error);
            return false;
        }
        info("relay: listening on UDP port " + std::to_string(m_config.relayPort) + ", " + std::to_string(m_config.relaySlots) + " players at once on " +
             std::to_string(m_config.relayPort + 1) + "-" + std::to_string(m_config.relayPort + m_config.relaySlots) +
             (m_relayService->takesBrowsers() ? "; browsers with a join code on TCP " + std::to_string(m_config.relayPort) : ""));
        if (m_config.browsers && !m_relayService->takesBrowsers())
            warning("relay: browsers can't use join codes here (TCP " + std::to_string(m_config.relayPort) + ": " + m_relayService->browserError() + ")");
    }
    if (!m_config.relay.empty() && m_net) {
        if (!m_raw) {
            errors.push_back("relay: join codes need the game's UDP socket (khy_server gives it; this transport has none)");
            return false;
        }
        m_relayHost = std::make_unique<net::RelayHost>(*m_raw);
        m_relayHost->log = [this](const std::string& s) { info(s); };
        m_relayHost->publicName = m_config.relayName; // row 83 kit: codes end in the public name, asked by the service name
        // The code from last time, so the one players saved keeps working.
        // relay.json, or relay.yml if that's what the admin keeps (khy/DataFile.h)
        const std::string path = datafile::saveTarget(std::filesystem::path(m_config.saveDir) / "relay.json").string();
        net::RelayHost::Saved saved;
        bool haveSaved = false;
        std::string text;
        if (readFile(path, text)) {
            nlohmann::json j;
            if (datafile::parseAny(text, j) && j.is_object() && j.contains("code") && j["code"].is_string() && j.contains("secret") && j["secret"].is_string() &&
                seal::fromHex(j["secret"].get<std::string>(), saved.secret)) {
                saved.code = j["code"].get<std::string>();
                haveSaved = true;
            } else {
                warning(path + ": damaged; a new join code will be made");
            }
        }
        m_relayHost->onCode = [this, path](const std::string&) {
            const net::RelayHost::Saved now = m_relayHost->saved();
            nlohmann::json j{ { "code", now.code }, { "secret", seal::toHex(now.secret) } };
            std::string error;
            if (!writeFileAtomic(path, datafile::forFile(j.dump(2) + "\n", path), &error)) warning("relay: can't keep the join code: " + error);
            std::error_code permError;
            std::filesystem::permissions(path, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, std::filesystem::perm_options::replace, permError);
            if (m_publisher) m_publisher->setEntry(directoryEntry());
        };
        m_raw->onRaw = [this](const std::string& host, uint16_t port, const std::vector<uint8_t>& data) {
            if (m_relayHost) m_relayHost->onDatagram(host, port, data);
        };
        std::string error;
        if (!m_relayHost->start({ m_config.relay }, m_config.game, m_identity.publicKey, haveSaved ? &saved : nullptr, &error)) {
            errors.push_back("relay: " + error);
            return false;
        }
        info("relay: asking " + m_config.relay + " for a join code");
    }
    if (m_config.hasRole("directory")) {
        m_directory = std::make_unique<DirectoryService>();
        m_directory->log = [this](const std::string& s) { info(s); };
        if (!m_config.directoryHost.empty()) {
            m_directory->registry().setLocalHost(m_config.directoryHost);
            info("directory: servers on this machine's own network are listed at " + m_config.directoryHost);
        }
        std::string error;
        if (!m_directory->start(m_config.directoryPort, &error, m_config.browsers)) {
            errors.push_back("directory: " + error);
            return false;
        }
        info("directory: listening on UDP port " + std::to_string(m_config.directoryPort) +
             (m_directory->takesBrowsers() ? "; browsers ask on TCP " + std::to_string(m_config.directoryPort) : ""));
        if (m_config.browsers && !m_directory->takesBrowsers())
            warning("directory: browsers can't ask for the list (TCP " + std::to_string(m_config.directoryPort) + ": " + m_directory->webError() + ")");
    }
    if (m_config.isPublic && m_net) {
        m_publisher = std::make_unique<DirectoryPublisher>();
        m_publisher->setEntry(directoryEntry());
        std::string error;
        if (!m_publisher->start(m_config.directories, &error)) {
            errors.push_back("public: " + error);
            return false;
        }
    }
    m_started = true;
    m_stopRequested = false;
    return true;
}

DirectoryEntry DedicatedServer::directoryEntry() const {
    DirectoryEntry e;
    e.name = m_config.name;
    e.game = m_config.game;
    e.port = m_config.port;
    e.players = static_cast<uint16_t>(m_net ? m_net->clientCount() : 0);
    e.maxPlayers = m_config.maxPlayers;
    e.password = !m_config.password.empty();
    e.roles = m_config.roles;
    e.protocol = net::kProtocolVersion;
    e.browsers = m_config.browsers;
    return e;
}

void DedicatedServer::update(double now) {
    if (!m_started) return;
    if (m_nextSave == 0) m_nextSave = now + kAutosaveSeconds;
    if (m_nextBackup == 0) m_nextBackup = now + m_config.backupMinutes * 60.0;
#if KHY_ENABLE_LUA
    if (m_scripts) {
        // Fixed ticks, as a game's: the Tick hook, then the world steps.
        if (m_tickClock < 0) m_tickClock = now;
        if (now - m_tickClock > kMaxTicksPerUpdate * kScriptTick) m_tickClock = now - kMaxTicksPerUpdate * kScriptTick;
        while (m_tickClock + kScriptTick <= now) {
            m_tickClock += kScriptTick;
            m_scripts->tick(static_cast<float>(kScriptTick), m_tick++);
#if KHY_ENABLE_JOLT
            if (m_world) m_world->step(static_cast<float>(kScriptTick));
#endif
        }
        m_scripts->update(now, static_cast<float>(std::clamp(now - m_now, 0.0, 0.25)));
    }
#endif
    m_now = now;
    if (m_net && m_visibility) {
        std::vector<net::Visibility::Player> players;
        for (const net::RemotePlayer& p : m_net->players(now))
            if (p.hasState) players.push_back({ p.id, p.state.position, p.state.velocity });
        m_visibility->update(now, players);
    }
    if (m_net) m_net->update(now);
    std::vector<uint8_t> late; // (a kick takes the id out of the list)
    for (const auto& [id, until] : m_serviceWait)
        if (now > until) late.push_back(id);
    for (uint8_t id : late) m_net->kick(id, "no service key came");
    if (!m_config.leaderboardServer.empty()) updateLink(now);
    if (m_relayHost) m_relayHost->update(now);
    if (m_relayService) m_relayService->update(now);
    if (m_directory) m_directory->update(now);
    if (m_publisher) m_publisher->update(now);
    if (now >= m_nextTrack) {
        m_nextTrack = now + 1.0;
        trackPositions();
    }
    if (m_verifier) collectVerifiedRuns();
    if (m_crashes) dropStalledCrashUploads();
    if (now >= m_nextSave) {
        m_nextSave = now + kAutosaveSeconds;
        std::string error;
        if (m_store && m_leaderboards.dirty() && !m_leaderboards.save(*m_store, &error)) warning("autosave: " + error);
        for (const auto& [id, p] : m_present) savePlayer(id, false);
        saveWorld();
    }
    if (m_backups && now >= m_nextBackup) {
        m_nextBackup = now + m_config.backupMinutes * 60.0;
        std::string error;
        const std::string path = backup(&error);
        if (path.empty()) warning("backup: " + error);
        else info("backup: " + path);
    }
}

void DedicatedServer::trackPositions() {
    if (!m_net) return;
    for (const net::RemotePlayer& p : m_net->players(m_now))
        if (auto it = m_present.find(p.id); it != m_present.end() && p.hasState) {
            it->second.position = p.state.position;
            it->second.hasPosition = true;
        }
}

std::optional<DedicatedServer::PlayerRecord> DedicatedServer::playerRecord(const std::string& name) {
    if (!m_store) return std::nullopt;
    const std::string key = foldName(name);
    if (!storage::Store::validKey(key)) return std::nullopt;
    const std::optional<std::string> v = m_store->get("players", key);
    return v ? playerFromJson(*v) : std::nullopt;
}

std::optional<DedicatedServer::PlayerRecord> DedicatedServer::playerToChange(const std::string& name) {
    const std::string key = foldName(name);
    const std::optional<std::string> v = m_store->get("players", key);
    if (!v) {
        if (m_store->lastError().empty()) return PlayerRecord{};
        warning("players: " + name + ": " + m_store->lastError());
        return std::nullopt;
    }
    if (std::optional<PlayerRecord> r = playerFromJson(*v)) return r;
    if (m_store->setAside("players", key, *v)) {
        warning("players: the damaged record of " + name + " is kept in the store as players.bad / " + key);
        return PlayerRecord{};
    }
    warning("players: the record of " + name + " is damaged and could not be set aside: " + m_store->lastError());
    return std::nullopt;
}

void DedicatedServer::seePlayer(uint8_t id) {
    std::string name;
    for (const net::RemotePlayer& p : m_net->players(m_now))
        if (p.id == id) name = p.name;
    m_present[id] = Present{ name, m_now };
    if (!m_store || !storage::Store::validKey(foldName(name))) return;
    const std::optional<PlayerRecord> known = playerToChange(name);
    if (!known) return;
    PlayerRecord r = *known;
    const uint64_t t = unixTime();
    if (r.visits == 0) r.firstSeen = t;
    r.name = name;
    r.lastSeen = t;
    ++r.visits;
    if (!m_store->put("players", foldName(name), toJson(r))) warning("players: " + m_store->lastError());
}

// ------------------------------------------------------------ shared leaderboards

// Game server: keep a link to the leaderboard server (config().leaderboardServer).
void DedicatedServer::updateLink(double now) {
    if (!m_link && now >= m_nextLinkTry) {
        m_nextLinkTry = now + 10.0;
        if (!serviceTransport) {
            if (!m_linkWarned) warning("leaderboard: no way to reach " + m_config.leaderboardServer + " (no service transport)");
            m_linkWarned = true;
            return;
        }
        std::string host = m_config.leaderboardServer;
        uint16_t port = 27960; // khy_server's default port
        if (host.find(':') != std::string::npos && !splitHostPort(m_config.leaderboardServer, host, port)) return;
        m_linkTransport = serviceTransport();
        if (!m_linkTransport) return;
        m_linkSecure = std::make_unique<net::SecureTransport>(*m_linkTransport);
        net::NetConfig nc;
        nc.gameId = m_config.game;
        m_link = std::make_unique<net::NetClient>(*m_linkSecure, nc);
        m_link->onEvent = [this](const net::GameEventMsg& e) { onLinkEvent(e); };
        m_helloSent = false;
        std::string error;
        if (!m_link->connect(host, port, "service:" + m_config.name.substr(0, 16), "", &error)) {
            dropLink(10.0, error);
            return;
        }
    }
    if (!m_link) return;
    m_link->update(now);
    if (m_linkRefused) {
        m_linkRefused = false;
        dropLink(60.0, "");
        return;
    }
    using S = net::NetClient::Status;
    if (m_link->status() == S::Connected && !m_helloSent) {
        m_helloSent = true;
        m_link->sendEvent(kEventServiceHello, encode(ServiceHello{ m_config.serviceKey }));
    }
    if (m_link->status() == S::Rejected || m_link->status() == S::Disconnected) {
        dropLink(10.0, m_link->statusText());
        return;
    }
    if (m_linked && now >= m_nextRefresh) {
        // The boards here are a copy: refresh them now and then.
        m_nextRefresh = now + 30.0;
        for (const std::string& b : m_leaderboards.boards()) {
            const uint32_t request = m_nextRequest++;
            m_linkRequests[request] = -1;
            sendLink(kEventServiceQuery, encode(ServiceQuery{ request, b, static_cast<uint16_t>(kMaxLeaderboardReply) }));
        }
    }
}

void DedicatedServer::dropLink(double retryIn, const std::string& why) {
    if (m_linked && !why.empty()) warning("leaderboard: lost the link to " + m_config.leaderboardServer + ": " + why + " (scores wait here)");
    else if (!why.empty() && !m_linkWarned) warning("leaderboard: can't link to " + m_config.leaderboardServer + ": " + why);
    if (!why.empty()) m_linkWarned = true;
    if (m_link) m_link->disconnect();
    if (m_linkTransport) {
        std::vector<net::NetEvent> ignored; // flush the goodbye
        m_linkTransport->poll(ignored);
    }
    m_link.reset();
    m_linkSecure.reset();
    m_linkTransport.reset();
    m_linked = false;
    m_linkRequests.clear();
    m_nextLinkTry = m_now + retryIn;
}

void DedicatedServer::sendLink(uint16_t kind, const std::vector<uint8_t>& payload) {
    if (m_link && m_link->status() == net::NetClient::Status::Connected) m_link->sendEvent(kind, payload);
}

void DedicatedServer::onLinkEvent(const net::GameEventMsg& e) {
    if (e.kind == kEventServiceWelcome) {
        const auto w = decodeServiceWelcome(e.payload);
        if (!w || !w->ok) {
            warning("leaderboard: " + m_config.leaderboardServer + " refused the link: " + (w ? w->error : std::string("damaged answer")));
            m_linkRefused = true; // dropped after update(): the client is still in its own call here
            return;
        }
        m_linked = true;
        m_linkWarned = false;
        m_nextRefresh = 0.0;
        info("leaderboard: linked to " + m_config.leaderboardServer + (m_linkQueue.empty() ? "" : "; sending " + std::to_string(m_linkQueue.size()) + " waiting score(s)"));
        for (const ServiceSubmit& s : m_linkQueue) sendLink(kEventServiceSubmit, encode(s));
        m_linkQueue.clear();
        return;
    }
    if (e.kind != kEventServiceReply) return;
    const auto r = decodeServiceReply(e.payload);
    if (!r) return;
    // Our copy of that board follows the shared one (without passing it on again).
    if (r->reply.error.empty() && !r->reply.board.empty()) m_leaderboards.replaceTop(r->reply.board, r->reply.entries);
    auto it = m_linkRequests.find(r->request);
    if (it == m_linkRequests.end()) return;
    const int player = it->second;
    m_linkRequests.erase(it);
    if (player >= 0 && m_net) m_net->sendEventTo(static_cast<uint8_t>(player), kEventLeaderboardReply, encode(r->reply));
}

// Leaderboard server: what linked game servers send. Not theirs: false.
bool DedicatedServer::onServiceEvent(const net::GameEventMsg& e) {
    if (e.kind != kEventServiceHello && e.kind != kEventServiceSubmit && e.kind != kEventServiceQuery) return false;
    if (e.kind == kEventServiceHello) {
        const auto h = decodeServiceHello(e.payload);
        ServiceWelcome w;
        if (!m_config.hasRole("leaderboard")) w.error = "this server has no leaderboard role";
        else if (m_config.serviceKey.empty()) w.error = "this server takes no game servers' scores (no serviceKey)";
        else if (!h || h->key.size() != m_config.serviceKey.size()) w.error = "wrong service key";
        else {
            unsigned char diff = 0; // the same time whatever matches
            for (size_t i = 0; i < h->key.size(); ++i) diff |= static_cast<unsigned char>(h->key[i] ^ m_config.serviceKey[i]);
            if (diff) w.error = "wrong service key";
        }
        w.ok = w.error.empty();
        m_net->sendEventTo(e.fromPlayer, kEventServiceWelcome, encode(w));
        if (w.ok) {
            m_serviceWait.erase(e.fromPlayer);
            m_services.insert(e.fromPlayer);
            info("leaderboard: game server " + playerName(e.fromPlayer) + " linked (" + std::to_string(m_services.size()) + " now)");
        } else {
            warning("leaderboard: refused " + playerName(e.fromPlayer) + " from " + m_net->address(e.fromPlayer) + ": " + w.error);
            m_net->kick(e.fromPlayer, w.error);
        }
        return true;
    }
    if (!m_services.count(e.fromPlayer)) return true; // only linked game servers post or ask this way
    if (e.kind == kEventServiceSubmit) {
        const auto s = decodeServiceSubmit(e.payload);
        if (!s || !Leaderboard::validBoardName(s->board)) return true;
        const uint64_t now = unixTime();
        const uint64_t when = s->time > now + 86400 || s->time + uint64_t{86400} * 365 < now ? now : s->time; // a clock far off: now
        m_leaderboards.submit(s->board, s->player, s->score, when);
        // Every linked game server's copy of that board follows.
        const ServiceReply r{ 0, LeaderboardReply{ s->board, m_leaderboards.top(s->board, kMaxLeaderboardReply), {} } };
        for (uint8_t id : m_services) m_net->sendEventTo(id, kEventServiceReply, encode(r));
        return true;
    }
    const auto q = decodeServiceQuery(e.payload);
    if (!q) return true;
    ServiceReply r;
    r.request = q->request;
    r.reply.board = q->board;
    r.reply.entries = m_leaderboards.top(q->board, q->count);
    m_net->sendEventTo(e.fromPlayer, kEventServiceReply, encode(r));
    return true;
}

// A player who has been here before starts where they left (returnPlayers).
void DedicatedServer::returnPlayer(uint8_t id) {
    if (!m_config.returnPlayers) return;
    auto it = m_present.find(id);
    if (it == m_present.end()) return;
    const std::optional<PlayerRecord> r = playerRecord(it->second.name);
    if (!r || !r->hasPosition || r->visits < 2) return;
    if (m_net->placePlayer(id, r->position)) {
        char pos[64];
        std::snprintf(pos, sizeof(pos), "%.1f, %.1f, %.1f", static_cast<double>(r->position.x), static_cast<double>(r->position.y),
                      static_cast<double>(r->position.z));
        info(it->second.name + " is back: starting where they left (" + pos + ")");
    }
}

void DedicatedServer::savePlayer(uint8_t id, bool leaving) {
    auto it = m_present.find(id);
    if (it == m_present.end()) return;
    Present& p = it->second;
    std::optional<PlayerRecord> known;
    if (m_store && storage::Store::validKey(foldName(p.name))) known = playerToChange(p.name);
    if (known) {
        PlayerRecord& r = *known;
        r.name = p.name;
        r.lastSeen = unixTime();
        if (r.firstSeen == 0) r.firstSeen = r.lastSeen;
        r.playSeconds += std::max(0.0, m_now - p.since);
        if (p.hasPosition) {
            r.position = p.position;
            r.hasPosition = true;
        }
        if (!m_store->put("players", foldName(p.name), toJson(r))) warning("players: " + m_store->lastError());
    }
    p.since = m_now;
    if (leaving) m_present.erase(it);
}

std::string DedicatedServer::backup(std::string* error) {
    auto fail = [&](const std::string& e) {
        if (error) *error = e;
        return std::string();
    };
    if (!m_store) return fail("no store");
    if (!m_store->canBackup()) return fail(std::string("a ") + m_store->backendName() + " store is backed up with the database's own tools");
    std::string path = (std::filesystem::path(backupDir()) / ("server-" + stamp() + ".db")).string();
    if (!m_store->backup(path)) return fail(m_store->lastError());
    pruneBackups();
    return path;
}

void DedicatedServer::pruneBackups() {
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(backupDir(), ec)) {
        const std::string n = e.path().filename().string();
        if (e.is_regular_file() && n.rfind("server-", 0) == 0 && n.size() > 3 && n.compare(n.size() - 3, 3, ".db") == 0) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end()); // oldest first: the names are times
    const size_t keep = std::max<size_t>(1, m_config.backups);
    for (size_t i = 0; i + keep < files.size(); ++i) std::filesystem::remove(files[i], ec);
}

void DedicatedServer::onEvent(const net::GameEventMsg& e) {
    if (onServiceEvent(e)) return;
    if (m_serviceWait.count(e.fromPlayer)) return; // it says it is a game server and hasn't shown its key: no one's player
    if (e.kind == kEventCrashUpload || e.kind == kEventCrashResult) {
        // For this server only, never passed on: a crash report can hold a player's file paths.
        if (e.kind == kEventCrashUpload && m_crashes) onCrashUpload(e);
        return;
    }
    const bool board = e.kind == kEventLeaderboardSubmit || e.kind == kEventLeaderboardQuery || e.kind == kEventLeaderboardReply ||
                       e.kind == kEventRunUpload || e.kind == kEventRunResult;
#if KHY_ENABLE_LUA
    if (m_scripts && (e.kind == script_net::kScriptEvent || e.kind == script_net::kScriptCall || e.kind == net::kTableSubscribe ||
                      e.kind == net::kTableUnsubscribe)) {
        // A client's net.send, net.call and net.watch are for the server's scripts, as they are for a host's.
        m_scripts->netMessage(e);
        return;
    }
#endif
    if (e.kind == script_net::kScriptReply || e.kind == net::kTableRows || e.kind == net::kTableUnsubscribe)
        return; // from the server, or for its scripts: never passed between players
    if (e.kind == net::kTableSubscribe) {
        if (const auto s = net::tables_wire::decodeSubscribe(e.payload, net::TableLimits{}))
            m_net->sendEventTo(e.fromPlayer, net::kTableRows, net::tables_wire::error(s->sub, "this server runs no scripts, so it has no synced tables"));
        return;
    }
    if (e.kind == script_net::kScriptCall) {
#if KHY_ENABLE_LUA
        // Not a message for the others: say at once that nothing here answers it.
        if (const auto call = ScriptCalls::decodeCall(e.payload))
            m_net->sendEventTo(e.fromPlayer, script_net::kScriptReply,
                               ScriptCalls::encodeReply({ call->id, ScriptCalls::Status::NoHandler,
                                                          ScriptVM::encodeString("this server runs no scripts, so nothing answers '" + call->name + "'") }));
#endif
        return;
    }
    if (!board) {
        // No game code on a plain server: a player's event goes to the others, as a host would pass it on.
        m_net->relayEvent(e);
        return;
    }
    const bool shared = !m_config.leaderboardServer.empty();
    if (!m_config.hasRole("leaderboard") && !shared) return;
    if (shared && m_linked && e.kind == kEventLeaderboardQuery) {
        // Asked of the shared leaderboard; the answer goes back to this player.
        if (const auto q = decodeLeaderboardQuery(e.payload)) {
            const uint32_t request = m_nextRequest++;
            m_linkRequests[request] = e.fromPlayer;
            sendLink(kEventServiceQuery, encode(ServiceQuery{ request, q->board, q->count }));
            return;
        }
    }
    if (e.kind == kEventRunUpload) {
        onRunUpload(e);
        return;
    }
    if (e.kind == kEventLeaderboardQuery) {
        const auto q = decodeLeaderboardQuery(e.payload);
        LeaderboardReply r;
        if (!q) r.error = "damaged query";
        else {
            r.board = q->board;
            r.entries = m_leaderboards.top(q->board, q->count);
        }
        m_net->sendEventTo(e.fromPlayer, kEventLeaderboardReply, encode(r));
    } else if (e.kind == kEventLeaderboardSubmit) {
        const auto s = decodeLeaderboardSubmit(e.payload);
        LeaderboardReply r;
        if (!s) r.error = "damaged score";
        else {
            r.board = s->board;
            if (m_config.verify.find(s->board)) r.error = "this board only takes verified runs: send the replay";
            else if (!m_config.clientScores) r.error = "this server takes scores from the game, not from players";
            else if (!Leaderboard::validBoardName(s->board)) r.error = "no such board";
            else {
                std::string name;
                for (const net::RemotePlayer& p : m_net->players(m_now))
                    if (p.id == e.fromPlayer) name = p.name;
                m_leaderboards.submit(s->board, name, s->score, unixTime());
                r.entries = m_leaderboards.top(s->board, kMaxLeaderboardReply);
            }
        }
        m_net->sendEventTo(e.fromPlayer, kEventLeaderboardReply, encode(r));
    }
    // A reply sent by a client: not a server's business; dropped.
}

std::string DedicatedServer::playerName(int id) const {
    if (m_net)
        for (const net::RemotePlayer& p : m_net->players(m_now))
            if (p.id == id) return p.name;
    return {};
}

void DedicatedServer::onRunUpload(const net::GameEventMsg& e) {
    const auto u = decodeRunUpload(e.payload);
    if (!u) return; // damaged: nothing to answer to
    RunResult r;
    r.board = u->board;
    r.upload = u->upload;
    // The rest of a run already refused: one answer is enough.
    if (const auto it = m_runRefused.find(e.fromPlayer); it != m_runRefused.end() && it->second == u->upload) return;
    auto refuse = [&](const std::string& why) {
        r.status = RunResult::Status::Refused;
        r.reason = why;
        m_runInbox.erase(e.fromPlayer);
        m_runRefused[e.fromPlayer] = u->upload;
        m_net->sendEventTo(e.fromPlayer, kEventRunResult, encode(r));
    };
    if (!m_verifier || !m_config.verify.find(u->board)) return refuse("this server doesn't verify runs for '" + u->board + "'");
    RunInbox& in = m_runInbox[e.fromPlayer];
    if (u->part == 0 || in.upload != u->upload || in.board != u->board || in.parts.size() != u->parts) {
        // A new run (or the start of one again): one at a time per player.
        for (const auto& [id, pending] : m_runPending)
            if (pending.first == e.fromPlayer) return refuse("your last run is still being verified");
        if (static_cast<size_t>(u->parts) * kRunPartBytes > static_cast<size_t>(m_config.verify.maxReplayKB) * 1024 + kRunPartBytes)
            return refuse("the run is bigger than this server takes (" + std::to_string(m_config.verify.maxReplayKB) + " KB)");
        in = RunInbox{};
        in.name = playerName(e.fromPlayer);
        in.board = u->board;
        in.upload = u->upload;
        in.parts.assign(u->parts, std::string());
    }
    std::string& part = in.parts[u->part];
    if (part.empty() && !u->bytes.empty()) ++in.received;
    in.bytes += u->bytes.size() - part.size();
    part.assign(u->bytes.begin(), u->bytes.end());
    in.last = m_now;
    if (in.received < in.parts.size() && !(in.parts.size() == 1 && u->bytes.empty())) return;
    std::string text;
    text.reserve(in.bytes);
    for (const std::string& p : in.parts) text += p;
    std::string why;
    const uint32_t id = m_verifier->submit(e.fromPlayer, in.name, in.board, text, why);
    const RunInbox done = std::move(in);
    m_runInbox.erase(e.fromPlayer);
    if (!id) return refuse(why);
    m_runPending[id] = { e.fromPlayer, RunPending{ done.name, done.upload } };
    info("verified runs: " + done.name + "'s run for " + done.board + " is queued (" + std::to_string(text.size() / 1024) + " KB, " +
         std::to_string(m_verifier->waiting()) + " waiting)");
    r.status = RunResult::Status::Queued;
    m_net->sendEventTo(e.fromPlayer, kEventRunResult, encode(r));
}

void DedicatedServer::onCrashUpload(const net::GameEventMsg& e) {
    const auto u = decodeCrashUpload(e.payload);
    if (!u) return;
    CrashResult r;
    r.upload = u->upload;
    if (const auto it = m_crashRefused.find(e.fromPlayer); it != m_crashRefused.end() && it->second == u->upload) return;
    auto refuse = [&](const std::string& why) {
        r.status = CrashResult::Status::Refused;
        r.reason = why;
        m_crashInbox.erase(e.fromPlayer);
        m_crashRefused[e.fromPlayer] = u->upload;
        m_net->sendEventTo(e.fromPlayer, kEventCrashResult, encode(r));
    };
    CrashInboxFile& in = m_crashInbox[e.fromPlayer];
    if (u->part == 0 || in.upload != u->upload || in.file != u->file || in.parts.size() != u->parts) {
        // A new file (one at a time per player): checked before its parts are kept.
        if (const auto no = m_crashes->refuse(u->file, static_cast<size_t>(u->parts - 1) * kCrashPartBytes)) return refuse(*no);
        in = CrashInboxFile{};
        in.name = playerName(e.fromPlayer);
        in.file = u->file;
        in.upload = u->upload;
        in.parts.assign(u->parts, std::string());
    }
    std::string& part = in.parts[u->part];
    if (part.empty() && !u->bytes.empty()) ++in.received;
    in.bytes += u->bytes.size() - part.size();
    part.assign(u->bytes.begin(), u->bytes.end());
    in.last = m_now;
    if (in.received < in.parts.size() && !(in.parts.size() == 1 && u->bytes.empty())) return;
    std::string contents;
    contents.reserve(in.bytes);
    for (const std::string& p : in.parts) contents += p;
    const CrashInboxFile done = std::move(in);
    m_crashInbox.erase(e.fromPlayer);
    std::string why;
    const std::string path = m_crashes->store(done.name, done.file, contents, unixTime(), &why);
    if (path.empty()) return refuse(why);
    info("crash reports: " + done.file + " from " + done.name + " (" + std::to_string(contents.size() / 1024) + " KB) -> " + path);
    r.status = CrashResult::Status::Stored;
    m_net->sendEventTo(e.fromPlayer, kEventCrashResult, encode(r));
}

void DedicatedServer::dropStalledCrashUploads() {
    for (auto it = m_crashInbox.begin(); it != m_crashInbox.end();) {
        if (m_now - it->second.last <= 30.0) {
            ++it;
            continue;
        }
        if (m_net && playerName(it->first) == it->second.name) {
            CrashResult r;
            r.upload = it->second.upload;
            r.reason = std::to_string(it->second.parts.size() - it->second.received) + " part(s) never came; send it again";
            m_net->sendEventTo(static_cast<uint8_t>(it->first), kEventCrashResult, encode(r));
            m_crashRefused[it->first] = it->second.upload;
        }
        it = m_crashInbox.erase(it);
    }
}

void DedicatedServer::collectVerifiedRuns() {
    // Parts of a run that stopped coming (the player left, or gave up).
    for (auto it = m_runInbox.begin(); it != m_runInbox.end();) {
        if (m_now - it->second.last <= 30.0) {
            ++it;
            continue;
        }
        // Say so, if they're still here: they can send it again.
        if (m_net && playerName(it->first) == it->second.name) {
            RunResult r;
            r.board = it->second.board;
            r.upload = it->second.upload;
            r.status = RunResult::Status::Refused;
            r.reason = std::to_string(it->second.parts.size() - it->second.received) + " part(s) of the run never came; send it again";
            m_net->sendEventTo(static_cast<uint8_t>(it->first), kEventRunResult, encode(r));
            m_runRefused[it->first] = it->second.upload;
        }
        it = m_runInbox.erase(it);
    }
    for (RunVerifier::Result& v : m_verifier->poll()) {
        const auto pending = m_runPending.find(v.id);
        const int player = pending != m_runPending.end() ? pending->second.first : v.player;
        const uint32_t upload = pending != m_runPending.end() ? pending->second.second.upload : 0;
        if (pending != m_runPending.end()) m_runPending.erase(pending);
        RunResult r;
        r.board = v.board;
        r.upload = upload;
        if (v.outcome == RunVerifier::Outcome::Verified) {
            m_leaderboards.submit(v.board, v.playerName, v.score, unixTime());
            r.status = RunResult::Status::Verified;
            r.score = v.score;
            r.rank = static_cast<uint16_t>(m_leaderboards.rank(v.board, v.playerName).value_or(0));
            info("verified runs: " + v.playerName + " on " + v.board + ": verified, " + std::to_string(v.score) + " (" +
                 std::to_string(static_cast<int>(v.seconds)) + " s to check)");
        } else {
            r.status = RunResult::Status::Rejected;
            r.reason = v.reason;
            warning("verified runs: " + v.playerName + " on " + v.board + ": rejected: " + v.reason + " (kept: " + v.replayPath + ")");
        }
        // Only to the same player: an id can belong to someone else after a leave and a join.
        if (m_net && playerName(player) == v.playerName) m_net->sendEventTo(static_cast<uint8_t>(player), kEventRunResult, encode(r));
    }
}

int DedicatedServer::findPlayer(const std::string& idOrName) const {
    if (!m_net) return -1;
    const std::string folded = foldName(idOrName);
    for (const net::RemotePlayer& p : m_net->players(m_now))
        if (std::to_string(p.id) == idOrName || foldName(p.name) == folded) return p.id;
    return -1;
}

bool DedicatedServer::save(std::string* error) {
    std::string e;
    bool ok = m_access.save(accessPath(), &e);
    if (ok && m_config.hasRole("leaderboard") && m_store) ok = m_leaderboards.save(*m_store, &e);
    if (ok)
        for (const auto& [id, p] : m_present) savePlayer(id, false);
    if (ok && !saveWorld()) {
        ok = false;
        e = "world: " + (m_store ? m_store->lastError() : std::string("no store"));
    }
    if (!ok && error) *error = e;
    return ok;
}

// What the scripts spawned, in the store (worldSave). True when there was nothing to save.
bool DedicatedServer::saveWorld() {
#if KHY_ENABLE_LUA
    if (!m_config.worldSave || !m_scripts || !m_store || m_worldReset || m_worldHeld) return true;
    if (!m_store->put("world", "scripts", m_scripts->saveWorld())) {
        warning("world save: " + m_store->lastError());
        return false;
    }
#endif
    return true;
}

std::string DedicatedServer::command(const std::string& line) {
    std::string rest;
    const std::vector<std::string> w = words(line, 2, rest);
    if (w.empty()) return {};
    const std::string& cmd = w[0];
    const std::string arg = w.size() > 1 ? w[1] : std::string();
    const std::string tail = rest; // text after the second word
    auto saveAccess = [&](const std::string& done) {
        std::string error;
        return m_access.save(accessPath(), &error) ? done : done + " (but not saved: " + error + ")";
    };

    if (cmd == "help")
        return std::string("status | players | kick <id|name> [reason] | ban <id|name|address> [reason] | unban <name|address> | bans | admin <name> | "
                           "allow <name> | say <text> | mute <id|name> | unmute <id|name> | top <board> | seen <name> | world [reset] | save | backup | stop") +
               (m_config.hasRole("scripts") ? " | scripts | reload [file] | lua <code>" : "") + (m_config.relay.empty() ? "" : " | code");
    if (cmd == "code") {
        if (m_config.relay.empty()) return "no join code: set a relay (\"relay\" in server.json, KHY_SERVER_RELAY, --relay)";
        const std::string code = joinCode();
        return code.empty() ? "no join code yet: waiting for relay " + m_config.relay : "join code: " + code + " (players type it in Multiplayer)";
    }
#if KHY_ENABLE_LUA
    if (cmd == "scripts" || cmd == "reload" || cmd == "lua") {
        if (!m_scripts) return "this server has no scripts role";
        return m_scripts->command(cmd, arg + (tail.empty() ? "" : " " + tail));
    }
#endif
    if (cmd == "status") {
        std::string s = m_config.name + ": ";
        if (m_net) s += std::to_string(m_net->clientCount()) + "/" + std::to_string(m_config.maxPlayers) + " players on UDP " + std::to_string(m_config.port);
        if (m_net) s += ", " + std::to_string(m_net->badPackets()) + " bad packets, " + std::to_string(m_net->refusedMoves()) + " moves refused";
        if (m_directory) s += (m_net ? "; " : "") + std::string("directory: ") + std::to_string(m_directory->registry().size()) + " servers listed";
        if (m_config.hasRole("leaderboard")) s += "; " + std::to_string(m_leaderboards.boards().size()) + " leaderboards";
#if KHY_ENABLE_LUA
        if (m_scripts) s += "; " + std::to_string(m_scripts->scripts().size()) + " scripts, " + std::to_string(m_scripts->bodyCount()) + " bodies";
#endif
        if (m_store) s += std::string("; storage: ") + m_store->backendName();
        if (m_relayHost) s += "; join code: " + (joinCode().empty() ? std::string("waiting for the relay") : joinCode());
        if (m_relayService && m_relayService->core())
            s += "; relay: " + std::to_string(m_relayService->core()->servers()) + " servers, " + std::to_string(m_relayService->core()->sessions()) +
                 " players relayed";
        return s;
    }
    if (cmd == "players") {
        if (!m_net) return "no players on a directory-only server";
        std::string s;
        for (const net::RemotePlayer& p : m_net->players(m_now)) {
            const net::PeerStats st = m_net->stats(p.id);
            s += (s.empty() ? "" : "\n") + std::to_string(p.id) + "  " + p.name + "  " + m_net->address(p.id) + "  " + std::to_string(static_cast<int>(st.rttMs)) + " ms";
        }
        return s.empty() ? "nobody is here" : s;
    }
    if (cmd == "kick" || cmd == "ban") {
        if (arg.empty()) return "usage: " + cmd + " <id|name" + (cmd == "ban" ? "|address" : "") + "> [reason]";
        const int id = findPlayer(arg);
        if (cmd == "kick") {
            if (id < 0) return "no player '" + arg + "' (players lists them)";
            m_net->kick(static_cast<uint8_t>(id), tail.empty() ? "kicked by the server" : "kicked: " + tail);
            return "kicked " + arg;
        }
        std::string name, address;
        if (id >= 0) {
            for (const net::RemotePlayer& p : m_net->players(m_now))
                if (p.id == id) name = p.name;
            address = m_net->address(static_cast<uint8_t>(id));
            if (address.rfind("loopback:", 0) == 0) address.clear(); // tests: not a real address
        } else if (arg.find_first_not_of("0123456789.:abcdefABCDEF") == std::string::npos && arg.find('.') != std::string::npos) {
            address = arg; // an IP of someone not here
        } else {
            name = arg; // a name of someone not here
        }
        m_access.ban(name, address, tail);
        if (id >= 0) m_net->kick(static_cast<uint8_t>(id), tail.empty() ? "you are banned from this server" : "you are banned from this server: " + tail);
        return saveAccess("banned " + (name.empty() ? address : name + (address.empty() ? "" : " (" + address + ")")));
    }
    if (cmd == "unban") {
        if (arg.empty()) return "usage: unban <name|address>";
        const size_t n = m_access.unban(arg);
        return n ? saveAccess("unbanned " + arg) : "'" + arg + "' isn't banned";
    }
    if (cmd == "bans") {
        std::string s;
        for (const ServerAccess::Ban& b : m_access.bans())
            s += (s.empty() ? "" : "\n") + (b.name.empty() ? "-" : b.name) + "  " + (b.address.empty() ? "-" : b.address) + "  " + b.reason;
        return s.empty() ? "no bans" : s;
    }
    if (cmd == "admin" || cmd == "allow") {
        if (arg.empty()) return "usage: " + cmd + " <name>";
        if (cmd == "admin") m_access.addAdmin(arg);
        else m_access.allow(arg);
        return saveAccess(cmd == "admin" ? arg + " is an admin" : arg + " may join (only listed players may, now)");
    }
    if (cmd == "mute" || cmd == "unmute") {
        if (arg.empty()) return "usage: " + cmd + " <id|name>";
        const int id = findPlayer(arg);
        if (id < 0) return "no player '" + arg + "' (players lists them)";
        if (cmd == "mute") m_net->voice.muted.insert(static_cast<uint8_t>(id));
        else m_net->voice.muted.erase(static_cast<uint8_t>(id));
        return arg + (cmd == "mute" ? "'s voice isn't passed on (until they leave, or unmute)" : " can be heard again");
    }
    if (cmd == "say") {
        const std::string msg = arg + (tail.empty() ? "" : " " + tail);
        if (msg.empty()) return "usage: say <text>";
        if (!m_net) return "no players on a directory-only server";
        m_net->sendEvent(net::kEventServerMessage, text(msg));
        return "said: " + msg;
    }
    if (cmd == "top") {
        if (!m_config.hasRole("leaderboard")) return "this server has no leaderboard role";
        if (arg.empty()) {
            std::string s;
            for (const std::string& b : m_leaderboards.boards()) s += (s.empty() ? "" : ", ") + b;
            return s.empty() ? "no leaderboards yet" : "boards: " + s;
        }
        std::string s;
        size_t rank = 1;
        for (const Leaderboard::Entry& e : m_leaderboards.top(arg, 10)) s += (s.empty() ? "" : "\n") + std::to_string(rank++) + ". " + e.name + "  " + std::to_string(e.score);
        return s.empty() ? "'" + arg + "' has no scores" : s;
    }
    if (cmd == "seen") {
        if (arg.empty()) return "usage: seen <name>";
        const std::string name = arg + (tail.empty() ? "" : " " + tail);
        const std::optional<PlayerRecord> r = playerRecord(name);
        if (!r) return "'" + name + "' hasn't been here" + (m_store && !m_store->lastError().empty() ? " (" + m_store->lastError() + ")" : "");
        const uint64_t now = unixTime();
        auto ago = [&](uint64_t t) {
            const uint64_t d = now > t ? now - t : 0;
            if (d < 120) return std::to_string(d) + " s ago";
            if (d < 7200) return std::to_string(d / 60) + " min ago";
            if (d < 172800) return std::to_string(d / 3600) + " h ago";
            return std::to_string(d / 86400) + " days ago";
        };
        std::string s = r->name + ": " + std::to_string(r->visits) + (r->visits == 1 ? " visit" : " visits") + ", played " +
                        std::to_string(static_cast<uint64_t>(r->playSeconds) / 60) + " min, first " + ago(r->firstSeen) + ", last " + ago(r->lastSeen);
        for (const auto& [id, p] : m_present)
            if (foldName(p.name) == foldName(name)) s += " (here now, player " + std::to_string(id) + ")";
        if (r->hasPosition) {
            char pos[96];
            std::snprintf(pos, sizeof(pos), "; left at %.1f, %.1f, %.1f", static_cast<double>(r->position.x), static_cast<double>(r->position.y),
                          static_cast<double>(r->position.z));
            s += pos;
        }
        return s;
    }
    if (cmd == "backup") {
        std::string error;
        const std::string path = backup(&error);
        return path.empty() ? "no backup: " + error : "backed up to " + path;
    }
    if (cmd == "world") {
        if (!m_store) return "no store";
        if (arg == "reset") {
            m_store->erase("world", "scripts");
            m_worldReset = true; // not saved again until the next start
            return "world save removed: the next start begins fresh (until then nothing more is saved)";
        }
#if KHY_ENABLE_LUA
        if (!m_scripts) return "this server has no scripts role";
        const std::optional<std::string> saved = m_store->get("world", "scripts");
        return std::string("world save ") + (m_config.worldSave ? "on" : "off") + "; " + std::to_string(m_scripts->restoredCount()) +
               " object(s) restored at start; last save " + (saved ? std::to_string(saved->size()) + " bytes" : std::string("none")) + " (world reset: start fresh)";
#else
        return "this server has no scripts role";
#endif
    }
    if (cmd == "save") {
        std::string error;
        return save(&error) ? "saved to " + m_config.saveDir : "not saved: " + error;
    }
    if (cmd == "stop" || cmd == "quit" || cmd == "exit") {
        m_stopRequested = true;
        return "stopping";
    }
    return "unknown command '" + cmd + "' (help lists them)";
}

void DedicatedServer::stop(const std::string& reason) {
    if (!m_started) return;
    m_started = false;
#if KHY_ENABLE_LUA
    saveWorld(); // before the scripts' things go
    if (m_link) dropLink(0.0, "");
    if (m_scripts) m_scripts->shutdown(); // their Shutdown hook, while the players are still here
    m_scripts.reset();
#endif
    m_verifier.reset(); // kills verifies still running; their runs stay in <saveDir>/runs
    m_runPending.clear();
    m_runInbox.clear();
    m_runRefused.clear();
    m_crashInbox.clear();
    m_crashRefused.clear();
    m_crashes.reset();
    trackPositions();
    while (!m_present.empty()) savePlayer(m_present.begin()->first, true); // before the kicks: they may not report leaving
    if (m_relayHost) m_relayHost->stop(); // the code is free at once, not in 30 s
    m_relayHost.reset();
    if (m_raw) m_raw->onRaw = nullptr;
    if (m_relayService) m_relayService->stop();
    m_relayService.reset();
    if (m_net) {
        for (const net::RemotePlayer& p : m_net->players(m_now)) m_net->kick(p.id, reason);
        // Flush the goodbyes before the socket closes.
        std::vector<net::NetEvent> ignored;
        m_transport.poll(ignored);
        m_net->stop();
        m_net.reset();
    }
    m_secure.reset();
    if (m_publisher) m_publisher->stop();
    m_publisher.reset();
    if (m_directory) m_directory->stop();
    m_directory.reset();
    std::string error;
    if (!save(&error)) warning("on stop: " + error);
    if (m_backups) {
        const std::string path = backup(&error);
        if (path.empty()) warning("backup on stop: " + error);
        else info("backup: " + path);
    }
    m_visibility.reset();
    m_moveCheck.reset();
    m_world.reset();
    m_store.reset();
}

} // namespace khy::server
