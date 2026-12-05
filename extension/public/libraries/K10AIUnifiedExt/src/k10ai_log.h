#pragma once

// 默认静默；保留编译开关 -DK10AI_DEBUG_SERIAL=1，也可由积木在运行时开启。
#ifndef K10AI_DEBUG_SERIAL
#define K10AI_DEBUG_SERIAL 0
#endif

#ifdef __cplusplus
extern "C"
#endif
void k10ai_debug_serial_print(const char *message);

#ifdef __cplusplus
bool k10ai_debug_serial_enabled();
void k10ai_wait_serial_debug();

#define K10AI_DEBUG_ONLY(...)                                                  \
  do {                                                                         \
    if (k10ai_debug_serial_enabled()) {                                        \
      __VA_ARGS__;                                                             \
    }                                                                          \
  } while (0)
#define K10AI_PRINTF(...) K10AI_DEBUG_ONLY(Serial.printf(__VA_ARGS__))
#define K10AI_PRINT(...) K10AI_DEBUG_ONLY(Serial.print(__VA_ARGS__))
#define K10AI_PRINTLN(...) K10AI_DEBUG_ONLY(Serial.println(__VA_ARGS__))
#define K10AI_FLUSH() K10AI_DEBUG_ONLY(Serial.flush())
#define K10AI_LOGF(...) K10AI_DEBUG_ONLY(K10AI_USER_LOGF(__VA_ARGS__))

// 主动打印的模型信息不受调试开关影响。
#define K10AI_USER_PRINTF(...) Serial.printf(__VA_ARGS__)
#define K10AI_USER_PRINT(...) Serial.print(__VA_ARGS__)
#define K10AI_USER_PRINTLN(...) Serial.println(__VA_ARGS__)
#define K10AI_USER_LOGF(...)                                                   \
  do {                                                                         \
    Serial.printf("[K10AI] " __VA_ARGS__);                                     \
    Serial.println();                                                          \
  } while (0)
#endif
