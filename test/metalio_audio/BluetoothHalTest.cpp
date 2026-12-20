#include <Arduino.h>
#include <HalMetalioBluetooth.h>
#include <HalMetalioSpeaker.h>
#include <HardwareSerial.h>
#include <MetalioEInk4PlusBoard.h>
#include <driver/i2s_std.h>

#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using State = HalMetalioBluetooth::State;
using Key = HalMetalioBluetooth::RemoteKey;
static_assert(static_cast<uint8_t>(Key::Play) == 2);
static_assert(static_cast<uint8_t>(Key::Pause) == 3);
static_assert(static_cast<uint8_t>(Key::Previous) == 4);
static_assert(static_cast<uint8_t>(Key::Next) == 5);
namespace {
void scan(HalMetalioBluetooth& bt) {
  assert(bt.scan());
  assert(Serial1.opened && Serial1.rxSize == 2048);
  assert(bt.state() == State::Preparing && !fake::speakerAmp);
  delay(699);
  assert(!bt.poll());
  delay(1);
  assert(bt.poll() && bt.state() == State::ModePending);
  Serial1.inject("SET MODE ");
  assert(!bt.poll());
  Serial1.inject("2\r\n");
  assert(bt.poll() && bt.state() == State::Scanning);
}
void pump(HalMetalioBluetooth& bt) {
  while (Serial1.available()) bt.poll();
}
}
int main() {
  HalMetalioBluetooth bt;
  scan(bt);
  Serial1.inject("AT+BT:0123\r\nAT+BT:XXXXXX123456invalid\r\n");
  Serial1.inject("AT+BT:001122aAbBcCNév\r\nAT+BT:001122AABBCCÚj név\r\n");
  Serial1.inject("AT+BT:0123456789AB" + std::string(200, 'x') + "\r\n");
  for (int i = 0; i < 15; ++i) {
    char message[64];
    std::snprintf(message, sizeof(message), "AT+BT:%012XDevice %d\r\n", i, i);
    Serial1.inject(message);
  }
  Serial1.inject("INQ COMPLETE\r\n");
  pump(bt);
  assert(bt.state() == State::Ready && bt.count() == 12);
  uint8_t code = 0;
  Serial1.inject("AT+AVRCP=2\r\n");
  pump(bt);
  assert(!bt.takeRemoteCode(code));
  assert(std::strcmp(bt.device(0).address, "001122AABBCC") == 0);
  assert(std::strcmp(bt.device(0).name, "Új név") == 0);
  assert(!bt.connect(12) && bt.connect(0));
  assert(Serial1.sent.find("AT+CONNECT=001122AABBCC\r\n") != std::string::npos);
  Serial1.inject("CONNECTING\r\nCONNECT SUCCESS\r\n");
  pump(bt);
  assert(bt.state() == State::Connected);
  Serial1.inject("AT+AVR");
  assert(!bt.poll() && !bt.takeRemoteCode(code));
  Serial1.inject("CP=2\r\nAT+AVRCP=3\r\nAT+AVRCP=4\r\nAT+AVRCP=5\r\n"
                 "AT+AVRCP=99\r\nAT+AVRCP=2bad\r\nAT+AVRCP=256\r\nAT+AVRCP=\r\n");
  assert(!bt.poll());  // remote codes don't change the connection state
  for (uint8_t expected : {2, 3, 4, 5, 99}) {
    assert(bt.takeRemoteCode(code) && code == expected);
  }
  assert(!bt.takeRemoteCode(code));
  for (int i = 0; i < 40; ++i) Serial1.inject("AT+AVRCP=4\n");
  assert(!bt.poll());
  for (int i = 0; i < 40; ++i) assert(bt.takeRemoteCode(code) && code == 4);
  assert(!bt.takeRemoteCode(code));
  Serial1.inject("AT+AVRCP=5\r\nAT+AVRCP=4\r\n");
  assert(!bt.poll());
  assert(bt.takeRemoteCode(code) && code == static_cast<uint8_t>(Key::Next));
  assert(bt.takeRemoteCode(code) && code == static_cast<uint8_t>(Key::Previous));
  assert(!bt.takeRemoteCode(code));
  // Real HAL's I2S output must not reopen UART or enable the speaker amp.
  const std::atomic<bool> cancelled{false};
  const auto commands = Serial1.sent;
  for (int i = 0; i < 3; ++i) {
    HalMetalioSpeaker output;
    assert(output.begin(cancelled, true));
    assert(output.amplifier(true) && !fake::speakerAmp && fake::ampEnables == 0);
    int32_t frame[2]{};
    assert(output.write(frame, 1) == 1);
    assert(output.amplifier(false));
  }
  assert(!fake::i2sOpen && Serial1.opened && Serial1.sent == commands && bt.state() == State::Connected);
  Serial1.inject("AT+AVRCP=2\r\nREMOTE DISCON\r\nAT+AVRCP=4\r\n");
  pump(bt);
  assert(bt.state() == State::Lost && !bt.takeRemoteCode(code));
  bt.end();
  assert(!Serial1.opened && Serial1.rxSize == 256 && !fake::speakerAmp && bt.state() == State::Off);
  assert(Serial1.sent.find("AT+RX=2\r\nAT+MODE=1\r\n") != std::string::npos);
  {
    HalMetalioSpeaker output;
    assert(output.begin(cancelled));
    assert(output.amplifier(true) && fake::speakerAmp && fake::ampEnables == 1);
  }
  assert(!Serial1.opened && !fake::speakerAmp);
  // A stored-device reconnect needs a separate user action.
  scan(bt);
  Serial1.inject("CONNECT SUCCESS\r\n");
  pump(bt);
  assert(bt.state() == State::Reconnected && !bt.connect(0));
  Serial1.inject("AT+AVRCP=2\r\n");
  pump(bt);
  assert(!bt.takeRemoteCode(code));
  assert(bt.useReconnected() && bt.state() == State::Connected);
  Serial1.inject("DISCONNECTED\r\n");
  pump(bt);
  assert(bt.state() == State::Lost);
  bt.end();
  scan(bt);
  delay(25000);
  assert(bt.poll() && bt.state() == State::Failed);
  scan(bt); // retry without reopening UART
  Serial1.inject("AT+BT:123456789ABCheadphones\r\nINQ COMPLETE\r\n");
  pump(bt);
  assert(bt.connect(0));
  Serial1.inject("REMOTE DISCON\r\n");
  pump(bt);
  assert(bt.state() == State::Failed);
  scan(bt);
  Serial1.inject("AT+BT:123456789ABCheadphones\r\nINQ COMPLETE\r\n");
  pump(bt);
  assert(bt.connect(0));
  delay(30000);
  assert(bt.poll() && bt.state() == State::Failed);
  bt.end();
  assert(!Serial1.opened);
  assert(bt.scan());
  delay(700);
  bt.poll();
  delay(2000);
  assert(bt.poll() && bt.state() == State::Failed);
  bt.end();
  // A stale discovery name must not impersonate the mode-1 acknowledgement.
  Serial1.begin(115200, SERIAL_8N1, 38, 39);
  Serial1.speakerAck = "AT+BT:123456789ABC SET MODE 1\r\n";
  assert(!HalMetalioSpeaker::selectSpeakerMode(cancelled));
  Serial1.speakerAck = " SET MODE 1 \r\n";
  assert(HalMetalioSpeaker::selectSpeakerMode(cancelled));
  Serial1.end();
  fake::boardReady = false;
  assert(!bt.scan() && bt.state() == State::Failed && !Serial1.opened);
  bt.end();
  std::puts("BH1098 mode, scan framing, addresses, dedup/cap, connect, timeout, link loss, exclusive UART/I2S, amplifier fallback and remote notification framing/gating/order PASS");
}
