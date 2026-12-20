// Row 83: what a server list shows and joins (khy/net/ServerBrowser.h), the same rules for the Network panel, the game
// menu's Play online page and KHY_NET=list. Addresses are documentation ones (192.0.2.0/24, 2001:db8::/32).
#include "khy/net/ServerBrowser.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using khy::server::DirectoryEntry;

namespace {

constexpr uint32_t kOurs = 13;

DirectoryEntry listed(const char* name, uint16_t players, uint16_t maxPlayers) {
    DirectoryEntry e;
    e.name = name;
    e.game = "surf_demo";
    e.address = "192.0.2.10";
    e.port = 27960;
    e.players = players;
    e.maxPlayers = maxPlayers;
    e.protocol = kOurs;
    return e;
}

} // namespace

TEST(ServerBrowser, EachServerSaysWhyItCannotBeJoined) {
    std::vector<DirectoryEntry> list = { listed("Beach", 2, 8), listed("Packed", 8, 8), listed("Newer", 0, 8), listed("Locked", 1, 8) };
    list[2].protocol = kOurs + 1;
    list[3].password = true;
    const auto rows = khy::net::serverChoices(list, kOurs, false, true);
    ASSERT_EQ(rows.size(), 4u);
    EXPECT_EQ(rows[0].label, "Beach  2/8");
    EXPECT_TRUE(rows[0].joinable());
    EXPECT_EQ(rows[1].why, "full");
    EXPECT_EQ(rows[2].why, "newer version");
    EXPECT_EQ(rows[3].label, "Locked  1/8  (password)");
    EXPECT_EQ(rows[3].why, "needs a password");
    EXPECT_TRUE(khy::net::serverChoices(list, kOurs, true, true)[3].joinable()) << "with a password set it can be joined";
    for (size_t i = 0; i < rows.size(); ++i) EXPECT_EQ(rows[i].index, i) << "rows keep the directory's order";
    list[0].protocol = kOurs - 1;
    EXPECT_EQ(khy::net::serverChoices(list, kOurs, false, true)[0].why, "older version");
}

TEST(ServerBrowser, ABrowserJoinsOnlyServersThatTakeBrowsers) {
    std::vector<DirectoryEntry> list = { listed("Desktop only", 0, 8), listed("Both", 0, 8) };
    list[1].browsers = true;
    const auto rows = khy::net::serverChoices(list, kOurs, false, false);
    EXPECT_EQ(rows[0].why, "no browser players");
    EXPECT_TRUE(rows[1].joinable());
    EXPECT_TRUE(khy::net::serverChoices(list, kOurs, false, true)[0].joinable()) << "over UDP every server";
}

TEST(ServerBrowser, ListJoinsTheFirstJoinableOrTheNamedServer) {
    std::vector<DirectoryEntry> list = { listed("Packed", 8, 8), listed("Beach", 2, 8), listed("Bay", 0, 8) };
    std::string why;
    EXPECT_EQ(khy::net::pickListedServer(list, "", kOurs, false, true, &why), 1) << "the full one is passed over";
    EXPECT_EQ(khy::net::pickListedServer(list, "bay", kOurs, false, true, &why), 2) << "a name, letter case ignored";
    EXPECT_EQ(khy::net::pickListedServer(list, "Packed", kOurs, false, true, &why), -1);
    EXPECT_EQ(why, "none can be joined ('Packed': full)");
    EXPECT_EQ(khy::net::pickListedServer(list, "Harbour", kOurs, false, true, &why), -1);
    EXPECT_EQ(why, "no server called 'Harbour' in the list");
    EXPECT_EQ(khy::net::pickListedServer({}, "", kOurs, false, true, &why), -1);
    EXPECT_EQ(why, "the list is empty");
}

TEST(ServerBrowser, AnIpv6AddressIsWrittenInBrackets) {
    EXPECT_EQ(khy::net::joinAddressText("192.0.2.10", 27960), "192.0.2.10:27960");
    EXPECT_EQ(khy::net::joinAddressText("2001:db8::7", 27961), "[2001:db8::7]:27961");
    EXPECT_EQ(khy::net::joinAddressText("[2001:db8::7]", 27961), "[2001:db8::7]:27961");
    DirectoryEntry unnamed = listed("", 1, 4);
    EXPECT_EQ(khy::net::serverChoices({ unnamed }, kOurs, false, true)[0].label, "192.0.2.10:27960  1/4") << "no name: its address";
}
