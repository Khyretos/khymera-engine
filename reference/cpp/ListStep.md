# khy/ListStep.h

Where an Up or Down key lands in a list of `count` rows when `current` is selected (-1: none). Down from none goes to the first row and Up from none to the last; the ends stay put (no wrapping). Returns -1 for an empty list.

- `inline int stepListIndex(int count, int current, int direction)`: / Where an Up or Down key lands in a list of `count` rows when `current` is selected (-1: none). Down from none goes to the / first row and Up from none to the last; the ends stay put (no wrapping). Returns -1 for an empty list.
- `struct ListRange`: / The rows a Shift+Up/Down pick holds: from the `anchor` row (where the pick started) to the `cursor` row it has reached, / both in, whichever comes first. A row out of the list counts as none: an anchor that is gone starts at the cursor. / Returns {-1, -1} when the cursor is not in the list.
- `inline ListRange listRange(int count, int anchor, int cursor)`: / The rows from `anchor` to `cursor` in a list of `count` rows (see ListRange).
