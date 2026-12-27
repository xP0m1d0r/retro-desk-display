// The smallest possible test helper.
#pragma once
#include <stdio.h>

extern int checksDone, checksFailed;

#define CHECK(condition)                                                         \
    do {                                                                         \
        ++checksDone;                                                            \
        if (!(condition)) {                                                      \
            ++checksFailed;                                                      \
            printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
        }                                                                        \
    } while (0)
