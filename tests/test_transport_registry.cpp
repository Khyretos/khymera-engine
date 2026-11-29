#include "khy/net/TransportRegistry.h"

#include <gtest/gtest.h>

#include <algorithm>

using namespace khy::net;

// What every transport must do (docs/BACKENDS.md "Write a transport"): connect, deliver a reliable message once, in order.
static void checkTransportRoundTrip(ITransport& server, ITransport& client, LoopbackNetwork* clock) {
    std::string error;
    ASSERT_TRUE(server.host(40000, 4, &error)) << error;
    const PeerId toServer = client.connect("127.0.0.1", server.port(), &error);
    ASSERT_NE(toServer, kNoPeer) << error;
    std::vector<NetEvent> inServer, inClient;
    PeerId fromClient = kNoPeer;
    for (int i = 0; i < 50 && fromClient == kNoPeer; ++i) {
        if (clock) clock->advance(0.05);
        server.poll(inServer);
        client.poll(inClient);
        for (const NetEvent& e : inServer)
            if (e.type == NetEvent::Type::Connected) fromClient = e.peer;
    }
    ASSERT_NE(fromClient, kNoPeer) << "the server never saw the client connect";
    const std::vector<uint8_t> one{ 1, 2, 3 }, two{ 4 };
    client.send(toServer, Channel::Reliable, one);
    client.send(toServer, Channel::Reliable, two);
    inServer.clear();
    for (int i = 0; i < 50 && inServer.size() < 2; ++i) {
        if (clock) clock->advance(0.05);
        server.poll(inServer);
        client.poll(inClient);
    }
    std::vector<std::vector<uint8_t>> got;
    for (const NetEvent& e : inServer)
        if (e.type == NetEvent::Type::Received) got.push_back(e.data);
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0], one);
    EXPECT_EQ(got[1], two);
}

TEST(TransportRegistry, ABuiltInNameMakesATransportAndAnUnknownOneDoesNot) {
    const auto names = transportNames();
    EXPECT_NE(std::find(names.begin(), names.end(), "websocket"), names.end());
    EXPECT_EQ(makeTransport("no-such-transport"), nullptr);
}

TEST(TransportRegistry, ARegisteredTransportIsMadeByName) {
    static LoopbackNetwork network;
    registerTransport("test-loopback", [] { return std::unique_ptr<ITransport>(std::make_unique<LoopbackTransport>(network)); });
    auto server = makeTransport("test-loopback");
    auto client = makeTransport("test-loopback");
    ASSERT_TRUE(server && client);
    EXPECT_STREQ(server->backendName(), "loopback");
    checkTransportRoundTrip(*server, *client, &network);
}
