#pragma once

#include "esphome/components/microphone/microphone.h"
#include "esphome/core/component.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include <lwip/sockets.h>

namespace esphome::rtsp_audio {

class RTSPAudio : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;

  void set_microphone(microphone::Microphone *microphone) { this->microphone_ = microphone; }
  void set_port(uint16_t port) { this->port_ = port; }
  void set_session_name(const std::string &name) { this->session_name_ = name; }
  void set_packet_samples(uint16_t samples) { this->packet_samples_ = samples; }

  void start();
  void stop();
  bool is_running() const { return this->requested_.load(); }

 protected:
  static void control_task(void *parameter);
  void control_loop_();
  void handle_control_connection_(int client_socket, const sockaddr_in &peer);
  void close_control_();
  void on_audio_(const microphone::AudioCapture &capture);
  void send_rtp_packet_();
  void reset_rtp_();
  std::string sdp_() const;
  static bool starts_with_(const std::string &value, const char *prefix);
  static std::string request_uri_(const std::string &request_line);
  static uint16_t header_port_(const std::string &headers, const char *field);

  microphone::Microphone *microphone_{nullptr};
  uint16_t port_{8554};
  std::string session_name_{"ESP32 Audio"};
  uint16_t packet_samples_{240};

  TaskHandle_t control_task_handle_{nullptr};
  int listen_socket_{-1};
  int control_socket_{-1};
  int rtp_socket_{-1};

  std::atomic<bool> requested_{false};
  std::atomic<bool> ready_{false};
  bool playing_{false};

  sockaddr_in peer_{};
  sockaddr_in rtp_peer_{};
  uint16_t rtp_sequence_{0};
  uint32_t rtp_timestamp_{0};
  uint32_t rtp_ssrc_{0x51535450};

  std::vector<uint8_t> pcm16_buffer_;
  std::vector<uint8_t> rtp_packet_;
};

}  // namespace esphome::rtsp_audio
