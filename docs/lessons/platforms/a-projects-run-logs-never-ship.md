---
id: platforms/a-projects-run-logs-never-ship
title: "A project's run logs never go into git or a package, at any depth"
area: platforms
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [packaging, logs, gitignore, editor, release]
what: "games/*/logs/editor-run.log (written by the editor at each start) kept coming back on the builder and would break packaging; one commit had already carried four of them into git (RELEASE_CHECKLIST purge list)."
why: ".gitignore only matched logs/ one folder deep, and install_layout copied every file of a folder that is not a git checkout (or that someone force-added)."
how: ".gitignore ignores games/**/logs/, demos/**/logs/ and every .log under them. install_layout.copy_tree leaves out any logs/ folder and .log file when copying sources (run_log), git or not; export_game already did (runtime_layout.personal). Test: test_install_layout test_a_projects_run_logs_never_ship."
purpose: "Every release: no person's run log ships in an install or an exported game."
---
The editor still writes the log into the project (an error at shutdown must be readable); it is only kept out.
