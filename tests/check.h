/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A minimal test helper: CHECK_EQ prints each failure; tests exit non-zero if any failed. */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>

static int check_failures = 0;
static int check_count = 0;

#define CHECK_EQ(actual, expected, what) do { \
        long a_ = (long)(actual), e_ = (long)(expected); \
        check_count++; \
        if (a_ != e_) { \
            check_failures++; \
            printf("FAIL %s:%d %s: got %ld, expected %ld\n", __FILE__, __LINE__, (what), a_, e_); \
        } \
    } while (0)

#define CHECK(cond, what) CHECK_EQ(!!(cond), 1, (what))

#define CHECK_DONE(name) \
    (printf("%s: %d checks, %d failed\n", (name), check_count, check_failures), check_failures ? 1 : 0)

#endif /* CHECK_H */
