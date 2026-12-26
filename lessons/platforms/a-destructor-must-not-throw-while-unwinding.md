---
id: platforms/a-destructor-must-not-throw-while-unwinding
title: A destructor that can fail must not throw while an error unwinds
area: platforms
kind: fix
status: queued
date: 2026-11-23
tasks: [rule]
tags: [windows, exceptions, startup]
what: "Where the window could not present (Windows session 0), the game crashed in ~LogoIntro instead of leaving with the error."
why: A destructor that throws while another exception unwinds ends the program, and the real error is lost.
how: "~LogoIntro catches and logs what its release throws, and playIntro logs the cause, waits for the device and rethrows to the normal error exit."
purpose: When a start-up step owns GPU objects, make its destructor safe on a lost device.
proof: []
---

## What happened

windows-runner started a game over ssh; the present failed, then the process crashed.

## The fix

Catch in the destructor, log in the loop, rethrow. Not reproducible in the cloud: windows-runner should repeat the ssh start.

## How to check it

Start a game over ssh on windows-runner: the log says why and the exit code is an error, with no crash.

## Lesson

Anything that releases GPU objects can fail on a lost device: keep it out of the exception path.
