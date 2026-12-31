#pragma once
#include <cstdio>
#include <iostream>
#include <string>

// Minimal checks that stay on in Release builds, unlike assert().
inline int g_failed = 0;
inline int g_checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failed;                                                          \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " << #cond << "\n";   \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                           \
    do {                                                                         \
        ++g_checks;                                                              \
        const auto va = (a);                                                     \
        const auto vb = (b);                                                     \
        if (!(va == vb)) {                                                       \
            ++g_failed;                                                          \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " << #a << " is [" << va << "], expected [" << vb << "]\n"; \
        }                                                                        \
    } while (0)

inline int finish(const char* name) {
    std::cout << name << ": " << (g_checks - g_failed) << "/" << g_checks << " checks passed\n";
    return g_failed ? 1 : 0;
}
