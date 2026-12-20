#pragma once

namespace khy {

/// Where an Up or Down key lands in a list of `count` rows when `current` is selected (-1: none). Down from none goes to the
/// first row and Up from none to the last; the ends stay put (no wrapping). Returns -1 for an empty list.
inline int stepListIndex(int count, int current, int direction) {
    if (count <= 0) return -1;
    if (current < 0 || current >= count) return direction < 0 ? count - 1 : 0;
    const int next = current + (direction < 0 ? -1 : 1);
    return next < 0 ? 0 : next >= count ? count - 1 : next;
}

/// The rows a Shift+Up/Down pick holds: from the `anchor` row (where the pick started) to the `cursor` row it has reached,
/// both in, whichever comes first. A row out of the list counts as none: an anchor that is gone starts at the cursor.
/// Returns {-1, -1} when the cursor is not in the list.
struct ListRange {
    int first = -1, last = -1; // the first and last row picked, both in (-1: none)
};
/// The rows from `anchor` to `cursor` in a list of `count` rows (see ListRange).
inline ListRange listRange(int count, int anchor, int cursor) {
    if (cursor < 0 || cursor >= count) return {};
    if (anchor < 0 || anchor >= count) anchor = cursor;
    return { anchor < cursor ? anchor : cursor, anchor < cursor ? cursor : anchor };
}

} // namespace khy
