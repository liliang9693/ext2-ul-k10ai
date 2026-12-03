#include "esp_nn_sram_filter.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"

#ifndef K10AI_DEBUG_SERIAL
#define K10AI_DEBUG_SERIAL 0
#endif

static uint8_t *s_filt = NULL;
static int s_filt_cap = 0;
static uint8_t *s_scratch = NULL;
static int s_scratch_cap = 0;
static int s_enabled = 1;
static EspNnSramFilterStats s_stats;

void esp_nn_sram_filter_set_enabled(int enabled)
{
    s_enabled = enabled != 0;
}

void esp_nn_sram_filter_reset_stats(void)
{
    memset(&s_stats, 0, sizeof(s_stats));
}

EspNnSramFilterStats esp_nn_sram_filter_get_stats(void)
{
    return s_stats;
}

void *esp_nn_scratch_from_internal(int bytes)
{
    if (!s_enabled || bytes <= 0 || bytes > 128 * 1024) {
        ++s_stats.scratch_fallbacks;
        return NULL;
    }
    if (s_scratch_cap == 0) {
        const size_t alloc = 128 * 1024 + 15;
        if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < alloc + 64 * 1024) {
            s_scratch_cap = -1;
        } else {
            s_scratch = (uint8_t *)heap_caps_malloc(
                alloc, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            s_scratch_cap = s_scratch ? (int)alloc : -1;
        }
#if K10AI_DEBUG_SERIAL
        printf(s_scratch
                   ? "[K10AI] 卷积 scratch 改走内部 RAM\n"
                   : "[K10AI] 内部 RAM 余量不足，scratch 仍在 PSRAM\n");
#endif
    }
    if (s_scratch_cap <= 0) {
        ++s_stats.scratch_fallbacks;
        return NULL;
    }
    uintptr_t aligned = ((uintptr_t)s_scratch + 15u) & ~(uintptr_t)15u;
    if (aligned + (uintptr_t)bytes >
        (uintptr_t)s_scratch + (uintptr_t)s_scratch_cap) {
        ++s_stats.scratch_fallbacks;
        return NULL;
    }
    ++s_stats.scratch_hits;
    return (void *)aligned;
}

const int8_t *esp_nn_filter_from_internal(const int8_t *filter, int bytes)
{
    ++s_stats.calls;
    if (!s_enabled) {
        ++s_stats.disabled;
        return filter;
    }
    if (!filter || bytes <= 0 || bytes > 48 * 1024) {
        ++s_stats.fallbacks;
        return filter;
    }
    if (s_filt_cap == 0) {
        s_filt = (uint8_t *)heap_caps_malloc(48 * 1024 + 15,
                                            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        s_filt_cap = s_filt ? 48 * 1024 + 15 : -1;
#if K10AI_DEBUG_SERIAL
        if (s_filt)
            printf("[K10AI] 卷积权重改走内部 RAM\n");
        else
            printf("[K10AI] 内部 RAM 不够，权重仍在 PSRAM\n");
#endif
    }
    if (s_filt_cap <= 0) {
        ++s_stats.fallbacks;
        return filter;
    }
    uintptr_t aligned = ((uintptr_t)s_filt + 15u) & ~(uintptr_t)15u;
    if (aligned + (uintptr_t)bytes > (uintptr_t)s_filt + (uintptr_t)s_filt_cap) {
        ++s_stats.fallbacks;
        return filter;
    }
    int64_t start = esp_timer_get_time();
    memcpy((void *)aligned, filter, (size_t)bytes);
    s_stats.copy_us += (uint64_t)(esp_timer_get_time() - start);
    s_stats.bytes_copied += (uint64_t)bytes;
    ++s_stats.hits;
    return (const int8_t *)aligned;
}
