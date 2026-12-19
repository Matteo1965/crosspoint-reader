#pragma once
#include <cassert>
#include <cstddef>
#include <cstdint>
using i2s_chan_handle_t = void*;
inline constexpr int ESP_OK=0, I2S_NUM_0=0, I2S_ROLE_SLAVE=0, I2S_DATA_BIT_WIDTH_32BIT=32,
  I2S_SLOT_MODE_STEREO=2, I2S_GPIO_UNUSED=-1, GPIO_NUM_42=42, GPIO_NUM_43=43, GPIO_NUM_44=44, GPIO_NUM_45=45;
struct i2s_chan_config_t { int dma_desc_num=0, dma_frame_num=0; bool auto_clear_after_cb=false; };
struct i2s_std_config_t {
  int clk_cfg=0, slot_cfg=0;
  struct { int mclk, bclk, ws, dout, din; } gpio_cfg{};
};
#define I2S_CHANNEL_DEFAULT_CONFIG(num, role) i2s_chan_config_t{}
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) (rate)
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits, mode) (bits)
namespace fake { inline bool i2sOpen=false, i2sEnabled=false; }
inline int i2s_new_channel(i2s_chan_config_t*, i2s_chan_handle_t* tx, void*) {
  assert(!fake::i2sOpen);
  fake::i2sOpen = true; *tx = &fake::i2sOpen; return ESP_OK;
}
inline int i2s_channel_init_std_mode(i2s_chan_handle_t, i2s_std_config_t* c) {
  assert(c->clk_cfg==16000 && c->slot_cfg==32 && c->gpio_cfg.bclk==42 && c->gpio_cfg.ws==43);
  return ESP_OK;
}
inline int i2s_channel_enable(i2s_chan_handle_t) { fake::i2sEnabled=true; return ESP_OK; }
inline int i2s_channel_disable(i2s_chan_handle_t) { fake::i2sEnabled=false; return ESP_OK; }
inline int i2s_del_channel(i2s_chan_handle_t) { fake::i2sOpen=false; return ESP_OK; }
inline int i2s_channel_write(i2s_chan_handle_t, const void*, size_t bytes, size_t* written, int) {
  assert(fake::i2sEnabled); *written=bytes; return ESP_OK;
}
