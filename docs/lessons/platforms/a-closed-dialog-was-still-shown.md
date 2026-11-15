---
id: platforms/a-closed-dialog-was-still-shown
title: "A dialog tool's exit code says which button, not whether it showed"
area: platforms
kind: fix
status: merged
date: 2026-11-15
tasks: [107d]
tags: [avx2, cpu, zenity, kdialog, dialog, exit-code, fallback]
what: "Closing the old-CPU zenity box with the window X or Esc showed the same message a second time, from kdialog."
why: "Kees's rule that an old CPU gets one plain message window when started from an icon, not two."
how: "Count any zenity exit as shown; fall back to kdialog only when zenity never ran (not on PATH, posix_spawn failed, exit 126 or 127)."
purpose: "A player on an old PC closes the message once and is done, however they close it."
source: job sheet TEST-107d.md
---

## Lesson (tested in the cloud, PC check queued)

zenity's exit code is the player's answer, not a health check: 0 = OK
pressed, 1 = Cancel, the window X or Esc, 5 = timeout, -1 = an error.
kdialog is the same (1 = closed). The CPU check (engine/src/cpu/CpuCheck.cpp,
`runDialog`) treated anything but 0 as "no window here" and tried kdialog,
so a player who closed the box with X got the message twice.

Rule for any "try tool A, else tool B" fallback: decide "it ran" from how the
start went (found on PATH, `posix_spawn` returned 0, exit not 126/127 which a
shell wrapper uses for "cannot run" and "not found"), and never from the
tool's own answer. A tool killed by a signal while showing also counts as
shown.

Values: tests `CpuCheck.ClosingTheBoxWithTheWindowXShowsItOnlyOnce` (stand-in
zenity exits 1 and 5: only zenity ran, exit 86) and
`CpuCheck.AZenityThatCannotRunFallsBackToKdialog` (exit 127: zenity then
kdialog). Before the fix the first test saw `zenity\nkdialog\n`.

Sources: zenity manual, "Exit codes" (help.gnome.org/users/zenity);
POSIX shell, "Command Search and Execution" (126/127).
See also [preinit-has-no-environment](preinit-has-no-environment.md).

## Soucouyant result (2026-11-15)

Merged at 87603da2 (GCC 16 strict, 2966 pass, 0 fail). Closing the old-CPU
window with X now leaves 0 windows and the program exits with code 86.
