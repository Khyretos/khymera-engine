# khy/QuitWatchdog.h

Credit: original (written here for G239 / row 30; no outside source). The quit watchdog's clock (Application.cpp): once the main loop has ended, the teardown gets kGraceSeconds; past that the watchdog says which step never finished and ends the process, so a quit never hangs. Finishing a film (KHY_VIDEO_RECORD, ./khy record) is not counted against that grace, up to kFilmSeconds: encoding a long film's last pictures and writing its file can take longer than the grace, and ending the process then left a 0-byte film (BUILD's KD batch on a5bb6ba30: "quitting took longer than 8 s, stuck while finishing the last frame").

- `class QuitClock`: Counts the teardown's seconds after the main loop has ended, leaving out the time spent finishing a film.
- `bool tick(double dt, bool filmFinishing)`: `dt` seconds have gone by; `filmFinishing` while the film is being finished. True when the process should end now.
- `double teardownSeconds() const`: counted against the grace
- `double filmSeconds() const`: spent finishing the film (not counted, up to kFilmSeconds)
