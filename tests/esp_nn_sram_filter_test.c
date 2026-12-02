#include "../extension/public/libraries/K10AIUnifiedExt/src/esp-nn/esp_nn_sram_filter.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    int8_t filter[16];
    for (int i = 0; i < 16; ++i)
        filter[i] = (int8_t)i;

    esp_nn_sram_filter_reset_stats();
    esp_nn_sram_filter_set_enabled(0);
    assert(esp_nn_filter_from_internal(filter, sizeof(filter)) == filter);
    EspNnSramFilterStats stats = esp_nn_sram_filter_get_stats();
    assert(stats.calls == 1);
    assert(stats.disabled == 1);

    esp_nn_sram_filter_reset_stats();
    esp_nn_sram_filter_set_enabled(1);
    const int8_t *cached = esp_nn_filter_from_internal(filter, sizeof(filter));
    assert(cached != filter);
    assert(memcmp(cached, filter, sizeof(filter)) == 0);
    stats = esp_nn_sram_filter_get_stats();
    assert(stats.calls == 1);
    assert(stats.hits == 1);
    assert(stats.bytes_copied == sizeof(filter));
    assert(stats.copy_us > 0);

    esp_nn_sram_filter_reset_stats();
    assert(esp_nn_filter_from_internal(filter, 48 * 1024 + 1) == filter);
    stats = esp_nn_sram_filter_get_stats();
    assert(stats.fallbacks == 1);

    esp_nn_sram_filter_reset_stats();
    void *scratch = esp_nn_scratch_from_internal(1024);
    assert(scratch != NULL);
    assert(((uintptr_t)scratch & 15u) == 0);
    stats = esp_nn_sram_filter_get_stats();
    assert(stats.scratch_hits == 1);
    void *large = esp_nn_scratch_from_internal(64 * 1024);
    assert(large != NULL);
    stats = esp_nn_sram_filter_get_stats();
    assert(stats.scratch_hits == 2);
    assert(esp_nn_scratch_from_internal(128 * 1024 + 1) == NULL);
    stats = esp_nn_sram_filter_get_stats();
    assert(stats.scratch_fallbacks == 1);
    return 0;
}
