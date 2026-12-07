#ifndef BIDSPHERE_TEST_SUPPORT_H
#define BIDSPHERE_TEST_SUPPORT_H

#include <cstdlib>
#include <iostream>

namespace bidsphere_test
{
inline void require(bool condition, const char* expression, const char* file, int line)
{
    if (!condition)
    {
        std::cerr << "[FAIL] " << file << ':' << line
                  << " requirement failed: " << expression << '\n';
        std::exit(EXIT_FAILURE);
    }
}
} // namespace bidsphere_test

// Unlike assert(), REQUIRE always evaluates its expression, including in Release
// builds where NDEBUG is defined. Avoid side effects in test expressions anyway.
#define REQUIRE(...) \
    do \
    { \
        ::bidsphere_test::require(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __FILE__, __LINE__); \
    } while (false)

#endif
