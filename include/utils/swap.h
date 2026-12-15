#pragma once

#define SWAP(A, B) \
    do { \
        typeof(A) T = A; \
        A = B; \
        B = T; \
    } while (0);

