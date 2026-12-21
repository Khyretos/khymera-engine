// A surfer on a surf spot's waves (G371, khy/SurfRider.h): a bot that paddles into a wave at the right moment pops
// up and rides the shoulder along the crest; one that sits where the lip lands wipes out and the leash keeps the
// board with them; the board's file round-trips; the same inputs give the same ride.
#include "khy/SurfRider.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct RideLog {
    float rideTime = 0.0f;   // s standing
    float along = 0.0f;      // m travelled along the crest while standing
    float topSpeed = 0.0f;   // m/s while standing
    bool caught = false, stood = false, wipedOut = false;
    float worstLeash = 0.0f; // m: the farthest the board got from the rider in a wipeout
};

glm::vec2 at(const khy::SurfWaves& w, float along, float side) {
    const khy::SurfBreak& b = w.spot().brk;
    return b.origin + w.travel() * along + w.across() * side;
}

// A simple surfer: waits on the shoulder, paddles in as the wave comes, pops up once it has it, then angles along
// the crest the way it peels, steering more down the face when it falls behind and more along when the peel comes.
RideLog rideABot(const khy::SurfWaves& w, const khy::SurfBoard& board, float startSide, bool popUp, float seconds) {
    const khy::SurfBreak& b = w.spot().brk;
    const khy::SurfCrest c = w.crest(0, 0.0);
    double t = c.breaksAt - 6.0;
    khy::SurfRider r(board);
    const glm::vec2 travel = w.travel(), across = w.across() * float(b.peelSide);
    r.place(at(w, b.breakDistance - 4.0f, startSide * float(b.peelSide)), std::atan2(travel.y, travel.x), w, t);
    RideLog log;
    const float dt = 1.0f / 60.0f;
    glm::vec2 standAt(0.0f);
    for (int i = 0; i < int(seconds / dt); ++i) {
        t += double(dt);
        khy::SurfControl ctl;
        const glm::vec2 p(r.boardPosition().x, r.boardPosition().z);
        const float crestAt = b.startDistance + float(double(b.speed) * (t - c.born));
        const float along = glm::dot(p - b.origin, travel);
        if (r.state() == khy::SurfRider::State::Paddling) {
            // Paddle once the crest is a wave's width behind; pop up the moment it has the board.
            ctl.paddle = crestAt > along - 1.2f * b.width ? 1.0f : 0.0f;
            ctl.popUp = popUp && r.caught();
        } else if (r.state() == khy::SurfRider::State::Riding) {
            const khy::SurfFace f = w.face(p, t);
            // Angle along the crest; down the face when it gets flat under the board, along it near the peel.
            float mix = 0.55f;
            if (f.steepness < 0.25f) mix = 0.2f;
            if (f.toPeel < 4.0f) mix = 0.8f;
            const glm::vec2 want = glm::normalize(travel * (1.0f - mix) + across * mix);
            const float diff = std::remainder(std::atan2(want.y, want.x) - r.heading(), 6.2831853f);
            ctl.turn = std::clamp(diff * 2.5f, -1.0f, 1.0f);
        }
        r.step(w, t, dt, ctl);
        if (std::getenv("KHY_SURF_TRACE") && i % 15 == 0) {
            const khy::SurfFace f = w.face(p, t);
            std::printf("t %+5.2f %-10s steep %.2f toPeel %6.1f stage %.2f h %.2f u %+5.1f v(shore %.1f along %.1f) caught %d\n", t - c.breaksAt,
                        khy::SurfRider::stateName(r.state()), double(f.steepness), double(f.toPeel), double(f.stage), double(f.waveHeight), double(along - crestAt),
                        double(glm::dot(glm::vec2(r.boardVelocity().x, r.boardVelocity().z), travel)),
                        double(glm::dot(glm::vec2(r.boardVelocity().x, r.boardVelocity().z), across)), r.caught());
        }
        for (const std::string& e : r.takeEvents()) {
            if (e == "caught") log.caught = true;
            if (e == "ride") {
                log.stood = true;
                standAt = glm::vec2(r.boardPosition().x, r.boardPosition().z);
            }
            if (e == "wipeout") log.wipedOut = true;
        }
        if (r.state() == khy::SurfRider::State::Riding) {
            log.rideTime = r.rideTime();
            log.along = std::max(log.along, glm::dot(glm::vec2(r.boardPosition().x, r.boardPosition().z) - standAt, across));
            log.topSpeed = std::max(log.topSpeed, r.speed());
        }
        if (r.state() == khy::SurfRider::State::Wipeout)
            log.worstLeash = std::max(log.worstLeash, glm::length(r.boardPosition() - r.riderPosition()));
    }
    return log;
}

} // namespace

TEST(SurfRider, ABotPaddlesInPopsUpAndRidesTheShoulder) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const RideLog log = rideABot(w, khy::SurfBoard{}, 14.0f, true, 20.0f);
    std::printf("[surf rider] caught %d, stood %d, rode %.1f s, %.1f m along the crest, top speed %.1f m/s, wiped out %d\n", log.caught,
                log.stood, double(log.rideTime), double(log.along), double(log.topSpeed), log.wipedOut);
    EXPECT_TRUE(log.caught);
    EXPECT_TRUE(log.stood);
    EXPECT_GT(log.rideTime, 4.0f) << "a ride, not a pop-up and off";
    EXPECT_GT(log.along, 15.0f) << "along the crest the way it peels";
    EXPECT_GT(log.topSpeed, w.spot().brk.speed * 0.8f) << "the wave drives the board, faster than paddling";
}

TEST(SurfRider, SittingWhereTheLipLandsIsAWipeoutOnALeash) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const khy::SurfBreak& b = w.spot().brk;
    const khy::SurfCrest c = w.crest(0, 0.0);
    khy::SurfBoard board;
    khy::SurfRider r(board);
    // At the peak, just inside the break line, not paddling: the wave pitches right there.
    double t = c.breaksAt - 4.0;
    r.place(at(w, b.breakDistance + 0.5f, 0.0f), 0.0f, w, t);
    bool wiped = false, surfaced = false, recovered = false;
    float worst = 0.0f;
    for (int i = 0; i < 60 * 15; ++i) {
        t += 1.0 / 60.0;
        r.step(w, t, 1.0f / 60.0f, khy::SurfControl{});
        for (const std::string& e : r.takeEvents()) {
            wiped |= e == "wipeout";
            surfaced |= e == "surfaced";
            recovered |= e == "recovered";
        }
        if (r.state() == khy::SurfRider::State::Wipeout) worst = std::max(worst, glm::length(r.boardPosition() - r.riderPosition()));
    }
    std::printf("[surf rider] lip landed: wipeout %d, surfaced %d, back on the board %d, board at most %.2f m away (leash %.1f m)\n", wiped,
                surfaced, recovered, double(worst), double(board.leash));
    EXPECT_TRUE(wiped);
    EXPECT_TRUE(surfaced);
    EXPECT_TRUE(recovered);
    EXPECT_LE(worst, board.leash + 0.05f);
    EXPECT_EQ(r.state(), khy::SurfRider::State::Paddling);
}

TEST(SurfRider, NoPopUpNoRide) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const RideLog log = rideABot(w, khy::SurfBoard{}, 14.0f, false, 12.0f);
    EXPECT_FALSE(log.stood);
}

TEST(SurfRider, TheSameInputsGiveTheSameRide) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const RideLog a = rideABot(w, khy::SurfBoard{}, 14.0f, true, 15.0f), b = rideABot(w, khy::SurfBoard{}, 14.0f, true, 15.0f);
    EXPECT_FLOAT_EQ(a.rideTime, b.rideTime);
    EXPECT_FLOAT_EQ(a.along, b.along);
}

TEST(SurfRider, ABoardFileRoundTripsAndABadOneIsRefused) {
    khy::SurfBoard b;
    b.name = "longboard";
    b.length = 2.8f;
    b.carve = 1.4f;
    b.railGrip = 9.5f;
    khy::SurfBoard c;
    ASSERT_TRUE(c.fromJson(b.toJson()));
    EXPECT_EQ(c.name, "longboard");
    EXPECT_FLOAT_EQ(c.length, 2.8f);
    EXPECT_FLOAT_EQ(c.carve, 1.4f);
    EXPECT_FLOAT_EQ(c.railGrip, 9.5f);
    std::string why;
    EXPECT_FALSE(c.fromJson("{\"kind\":\"khymera.surf\",\"version\":1}", &why));
    EXPECT_NE(why.find("surfboard"), std::string::npos);
    EXPECT_FALSE(c.fromJson("not json", &why));
}
