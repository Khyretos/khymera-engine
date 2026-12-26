# khy/Timers.h

Countdown and count-up timers kept in a plain float, as most modules keep them: one call takes the frame's time off (or adds it on) and says whether the timer has run out, so a test reads as one condition with no assignment hidden inside it.

- `inline bool tickDown(float& timer, float dt)`: Takes dt off a timer; true when it has run out (reached 0 or less).
- `inline bool tickUp(float& timer, float dt, float limit)`: Adds dt to a timer; true when it has passed limit.
