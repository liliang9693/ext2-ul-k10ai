#pragma once

// 默认关闭串口调试。编译时加 -DK10AI_DEBUG_SERIAL=1 可恢复 PERF/装载日志。
// 积木「打印模型信息」走 K10AI_USER_*，不受此开关影响。
#ifndef K10AI_DEBUG_SERIAL
#define K10AI_DEBUG_SERIAL 0
#endif

#if K10AI_DEBUG_SERIAL
#define K10AI_PRINTF(...) Serial.printf(__VA_ARGS__)
#define K10AI_PRINT(...) Serial.print(__VA_ARGS__)
#define K10AI_PRINTLN(...) Serial.println(__VA_ARGS__)
#define K10AI_FLUSH() Serial.flush()
#define K10AI_LOGF(...)                                                        \
  do {                                                                         \
    Serial.printf("[K10AI] " __VA_ARGS__);                                     \
    Serial.println();                                                          \
  } while (0)
#else
#define K10AI_PRINTF(...) ((void)0)
#define K10AI_PRINT(...) ((void)0)
#define K10AI_PRINTLN(...) ((void)0)
#define K10AI_FLUSH() ((void)0)
#define K10AI_LOGF(...) ((void)0)
#endif

#define K10AI_USER_PRINTF(...) Serial.printf(__VA_ARGS__)
#define K10AI_USER_PRINT(...) Serial.print(__VA_ARGS__)
#define K10AI_USER_PRINTLN(...) Serial.println(__VA_ARGS__)
#define K10AI_USER_LOGF(...)                                                   \
  do {                                                                         \
    Serial.printf("[K10AI] " __VA_ARGS__);                                     \
    Serial.println();                                                          \
  } while (0)
