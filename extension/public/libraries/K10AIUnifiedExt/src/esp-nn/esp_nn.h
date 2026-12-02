// Copyright 2020-2021 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

/* ESP_NN: injected for Arduino IDE build (UNIHIKER K10 / ESP32-S3) */
#ifndef ESP_NN
#define ESP_NN 1
#endif
#ifndef CONFIG_NN_OPTIMIZED
#define CONFIG_NN_OPTIMIZED 1
#endif

// Profiling builds expose per-op timings in ai_task.cpp. Set to 0 after tuning
// to remove two esp_timer_get_time() calls from every instrumented operator.
#ifndef K10AI_PROFILE_ESP_NN_OPS
#define K10AI_PROFILE_ESP_NN_OPS 1
#endif
#if K10AI_PROFILE_ESP_NN_OPS
#define K10AI_OP_PROFILE_START(name) const long long name = esp_timer_get_time()
#define K10AI_OP_PROFILE_ADD(total, name) \
  ((total) += esp_timer_get_time() - (name))
#else
#define K10AI_OP_PROFILE_START(name) ((void)0)
#define K10AI_OP_PROFILE_ADD(total, name) ((void)0)
#endif

/* Fallback: select the S3 optimized path when no IDF target macro is visible
 * (e.g. assembly/translation units that do not include sdkconfig.h) */
#if defined(CONFIG_NN_OPTIMIZED) && !defined(ARCH_ESP32_S3) && !defined(ARCH_ESP32)
#if !defined(CONFIG_IDF_TARGET_ESP32) && !defined(CONFIG_IDF_TARGET_ESP32S2) && !defined(CONFIG_IDF_TARGET_ESP32C3)
#define ARCH_ESP32_S3 1
#endif
#endif

#if defined(CONFIG_NN_OPTIMIZED)
// select apt optimisations
#ifdef CONFIG_IDF_TARGET_ESP32S3
#define ARCH_ESP32_S3 1
#endif
#ifdef CONFIG_IDF_TARGET_ESP32
#define ARCH_ESP32 1
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* reference kernels included by default */
#include "esp_nn_ansi_headers.h"

#if defined(CONFIG_NN_OPTIMIZED)
#if defined(ARCH_ESP32_S3)
#include "esp_nn_esp32s3.h"
#else // for other platforms use generic optimisations
#include "esp_nn_generic_opt.h"
#endif // #if defined(ARCH_ESP32_S3)
#else
#include "esp_nn_ansi_c.h"
#endif

#ifdef __cplusplus
}
#endif
