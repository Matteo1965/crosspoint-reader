#pragma once

#include <cstdint>

namespace Mp3SleepTimer {
inline constexpr int16_t Open = -2;
inline constexpr int16_t ChapterEnd = -1;
inline constexpr int16_t Off = 0;
inline constexpr int16_t Options[] = {Off, 15, 30, 45, 60, 90, ChapterEnd};

class Timer {
 public:
  bool set(int16_t value, uint32_t now) {
    for (const int16_t option : Options) {
      if (value == option) {
        selection_ = value;
        started_ = now;
        return true;
      }
    }
    return false;
  }

  int16_t selection() const { return selection_; }
  bool active() const { return selection_ != Off; }
  bool defersIdleSleep(bool playing) const {
    return selection_ > Off || (selection_ == ChapterEnd && playing);
  }
  bool expires(uint32_t now, bool chapterFinished) const {
    if (selection_ == ChapterEnd) return chapterFinished;
    return selection_ > Off && now - started_ >= duration();
  }
  uint32_t remainingMinutes(uint32_t now) const {
    if (selection_ <= Off || expires(now, false)) return 0;
    return (duration() - (now - started_) + 59999) / 60000;
  }
  void clear() { selection_ = Off; }

 private:
  int16_t selection_ = Off;
  uint32_t started_ = 0;
  uint32_t duration() const { return static_cast<uint32_t>(selection_) * 60000; }
};
}  // namespace Mp3SleepTimer
