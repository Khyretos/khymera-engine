---
id: world/a-living-town-is-a-schedule
title: A living town is a schedule, not a brain
area: world
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [town, citizens, schedules, simulation]
what: 3,000 people should look like they live in a town without thinking every frame.
why: A lively city at low cost.
how: A fixed identity and a schedule per person; see the body.
source: thread lesson file living-town/LESSON.md
---

## The lesson as written by its thread

Problem: 3,000 people should look like they live in a town, but thinking for each one every frame is too costly.

Idea:
1. Give each person a fixed identity once: home, job with shift hours and work days, and a few traits
   (early bird vs night owl, how sociable, how much they go out).
2. Each town day, turn that identity into a plan: a list of steps with start/end minutes, an activity
   (sleep, home, work, lunch, shopping, leisure) and a place. Randomness comes from a seed per person
   per day, so the same seed always gives the same town (deterministic, saveable).
3. Each tick, only check "is it time to leave for my next step?" using the walk time to get there
   (path length / speed, plus crossing waits and 15% slack). Leave early enough to arrive on time.
4. Someone indoors is only a number: hide the walker. Hidden walkers cost nothing to simulate or draw.
   So the streets fill at rush hour and empty at night by themselves.

Result (tested in the cloud, 3,000 people, x30): 06h 2,564 asleep; 08h 846 on the way; 10h 1,464 at
work; 02h everyone asleep. Life update about 0.02 ms a tick; the whole town about 0.2 ms a tick at
30 Hz, so about 0.1 ms per 16.7 ms frame.

Check it yourself: `ctest -R LifeSim` or `./khy_tests --gtest_filter='*Life*'` (6 tests pass;
`TheCrowdDemosTownComesToLife` checks office workers are at work at 11:00 and the busker and vendor
are at their posts at 13:00).

Mistake to avoid: people who are sent somewhere must not stop to chat on the way, or they arrive late
and the schedule falls apart. Directed walkers skip chats.

From the thread lesson file living-town/LESSON.md.
