// Row 83 (server kit): a server, a relay and a directory started together on one machine
// (build-setup/docker/server/docker-compose.kit.yml). The directory lists servers from its own network at its
// public name (DirectoryRegistry::setLocalHost); anyone else still only where their packets come from.
#include "khy/server/Directory.h"
#include "khy/server/ServerConfig.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

using namespace khy::server;

namespace {

DirectoryEntry entry(const char* name, uint16_t port) {
    DirectoryEntry e;
    e.name = name;
    e.game = "khy";
    e.port = port;
    e.maxPlayers = 16;
    e.protocol = 1;
    return e;
}

} // namespace

TEST(ServerKit, PrivateAndLoopbackAddressesAreKnown) {
    for (const char* a : { "127.0.0.1", "10.1.2.3", "172.16.0.5", "172.31.255.1", "192.168.1.20", "169.254.3.4", "100.64.0.1", "::1",
                           "fd12:3456::1", "fe80::1", "::ffff:192.168.0.7" })
        EXPECT_TRUE(DirectoryRegistry::isPrivateAddress(a)) << a;
    for (const char* a : { "198.51.100.1", "172.32.0.1", "172.15.9.9", "8.8.8.8", "2001:db8::1", "::ffff:203.0.113.5", "1.2.3", "300.1.1.1", "" })
        EXPECT_FALSE(DirectoryRegistry::isPrivateAddress(a)) << a;
}

TEST(ServerKit, ADirectoryListsItsOwnNetworksServersAtItsPublicName) {
    DirectoryRegistry reg;
    EXPECT_EQ(reg.heartbeat(entry("Inside", 27960), "172.18.0.3", 0.0), "");
    EXPECT_EQ(reg.list("khy")[0].address, "172.18.0.3") << "no public name set: as before";
    reg.setLocalHost("play.example.org");
    EXPECT_EQ(reg.heartbeat(entry("Inside", 27960), "172.18.0.3", 1.0), "");
    EXPECT_EQ(reg.heartbeat(entry("Outside", 27960), "198.51.100.7", 1.0), "");
    std::map<std::string, std::string> at;
    for (const DirectoryEntry& e : reg.list("khy")) at[e.name] = e.address;
    EXPECT_EQ(at["Inside"], "play.example.org");
    EXPECT_EQ(at["Outside"], "198.51.100.7") << "a public source is never renamed";
    // Leaving still goes by where it really comes from.
    EXPECT_FALSE(reg.bye("play.example.org", 27960));
    EXPECT_TRUE(reg.bye("172.18.0.3", 27960));
    EXPECT_EQ(reg.size(), 1u);
}

TEST(ServerKit, ThePerAddressCapCountsRealSources) {
    DirectoryRegistry reg;
    reg.setLocalHost("play.example.org");
    // Two machines of the operator's LAN, each with its full share: both listed under the public name.
    for (uint16_t i = 0; i < DirectoryRegistry::kMaxPerAddress; ++i) {
        EXPECT_EQ(reg.heartbeat(entry("a", static_cast<uint16_t>(27960 + i)), "192.168.1.10", 0.0), "");
        EXPECT_EQ(reg.heartbeat(entry("b", static_cast<uint16_t>(28960 + i)), "192.168.1.11", 0.0), "");
    }
    EXPECT_NE(reg.heartbeat(entry("a", 29999), "192.168.1.10", 0.0), "");
}

TEST(ServerKit, TheDirectoryHostIsASetting) {
    std::vector<std::string> errors;
    ServerConfig file;
    EXPECT_TRUE(file.loadJson(R"({"roles":["directory"],"directoryHost":"list.example.org"})", errors));
    EXPECT_EQ(file.directoryHost, "list.example.org");
    ServerConfig env;
    std::map<std::string, std::string> vars{ { "KHY_SERVER_DIRECTORY_HOST", "env.example.org" } };
    EXPECT_TRUE(env.applyEnv([&](const char* k) -> const char* { auto it = vars.find(k); return it == vars.end() ? nullptr : it->second.c_str(); }, errors));
    EXPECT_EQ(env.directoryHost, "env.example.org");
    ServerConfig flag;
    EXPECT_TRUE(flag.applyArgs({ "--directory-host", "flag.example.org" }, errors));
    EXPECT_EQ(flag.directoryHost, "flag.example.org");
    EXPECT_TRUE(errors.empty()) << errors.front();
    EXPECT_NE(ServerConfig::usage().find("--directory-host"), std::string::npos);
}

// Live test 20 Dec: inside the kit the server reaches the relay by its service name, players by the public name;
// the join codes must end in the public one (relayName), and relayName alone is a mistake.
TEST(ServerKit, JoinCodesEndInTheRelaysPublicName) {
    std::vector<std::string> errors;
    ServerConfig file;
    EXPECT_TRUE(file.loadJson(R"({"roles":["players"],"relay":"relay:27970","relayName":"play.example.org"})", errors));
    EXPECT_EQ(file.relayName, "play.example.org");
    EXPECT_TRUE(file.validate(errors));
    EXPECT_NE(file.describe().find("@play.example.org"), std::string::npos);
    ServerConfig env;
    std::map<std::string, std::string> vars{ { "KHY_SERVER_RELAY", "relay" }, { "KHY_SERVER_RELAY_NAME", "env.example.org:28000" } };
    EXPECT_TRUE(env.applyEnv([&](const char* k) -> const char* { auto it = vars.find(k); return it == vars.end() ? nullptr : it->second.c_str(); }, errors));
    EXPECT_EQ(env.relayName, "env.example.org:28000");
    ServerConfig flag;
    EXPECT_TRUE(flag.applyArgs({ "--relay", "relay", "--relay-name", "flag.example.org" }, errors));
    EXPECT_EQ(flag.relayName, "flag.example.org");
    EXPECT_TRUE(errors.empty()) << errors.front();
    EXPECT_NE(ServerConfig::usage().find("--relay-name"), std::string::npos);
    ServerConfig alone;
    std::vector<std::string> aloneErrors;
    EXPECT_TRUE(alone.loadJson(R"({"roles":["players"],"relayName":"play.example.org"})", aloneErrors));
    EXPECT_FALSE(alone.validate(aloneErrors));
}
