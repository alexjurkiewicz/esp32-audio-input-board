#include "taa5212.h"

#include "esphome/core/log.h"

namespace esphome::taa5212 {

static const char *const TAG = "taa5212";

static constexpr uint8_t REG_PAGE = 0x00;
static constexpr uint8_t REG_SW_RESET = 0x01;
static constexpr uint8_t REG_DEV_MISC_CFG = 0x02;
static constexpr uint8_t REG_MISC_CFG1 = 0x05;
static constexpr uint8_t REG_GPI_CFG = 0x0D;
static constexpr uint8_t REG_INTF_CFG0 = 0x0F;
static constexpr uint8_t REG_PASI_CFG0 = 0x1A;
static constexpr uint8_t REG_PASI_TX_CFG0 = 0x1B;
static constexpr uint8_t REG_PASI_TX_CFG2 = 0x1D;
static constexpr uint8_t REG_CLK_CFG0 = 0x32;
static constexpr uint8_t REG_CLK_CFG2 = 0x34;
static constexpr uint8_t REG_CNT_CLK_CFG0 = 0x35;
static constexpr uint8_t REG_CNT_CLK_CFG1 = 0x36;
static constexpr uint8_t REG_CNT_CLK_CFG2 = 0x37;
static constexpr uint8_t REG_CNT_CLK_CFG3 = 0x38;
static constexpr uint8_t REG_CNT_CLK_CFG4 = 0x39;
static constexpr uint8_t REG_VREF_MICBIAS_CFG = 0x4D;
static constexpr uint8_t REG_ADC_CH1_CFG0 = 0x50;
static constexpr uint8_t REG_ADC_CH2_CFG0 = 0x55;
static constexpr uint8_t REG_CH_EN = 0x76;
static constexpr uint8_t REG_PWR_CFG = 0x78;

bool TAA5212::write_register_(uint8_t address, uint8_t value) {
  const i2c::ErrorCode error = this->write_register(address, &value, 1);
  if (error != i2c::ERROR_OK) {
    ESP_LOGE(TAG, "I2C write 0x%02X=0x%02X failed: %d", address, value, error);
    return false;
  }
  return true;
}

void TAA5212::setup() {
  if (this->bias_switch_pin_ == nullptr) {
    this->mark_failed();
    ESP_LOGE(TAG, "bias_switch_pin is required");
    return;
  }

  // Safe reset state: the connector receives no plug-in power.
  this->bias_switch_pin_->setup();
  this->bias_switch_pin_->pin_mode(gpio::FLAG_OUTPUT);
  this->bias_switch_pin_->digital_write(false);

  if (!this->configure_()) {
    this->mark_failed();
    return;
  }

  if (!this->set_input_mode(this->default_microphone_mode_)) {
    this->mark_failed();
  }
}

bool TAA5212::configure_() {
  ESP_LOGI(TAG, "Configuring TAA5212: 48 kHz stereo I2S controller, 24.576 MHz GPI1 CCLK");

  struct RegisterValue {
    uint8_t address;
    uint8_t value;
  };

  // Sequence follows the datasheet's two-channel AC-coupled differential
  // example, extended for a fixed external controller clock from GPI1.
  static constexpr RegisterValue PRE_RESET[] = {
      {REG_PAGE, 0x00},
      {REG_SW_RESET, 0x01},
  };
  for (const auto &entry : PRE_RESET) {
    if (!this->write_register_(entry.address, entry.value)) {
      return false;
    }
  }

  delay(10);

  static constexpr RegisterValue CONFIG[] = {
      // Page 0; exit sleep with DREG and VREF enabled.
      {REG_PAGE, 0x00},
      {REG_DEV_MISC_CFG, 0x09},
      // 4.7 uF AC-coupling capacitors: request the longest input quick charge.
      {REG_MISC_CFG1, 0xD5},

      // X1 -> U2.GPI1; fixed CCLK mode.
      {REG_GPI_CFG, 0x02},
      {REG_INTF_CFG0, 0x60},
      // Fixed CCLK as the source for controller mode.
      {REG_CLK_CFG2, 0x08},
      // CCLK/FS = 24.576 MHz / 48 kHz = 512.
      {REG_CNT_CLK_CFG0, 0x02},
      {REG_CNT_CLK_CFG1, 0x00},
      // CCLK 24.576 MHz, PASI controller, 48-kHz family.
      {REG_CNT_CLK_CFG2, 0xF0},
      // Generate FSYNC from internal BCLK, with BCLK/FS = 64.
      {REG_CNT_CLK_CFG3, 0x80},
      {REG_CNT_CLK_CFG4, 0x40},
      // PASI sample rate = 48 kHz, automatic divider configuration.
      {REG_CLK_CFG0, 0x50},

      // Stereo I2S, 32-bit slots.
      {REG_PASI_CFG0, 0x70},
      // Controller mode: internal BCLK and FSYNC drive the output stream.
      {REG_PASI_TX_CFG0, 0x06},
      // Enable output channels 1 and 2.
      {REG_PASI_TX_CFG2, 0x03},

      // 2.75 V VREF; start with MICBIAS power off.
      {REG_VREF_MICBIAS_CFG, 0x00},
      // Pseudo-differential wiring: differential mode, 5 kOhm, normal audio bandwidth.
      {REG_ADC_CH1_CFG0, 0x00},
      {REG_ADC_CH2_CFG0, 0x00},
      // Enable ADC channels 1 and 2.
      {REG_CH_EN, 0xC0},
      // ADC on, MICBIAS off.
      {REG_PWR_CFG, 0x80},
  };

  for (const auto &entry : CONFIG) {
    if (!this->write_register_(entry.address, entry.value)) {
      return false;
    }
  }

  this->microphone_mode_ = false;
  ESP_LOGI(TAG, "TAA5212 configured in safe line-input state");
  return true;
}

bool TAA5212::set_input_mode(bool microphone_mode) {
  if (this->microphone_mode_ == microphone_mode) {
    // Reassert the hardware state in case the GPIO state was externally
    // disturbed, then keep both domains synchronized.
    this->bias_switch_pin_->digital_write(microphone_mode);
    return true;
  }

  if (microphone_mode) {
    ESP_LOGI(TAG, "Selecting microphone mode: MICBIAS=2.75 V, TMUX on");
    // Internal bias is energized while the external switch is still open.
    if (!this->write_register_(REG_PWR_CFG, 0xA0)) {
      this->bias_switch_pin_->digital_write(false);
      this->write_register_(REG_PWR_CFG, 0x80);
      return false;
    }
    this->bias_switch_pin_->digital_write(true);
  } else {
    ESP_LOGI(TAG, "Selecting line mode: TMUX off, MICBIAS off");
    // Disconnect the connector before turning off the internal bias source.
    this->bias_switch_pin_->digital_write(false);
    if (!this->write_register_(REG_PWR_CFG, 0x80)) {
      // The switch is already safe; retry the internal power-down once.
      this->write_register_(REG_PWR_CFG, 0x80);
      return false;
    }
  }

  this->microphone_mode_ = microphone_mode;
  return true;
}

void TAA5212::dump_config() {
  ESP_LOGCONFIG(TAG, "TAA5212:");
  LOG_I2C_DEVICE(this);
  ESP_LOGCONFIG(TAG, "  Mode: %s", this->microphone_mode_ ? "microphone" : "line");
  LOG_PIN("  MICBIAS control pin: ", this->bias_switch_pin_);
}

}  // namespace esphome::taa5212
