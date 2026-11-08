#pragma once

// Optionals in tests, written so clang-tidy can follow the check
// (bugprone-unchecked-optional-access). ASSERT_TRUE(r.has_value()) hides
// the test inside gtest's AssertionResult, so every read of *r after it
// looks unchecked; these keep the plain if the check understands.

#include <gtest/gtest.h>

#include <optional>
#include <stdexcept>
#include <utility>

// ASSERT_TRUE(opt.has_value()), streamable like it: the test stops here
// when opt is empty.
#define KKE_ASSERT_HAS_VALUE(opt) \
    if ((opt).has_value()) {      \
    } else                        \
        FAIL() << #opt " has no value. "

namespace kke::test {

// The value of an optional a test expects to be there, inside an
// expression (`must(Version::parse("1.2")).str()`): an empty one fails
// the test with an exception gtest reports.
template <typename T> T must(std::optional<T> value) {
    if (!value) throw std::runtime_error("expected a value, got none");
    return *std::move(value);
}

} // namespace kke::test
