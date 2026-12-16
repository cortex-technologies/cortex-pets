#pragma once
#include <cstdio>

inline int check_failures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition);                         \
            ++check_failures;                                                                                          \
        }                                                                                                              \
    } while (0)
