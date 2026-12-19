#pragma once

#if HU_METALIO_MP3
#include <array>
#include <cstddef>
#include <cstdint>

// Foreground MP3 activity owns this UART session exclusively, after joining the
// speaker worker. While connected the I2S feeder owns only I2S, never UART.
class HalMetalioBluetooth {
 public:
  enum class State { Off, Preparing, ModePending, Scanning, Ready, Connecting, Reconnected, Connected, Failed, Lost };
  struct Device {
    char address[13]{};
    char name[64]{};
  };
  static constexpr size_t MAX_DEVICES = 12;

  HalMetalioBluetooth() = default;
  ~HalMetalioBluetooth();
  HalMetalioBluetooth(const HalMetalioBluetooth&) = delete;
  HalMetalioBluetooth& operator=(const HalMetalioBluetooth&) = delete;
  bool scan();
  bool connect(size_t index);
  bool useReconnected();
  bool poll();  // nonblocking; true when the visible state changes
  void end();   // switch to mode 1, mute, close UART; bounded wait
  State state() const { return current; }
  size_t count() const { return devicesFound; }
  const Device& device(size_t index) const { return devices[index]; }
  bool busy() const;

 private:
  std::array<Device, MAX_DEVICES> devices{};
  size_t devicesFound = 0;
  State current = State::Off;
  bool uartOpen = false;
  uint32_t started = 0;
  char line[160]{};
  size_t lineSize = 0;
  bool discardLine = false;

  bool send(const char* command);
  void transition(State next);
  void handleLine();
  void addDevice(const char* payload);
};
#endif
