#pragma once
namespace fake {
inline bool speakerAmp = false, boardReady = true, ampReady = true;
inline int ampEnables = 0;
}
namespace freeink::metalioplus {
inline constexpr int PIN_AMP_ENABLE = 4;
inline bool ensureBooted() { return fake::boardReady; }
inline bool setOutput(int pin, bool on) {
  if (pin != PIN_AMP_ENABLE || !fake::ampReady) return false;
  fake::speakerAmp = on;
  if (on) ++fake::ampEnables;
  return true;
}
}
