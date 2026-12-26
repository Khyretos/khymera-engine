---
id: testing/run-the-bot-yourself-before-trusting-its-config
title: Run Renovate's validator and a dry run; a bad key made it ignore the whole config
area: testing
kind: method
status: queued
date: 2026-11-23
tasks: [102i, 102h]
tags: [renovate, ci, config]
what: ".github/renovate.json had dependencyDashboard as an object; Renovate wants a boolean and reports the whole file invalid. Fixed, and CI runs renovate-config-validator."
why: A config nobody ran looked right for weeks. npx --package renovate renovate-config-validator and renovate --platform=local --dry-run=extract (Node 22 works) show in a minute what the bot reads.
how: Job renovate-config in .forgejo/workflows/ci.yml. The dry run also showed that every uses line is read, that the GitHub ones need the bot token (github-token-required) and the code.forgejo.org ones do not.
purpose: A rule written for a bot is proven by running the bot's own checker, not by reading it.
proof: []
---

Same task: tools/ci/check_pins.py covers what Renovate cannot read (SQLite, commit pins, Tracy); its first real run found tinybvh behind upstream.
