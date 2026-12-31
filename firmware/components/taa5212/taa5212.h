#pragma once

#include "esphome/components/i2c/i2c.h"
#include "esphome/core/component.h"
#include "esphome/core/gpio.h"

namespace esphome::taa5212 {

class TAA5212 : public Component, public i2c::I2CDevice {
 public:
  void set_bias_switch_pin(GPIOPin *pin) { this->bias_switch_pin_ = pin; }
  void set_default_microphone_mode(bool enabled) { this->default_microphone_mode_ = enabled; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::BUS - 10.0f; }

  // This is the single public mode transition API. It always controls both
  // the external TMUX and TAA5212 MICBIAS together.
  bool set_input_mode(bool microphone_mode);
  bool microphone_mode() const { return this->microphone_mode_; }

 protected:
  bool configure_();
  bool write_register_(uint8_t address, uint8_t value);

  GPIOPin *bias_switch_pin_{nullptr};
  bool default_microphone_mode_{false};
  bool microphone_mode_{false};
};

}  // namespace esphome::taa5212
