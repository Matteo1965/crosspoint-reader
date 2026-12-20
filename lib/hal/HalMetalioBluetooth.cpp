#if HU_METALIO_MP3
#include "HalMetalioBluetooth.h"

#include <Arduino.h>
#include <HardwareSerial.h>
#include <Logging.h>
#include <MetalioEInk4PlusBoard.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "HalMetalioSpeaker.h"

namespace {
constexpr uint32_t MODE_PREPARE_MS = 700;
constexpr uint32_t MODE_TIMEOUT_MS = 2000;
constexpr uint32_t SCAN_TIMEOUT_MS = 25000;
constexpr uint32_t CONNECT_TIMEOUT_MS = 30000;

char upperHex(char c) {
  if (c >= '0' && c <= '9') return c;
  if (c >= 'A' && c <= 'F') return c;
  if (c >= 'a' && c <= 'f') return static_cast<char>(c - 'a' + 'A');
  return 0;
}

// Keep device labels bounded and valid UTF-8 even when a remote name is
// malformed or its final code point would exceed the fixed label buffer.
void copyName(char (&out)[64], const char* input) {
  size_t n = 0;
  while (*input && n < sizeof(out) - 1) {
    const auto c = static_cast<uint8_t>(*input);
    if (c < 0x80) {
      out[n++] = c >= 32 && c != 127 ? static_cast<char>(c) : '?';
      ++input;
      continue;
    }
    const size_t width = c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 :
                         c >= 0xf0 && c <= 0xf4 ? 4 : 0;
    bool valid = width != 0;
    for (size_t i = 1; valid && i < width; ++i) {
      const auto next = static_cast<uint8_t>(input[i]);
      valid = next >= 0x80 && next <= 0xbf;
      if (i == 1 && ((c == 0xe0 && next < 0xa0) || (c == 0xed && next >= 0xa0) ||
                     (c == 0xf0 && next < 0x90) || (c == 0xf4 && next >= 0x90))) valid = false;
    }
    if (!valid) {
      out[n++] = '?';
      ++input;
      continue;
    }
    if (n + width >= sizeof(out)) break;
    std::memcpy(out + n, input, width);
    n += width;
    input += width;
  }
  out[n] = '\0';
}
}  // namespace

HalMetalioBluetooth::~HalMetalioBluetooth() { end(); }

void HalMetalioBluetooth::transition(State next) {
  if (next != State::Connected) remoteRead = remoteWrite = 0;
  current = next;
  started = millis();
}

bool HalMetalioBluetooth::send(const char* command) {
  return uartOpen && Serial1.print(command) == std::strlen(command) && Serial1.print("\r\n") == 2;
}

bool HalMetalioBluetooth::busy() const {
  return current == State::Preparing || current == State::ModePending ||
         current == State::Scanning || current == State::Connecting;
}

bool HalMetalioBluetooth::scan() {
  if (busy() || current == State::Connected || current == State::Reconnected) return false;
  if (!freeink::metalioplus::ensureBooted() ||
      !freeink::metalioplus::setOutput(freeink::metalioplus::PIN_AMP_ENABLE, false)) {
    transition(State::Failed);
    return false;
  }
  if (!uartOpen) {
    Serial1.setRxBufferSize(2048);
    Serial1.begin(115200, SERIAL_8N1, 38, 39);
    uartOpen = true;
  }
  for (size_t i = 0; i < 2048 && Serial1.available(); ++i) Serial1.read();
  lineSize = 0;
  discardLine = false;
  devicesFound = 0;
  if (!send("AT+TX=1")) {
    transition(State::Failed);
    return false;
  }
  transition(State::Preparing);
  return true;
}

bool HalMetalioBluetooth::connect(size_t index) {
  if (current != State::Ready || index >= devicesFound) return false;
  char command[24];
  std::snprintf(command, sizeof(command), "AT+CONNECT=%s", devices[index].address);
  if (!send(command)) {
    transition(State::Failed);
    return false;
  }
  transition(State::Connecting);
  return true;
}

bool HalMetalioBluetooth::useReconnected() {
  if (current != State::Reconnected) return false;
  transition(State::Connected);
  return true;
}

void HalMetalioBluetooth::addDevice(const char* payload) {
  Device entry{};
  for (size_t i = 0; i < 12; ++i) {
    entry.address[i] = upperHex(payload[i]);
    if (!entry.address[i]) return;
  }
  copyName(entry.name, payload + 12);
  for (size_t i = 0; i < devicesFound; ++i) {
    if (std::strcmp(devices[i].address, entry.address) == 0) {
      devices[i] = entry;
      return;
    }
  }
  if (devicesFound < devices.size()) devices[devicesFound++] = entry;
}

bool HalMetalioBluetooth::takeRemoteCode(uint8_t& code) {
  if (current != State::Connected || remoteRead == remoteWrite) return false;
  code = remoteCodes[remoteRead++];
  if (remoteRead == remoteWrite) remoteRead = remoteWrite = 0;
  return true;
}

void HalMetalioBluetooth::handleLine() {
  // Vendor protocol: confirm mode 2, discover, select a 12-digit address,
  // then wait for the explicit CONNECT SUCCESS event before routing audio.
  // Trim only framing spaces; names are kept as announced.
  const char* message = line;
  while (*message == ' ') ++message;
  const auto matches = [message](const char* token) {
    const size_t n = std::strlen(token);
    return std::strncmp(message, token, n) == 0 &&
           (message[n] == '\0' || message[n] == ' ' || message[n] == ':');
  };
  // Only accept complete decimal notifications from an authorized connection.
  if (current == State::Connected && std::strncmp(message, "AT+AVRCP=", 9) == 0) {
    const char* number = message + 9;
    unsigned code = 0;
    size_t digits = 0;
    while (*number >= '0' && *number <= '9' && digits < 3) {
      code = code * 10 + static_cast<unsigned>(*number++ - '0');
      ++digits;
    }
    while (*number == ' ') ++number;
    if (digits && !*number && code <= 255 && remoteWrite < remoteCodes.size()) {
      remoteCodes[remoteWrite++] = static_cast<uint8_t>(code);
    }
    return;
  }
  if (current == State::ModePending && matches("SET MODE 2")) {
    transition(send("AT+INQUIRING") ? State::Scanning : State::Failed);
  } else if (current == State::Scanning && std::strncmp(message, "AT+BT:", 6) == 0) {
    addDevice(message + 6);
  } else if (current == State::Scanning && matches("INQ COMPLETE")) {
    transition(State::Ready);
  } else if (current == State::Connecting && matches("CONNECT SUCCESS")) {
    transition(State::Connected);
  } else if ((current == State::Scanning || current == State::Ready) && matches("CONNECT SUCCESS")) {
    // Chip-managed reconnection is possible; require the user's consent
    // before private audio is sent to an automatically connected device.
    transition(State::Reconnected);
  } else if (matches("CONNECT TIMEOUT") || matches("REMOTE DISCON") ||
             matches("DISCONNECTED") || matches("DISCONNECT")) {
    if (current == State::Connecting) transition(State::Failed);
    else if (current == State::Connected || current == State::Reconnected) transition(State::Lost);
  }
}

bool HalMetalioBluetooth::poll() {
  if (!uartOpen) return false;
  const auto previous = current;
  for (size_t i = 0; i < 512 && Serial1.available(); ++i) {
    const int c = Serial1.read();
    if (c < 0) break;
    if (c == '\r' || c == '\n') {
      if (!discardLine && lineSize) {
        line[lineSize] = '\0';
        handleLine();
      }
      lineSize = 0;
      discardLine = false;
    } else if (c >= 32 && c != 127 && !discardLine) {
      if (lineSize < sizeof(line) - 1) line[lineSize++] = static_cast<char>(c);
      else discardLine = true;
    } else if (c < 32 || c == 127) {
      discardLine = true;
    }
  }
  const uint32_t elapsed = millis() - started;
  if (current == State::Preparing && elapsed >= MODE_PREPARE_MS) {
    transition(send("AT+MODE=2") ? State::ModePending : State::Failed);
  } else if ((current == State::ModePending && elapsed >= MODE_TIMEOUT_MS) ||
             (current == State::Scanning && elapsed >= SCAN_TIMEOUT_MS) ||
             (current == State::Connecting && elapsed >= CONNECT_TIMEOUT_MS)) {
    transition(State::Failed);
  }
  return previous != current;
}

void HalMetalioBluetooth::end() {
  if (uartOpen) {
    freeink::metalioplus::setOutput(freeink::metalioplus::PIN_AMP_ENABLE, false);
    const std::atomic<bool> notCancelled{false};
    if (!HalMetalioSpeaker::selectSpeakerMode(notCancelled)) {
      LOG_ERR("MP3", "Audio chip did not restore speaker mode after Bluetooth");
    }
    Serial1.end();
    Serial1.setRxBufferSize(256);
    uartOpen = false;
  }
  devicesFound = 0;
  transition(State::Off);
}
#endif
