#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ESP-DL 同类策略：热路径权重优先放内部 RAM，不改变数值。
typedef struct {
    uint32_t calls;
    uint32_t hits;
    uint32_t fallbacks;
    uint32_t disabled;
    uint32_t scratch_hits;
    uint32_t scratch_fallbacks;
    uint64_t bytes_copied;
    uint64_t copy_us;
} EspNnSramFilterStats;

const int8_t *esp_nn_filter_from_internal(const int8_t *filter, int bytes);
void *esp_nn_scratch_from_internal(int bytes);
void esp_nn_sram_filter_set_enabled(int enabled);
void esp_nn_sram_filter_reset_stats(void);
EspNnSramFilterStats esp_nn_sram_filter_get_stats(void);

#ifdef __cplusplus
}
#endif
