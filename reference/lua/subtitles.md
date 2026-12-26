# subtitles

Captions for speech, sounds and notes, translated and shown the player's way.

Captions (docs/ACCESSIBILITY.md). Shown when the player has subtitles on; their size and background follow the player's settings.

## subtitles.clear()

Takes every caption off the screen.

Removes every caption now showing.

## subtitles.enabled() -> on

True when the player has subtitles on.

Whether captions are shown. subtitles.say works either way.
- returns `on` (boolean): Subtitles on

## subtitles.remove(id)

Takes one caption away, by the id say gave.

Removes a caption before its time is up.
- `id` (integer): From subtitles.say

## subtitles.say(text, opts?) -> id

Shows a caption; returns its id. Text is translated ("@key" or English).

Shows a caption. Speech shows the speaker's name before the words; sound captions look like [door slams].
- `text` (string): What is said (translated like any other text)
- `opts` (table, optional): How to show it
- returns `id` (integer): For subtitles.remove

```lua
subtitles.say("Over here!", {speaker = "Mira"})
```
