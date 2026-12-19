#if HU_METALIO_MP3
#include "HalMetalioSpeaker.h"

#include <Arduino.h>
#include <HardwareSerial.h>
#include <Logging.h>
#include <MetalioEInk4PlusBoard.h>
#include <driver/i2s_std.h>

#include <cstring>

namespace {
constexpr int UART_TX = 39;
constexpr int UART_RX = 38;
constexpr uint32_t SAMPLE_RATE = 16000;

}  // namespace

// BH1098 mode 1 makes the module the I2S clock master.
bool HalMetalioSpeaker::selectSpeakerMode(const std::atomic<bool>& cancelled) {
  for (int i = 0; i < 256 && Serial1.available(); ++i) Serial1.read();
  Serial1.print("AT+RX=2\r\n");
  const uint32_t start = millis();
  while (!cancelled && millis() - start < 700) {
    for (int i = 0; i < 128 && Serial1.available(); ++i) Serial1.read();
    delay(5);
  }
  if (cancelled) return false;
  Serial1.print("AT+MODE=1\r\n");
  char line[96] = {};
  size_t pos = 0;
  bool discard = false;
  const uint32_t sent = millis();
  while (!cancelled && millis() - sent < 1000) {
    for (int i = 0; i < 128 && Serial1.available(); ++i) {
      const int ch = Serial1.read();
      if (ch == '\r' || ch == '\n') {
        while (pos && line[pos - 1] == ' ') --pos;
        line[pos] = '\0';
        const char* message = line;
        while (*message == ' ') ++message;
        if (!discard && std::strcmp(message, "SET MODE 1") == 0) return true;
        pos = 0;
        discard = false;
      } else if (!discard && ch >= 32 && ch < 127 && pos < sizeof(line) - 1) {
        line[pos++] = static_cast<char>(ch);
      } else {
        discard = true;
      }
    }
    delay(5);
  }
  return false;
}

HalMetalioSpeaker::~HalMetalioSpeaker() { end(); }

bool HalMetalioSpeaker::begin(const std::atomic<bool>& cancelled, bool bluetooth) {
  bluetoothOutput = bluetooth;
  if (!freeink::metalioplus::ensureBooted() || !amplifier(false)) return false;
  // The activity owns UART and the already confirmed mode 2 for Bluetooth.
  // Never reselect the speaker or disconnect on a seek/chapter transition.
  if (!bluetoothOutput) {
    Serial1.begin(115200, SERIAL_8N1, UART_RX, UART_TX);
    uartOpen = true;
    if (!selectSpeakerMode(cancelled)) {
      LOG_ERR("MP3", "Audio chip did not acknowledge speaker mode");
      end();
      return false;
    }
  }

  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
  chan.dma_desc_num = 4;
  chan.dma_frame_num = 240;
  chan.auto_clear_after_cb = true;
  i2s_chan_handle_t handle = nullptr;
  if (i2s_new_channel(&chan, &handle, nullptr) != ESP_OK) {
    LOG_ERR("MP3", "Cannot allocate I2S TX channel");
    end();
    return false;
  }
  tx = handle;
  i2s_std_config_t config = {};
  config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = GPIO_NUM_42;
  config.gpio_cfg.ws = GPIO_NUM_43;
  config.gpio_cfg.dout = GPIO_NUM_44;
  config.gpio_cfg.din = GPIO_NUM_45;
  if (i2s_channel_init_std_mode(handle, &config) != ESP_OK || i2s_channel_enable(handle) != ESP_OK) {
    LOG_ERR("MP3", "Cannot initialize I2S TX channel");
    end();
    return false;
  }
  channelEnabled = true;
  return true;
}

bool HalMetalioSpeaker::amplifier(bool enabled) {
  if (bluetoothOutput) enabled = false;
  if (freeink::metalioplus::setOutput(freeink::metalioplus::PIN_AMP_ENABLE, enabled)) return true;
  LOG_ERR("MP3", "Amplifier control failed");
  return false;
}

size_t HalMetalioSpeaker::write(const int32_t* stereo, size_t frames) {
  if (!tx || !channelEnabled) return 0;
  size_t written = 0;
  i2s_channel_write(static_cast<i2s_chan_handle_t>(tx), stereo, frames * 2 * sizeof(int32_t), &written, 100);
  return written / (2 * sizeof(int32_t));
}

void HalMetalioSpeaker::end() {
  if (uartOpen || bluetoothOutput) {
    if (!amplifier(false)) amplifier(false);
  }
  if (tx) {
    const auto handle = static_cast<i2s_chan_handle_t>(tx);
    if (channelEnabled) i2s_channel_disable(handle);
    i2s_del_channel(handle);
    tx = nullptr;
    channelEnabled = false;
  }
  if (uartOpen) {
    Serial1.end();
    uartOpen = false;
  }
  bluetoothOutput = false;
}
#endif
