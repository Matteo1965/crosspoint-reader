#pragma once
#include <cassert>
#include <cstddef>
#include <cstring>
#include <deque>
#include <string>
inline constexpr int SERIAL_8N1 = 0;
class HardwareSerial {
 public:
  bool opened = false, autoSpeakerAck = true;
  size_t rxSize = 256;
  std::deque<char> rx;
  std::string sent;
  std::string speakerAck = "SET MODE 1\r\n";
  void inject(const std::string& value) { for (char c : value) rx.push_back(c); }
  size_t setRxBufferSize(size_t n) { assert(!opened); return rxSize = n; }
  void begin(int baud, int, int rxPin, int txPin) {
    assert(!opened && baud == 115200 && rxPin == 38 && txPin == 39);
    opened = true;
  }
  void end() { assert(opened); opened = false; rx.clear(); }
  int available() { return static_cast<int>(rx.size()); }
  int read() {
    if (rx.empty()) return -1;
    unsigned char c = rx.front();
    rx.pop_front();
    return c;
  }
  size_t print(const char* msg) {
    assert(opened);
    sent += msg;
    if (autoSpeakerAck && std::strcmp(msg, "AT+MODE=1\r\n") == 0) inject(speakerAck);
    return std::strlen(msg);
  }
};
inline HardwareSerial Serial1;
