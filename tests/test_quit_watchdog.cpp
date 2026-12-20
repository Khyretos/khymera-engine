// G239 / row 30: the quit watchdog ended the process while a KHY_VIDEO_RECORD film was being finished, and the film
// came out 0 bytes. Finishing the film is not counted against the teardown's grace (up to kFilmSeconds).
#include "khy/QuitWatchdog.h"

#include <gtest/gtest.h>

using khy::QuitClock;

namespace {
// Ticks of 0.25 s until the clock says to end the process, the film being finished for the first `filmFor` seconds.
double secondsUntilTheEnd(double filmFor) {
    QuitClock c;
    double t = 0.0;
    for (int i = 0; i < 100000; ++i) {
        const bool film = t < filmFor;
        t += 0.25;
        if (c.tick(0.25, film)) return t;
    }
    return -1.0;
}
} // namespace

TEST(QuitWatchdog, ATeardownWithoutAFilmEndsAfterTheGrace) {
    EXPECT_DOUBLE_EQ(secondsUntilTheEnd(0.0), QuitClock::kGraceSeconds);
}

TEST(QuitWatchdog, FinishingAFilmIsNotCountedAgainstTheGrace) {
    // A film that takes 30 s to finish: the process is ended (if still stuck) 8 s after it is done, not during it.
    EXPECT_DOUBLE_EQ(secondsUntilTheEnd(30.0), 30.0 + QuitClock::kGraceSeconds);
    QuitClock c;
    for (int i = 0; i < 120; ++i) EXPECT_FALSE(c.tick(0.25, true)) << "30 s into finishing the film";
    EXPECT_DOUBLE_EQ(c.teardownSeconds(), 0.0);
    EXPECT_DOUBLE_EQ(c.filmSeconds(), 30.0);
}

TEST(QuitWatchdog, AFilmThatNeverFinishesStillEndsTheProcess) {
    // Stuck in the film itself: after kFilmSeconds it counts like any other step, so a quit never hangs for good.
    EXPECT_DOUBLE_EQ(secondsUntilTheEnd(1e9), QuitClock::kFilmSeconds + QuitClock::kGraceSeconds);
}

TEST(QuitWatchdog, TimeBeforeAndAfterTheFilmBothCount) {
    QuitClock c;
    for (int i = 0; i < 20; ++i) EXPECT_FALSE(c.tick(0.25, false)); // 5 s of teardown
    for (int i = 0; i < 40; ++i) EXPECT_FALSE(c.tick(0.25, true));  // 10 s of film
    for (int i = 0; i < 11; ++i) EXPECT_FALSE(c.tick(0.25, false)); // 2.75 s more: 7.75 s in all
    EXPECT_TRUE(c.tick(0.25, false));                                // 8 s
    EXPECT_TRUE(c.tick(0.0, false)) << "no time gone by: the answer stays";
}
