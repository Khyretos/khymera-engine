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

} // namespace khy
