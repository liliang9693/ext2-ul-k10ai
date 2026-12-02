#pragma once

#include <stddef.h>
#include <stdlib.h>

#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2

static inline void *heap_caps_malloc(size_t size, int caps)
{
    (void)caps;
    return malloc(size);
}

static inline size_t heap_caps_get_free_size(int caps)
{
    (void)caps;
    return 1024 * 1024;
}
