#pragma once

// gridAt(i, columns): where item i of a grid `columns` wide goes, as
// (column, row) counted from 0, for tests that lay out bodies, agents or
// lights in rows. The row is a whole-number division on purpose; naming it
// here keeps it from looking like a slip in a float expression
// (bugprone-integer-division).

#include <glm/vec2.hpp>

namespace kke::test {

template <typename Int>
glm::vec2 gridAt(Int i, Int columns) {
    const Int column = i % columns, row = i / columns;
    return { static_cast<float>(column), static_cast<float>(row) };
}

} // namespace kke::test
