#pragma once
#include <atomic>
#include <chrono>
#include <thread>
namespace fake {
inline std::atomic<int> failCore{-1}, tasks{0};
}
inline int xTaskCreatePinnedToCore(void (*entry)(void*), const char*, unsigned, void* context, int, void*, int core) {
  if (fake::failCore == core) return 0;
  ++fake::tasks;
  std::thread([entry, context] {
    entry(context);
    --fake::tasks;
  }).detach();
  return pdPASS;
}
inline void vTaskDelay(unsigned ms) {
  std::this_thread::sleep_for(std::chrono::milliseconds(ms ? ms : 1));
}
inline void vTaskDelete(void*) {}
inline unsigned uxTaskGetStackHighWaterMark(void*) { return 4096; }
