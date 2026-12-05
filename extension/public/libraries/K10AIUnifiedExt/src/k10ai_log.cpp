#include <Arduino.h>
#include <atomic>
#include "k10ai_log.h"

namespace
{
  std::atomic<bool> s_debugSerial{K10AI_DEBUG_SERIAL != 0};
}

bool k10ai_debug_serial_enabled()
{
  return s_debugSerial.load(std::memory_order_relaxed);
}

void k10ai_wait_serial_debug()
{
  if (!Serial)
    Serial.begin(115200);
  while (!Serial)
    delay(10);
  s_debugSerial.store(true, std::memory_order_relaxed);
}

void k10ai_debug_serial_print(const char *message)
{
  K10AI_PRINT(message);
}
