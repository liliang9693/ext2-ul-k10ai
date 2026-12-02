#include "esp_nn_defs.h"

#include <assert.h>
#include <stdint.h>

void esp_nn_depthwise_conv_s8_mult1_3x3_padded_esp32s3(void) {}
void esp_nn_s8_to_s16_esp32s3(void) {}
void esp_nn_aligned_s8_to_s16_with_offset_esp32s3(void) {}
void esp_nn_depthwise_conv_s16_mult1_3x3_esp32s3(void) {}
void esp_nn_depthwise_conv_s16_mult8_3x3_esp32s3(void) {}
void esp_nn_depthwise_conv_s16_mult8_esp32s3(void) {}
void esp_nn_depthwise_conv_s16_mult4_esp32s3(void) {}


int esp_nn_get_depthwise_conv_scratch_size_esp32s3(const data_dims_t *input_dims,
                                                   const data_dims_t *filter_dims,
                                                   const data_dims_t *output_dims,
                                                   const dw_conv_params_t *conv_params);

int main(void)
{
    data_dims_t input = {.width = 112, .height = 112, .channels = 32, .extra = 1};
    data_dims_t filter = {.width = 3, .height = 3, .channels = 32, .extra = 0};
    data_dims_t output = {.width = 112, .height = 112, .channels = 32, .extra = 1};
    dw_conv_params_t params = {
        .in_offset = 0,
        .out_offset = 0,
        .ch_mult = 1,
        .stride = {.width = 1, .height = 1},
        .padding = {.width = 1, .height = 1},
        .dilation = {.width = 1, .height = 1},
        .activation = {.min = -128, .max = 127},
    };

    int bytes = esp_nn_get_depthwise_conv_scratch_size_esp32s3(
        &input, &filter, &output, &params);
    int full_pad = (112 + 2) * (112 + 2) * 32;
    assert(bytes > 0);
    assert(bytes < full_pad);
    assert(bytes <= 128 * 1024);
    return 0;
}
