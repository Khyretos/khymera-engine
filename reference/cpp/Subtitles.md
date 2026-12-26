# khy/Subtitles.h

Captions (docs/ACCESSIBILITY.md): what is said, and the sounds that matter, as text for a while. A game calls say(); UiModule draws the lines at the bottom of the screen (size and box from the player's settings) and the text goes through the localizer like any other, so a caption keyed in the player's language shows in it. This class is only the timed queue: nothing in it draws.

- `class Subtitles`: Captions (docs/ACCESSIBILITY.md): what is said, and the sounds that matter, as text for a while. A game calls say(); UiModule draws the lines at the bottom of the screen (size and box from the player's settings) and the text goes through the localizer like any other, so a caption keyed in the player's language shows in it. This class is only the timed queue: nothing in it draws.
- `struct Options`: 
- `struct Line`: One caption line: who said it, the text, its kind and time left.
- `static Subtitles& get()`: The process-wide instance. Tests make their own.
- `int say(const std::string& text, const Options& options)`: Shows a caption; returns its id. The same text and speaker already on screen is renewed, not repeated. Does nothing but return 0 when off.
- `int say(const std::string& text)`: with the default options
- `void remove(int id)`: 
- `void clear()`: 
- `void update(float dt)`: Time passes: lines whose time is up go.
- `std::vector<Line> lines() const`: On screen now, oldest first, at most maxLines() of the newest.
- `unsigned revision() const`: Bumped whenever the lines change: a renderer rebuilds only then.
- `void setEnabled(bool on)`: Turns captions on or off.
- `bool enabled() const`: True when captions are on.
- `void setMaxLines(int n)`: Sets how many lines show.
- `int maxLines() const`: How many lines show.
- `static float readingTime(const std::string& text)`: How long a caption of this text takes to read: 1.2 s and 17 characters a second, between 1.5 and 12 s.
