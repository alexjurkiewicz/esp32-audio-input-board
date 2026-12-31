#include "rtsp_audio.h"

#include "esphome/core/log.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/time.h>

namespace esphome::rtsp_audio {

static const char *const TAG = "rtsp_audio";
static constexpr size_t RTP_HEADER_SIZE = 12;
static constexpr uint32_t RTP_PAYLOAD_TYPE_L16 = 96;
static constexpr uint32_t RTP_CLOCK_HZ = 48000;
static constexpr uint16_t RTP_SAMPLE_BYTES = 4;  // stereo L16

void RTSPAudio::setup() {
  if (this->microphone_ == nullptr) {
    this->mark_failed();
    ESP_LOGE(TAG, "A microphone must be configured");
    return;
  }

  this->microphone_->add_data_callback([this](const microphone::AudioCapture &capture) {
    this->on_audio_(capture);
  });
}

void RTSPAudio::dump_config() {
  ESP_LOGCONFIG(TAG, "RTSP Audio:");
  ESP_LOGCONFIG(TAG, "  Port: %u", this->port_);
  ESP_LOGCONFIG(TAG, "  Packet samples: %u", this->packet_samples_);
  ESP_LOGCONFIG(TAG, "  Session: %s", this->session_name_.c_str());
}

void RTSPAudio::loop() {
  if (!this->requested_.load() && this->microphone_->is_running()) {
    this->microphone_->stop();
  }
}

void RTSPAudio::start() {
  if (this->requested_.exchange(true)) {
    return;
  }

  this->microphone_->start();
  this->ready_.store(false);
  const BaseType_t result = xTaskCreatePinnedToCore(control_task, "rtsp_control", 6144, this, 5,
                                                     &this->control_task_handle_, 0);
  if (result != pdPASS) {
    ESP_LOGE(TAG, "Failed to create RTSP control task");
    this->requested_.store(false);
    this->microphone_->stop();
  }
}

void RTSPAudio::stop() {
  if (!this->requested_.exchange(false)) {
    return;
  }

  this->ready_.store(false);
  this->playing_ = false;
  if (this->control_socket_ >= 0) {
    shutdown(this->control_socket_, SHUT_RDWR);
    close(this->control_socket_);
    this->control_socket_ = -1;
  }
  if (this->listen_socket_ >= 0) {
    shutdown(this->listen_socket_, SHUT_RDWR);
    close(this->listen_socket_);
    this->listen_socket_ = -1;
  }
  if (this->rtp_socket_ >= 0) {
    close(this->rtp_socket_);
    this->rtp_socket_ = -1;
  }
  this->microphone_->stop();
  this->pcm16_buffer_.clear();
}

void RTSPAudio::control_task(void *parameter) {
  static_cast<RTSPAudio *>(parameter)->control_loop_();
  vTaskDelete(nullptr);
}

void RTSPAudio::control_loop_() {
  this->listen_socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (this->listen_socket_ < 0) {
    ESP_LOGE(TAG, "socket() failed: %d", errno);
    this->requested_.store(false);
    return;
  }

  int reuse = 1;
  setsockopt(this->listen_socket_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(this->port_);

  if (bind(this->listen_socket_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0 ||
      listen(this->listen_socket_, 2) < 0) {
    ESP_LOGE(TAG, "RTSP bind/listen failed on %u: %d", this->port_, errno);
    close(this->listen_socket_);
    this->listen_socket_ = -1;
    this->requested_.store(false);
    return;
  }

  this->ready_.store(true);
  ESP_LOGI(TAG, "RTSP listening on port %u", this->port_);

  while (this->requested_.load()) {
    sockaddr_in peer{};
    socklen_t peer_length = sizeof(peer);
    const int client = accept(this->listen_socket_, reinterpret_cast<sockaddr *>(&peer), &peer_length);
    if (client < 0) {
      if (this->requested_.load()) {
        ESP_LOGW(TAG, "RTSP accept failed: %d", errno);
        delay(10);
      }
      continue;
    }

    if (this->control_socket_ >= 0) {
      static constexpr char BUSY[] =
          "RTSP/1.0 503 Service Unavailable\r\nCSeq: 0\r\nConnection: close\r\n\r\n";
      send(client, BUSY, sizeof(BUSY) - 1, 0);
      close(client);
      continue;
    }

    this->control_socket_ = client;
    this->peer_ = peer;
    this->handle_control_connection_(client, peer);
    if (this->control_socket_ == client) {
      close(client);
      this->control_socket_ = -1;
    }
    this->playing_ = false;
    if (this->rtp_socket_ >= 0) {
      close(this->rtp_socket_);
      this->rtp_socket_ = -1;
    }
    this->reset_rtp_();
  }

  this->ready_.store(false);
  this->control_task_handle_ = nullptr;
}

static std::string read_line(int socket, bool &end_of_request) {
  std::string result;
  result.reserve(256);
  char character = 0;
  while (result.size() < 2048) {
    const ssize_t count = recv(socket, &character, 1, 0);
    if (count <= 0) {
      end_of_request = true;
      break;
    }
    result.push_back(character);
    if (result.size() >= 2 && result.compare(result.size() - 2, 2, "\r\n") == 0) {
      result.resize(result.size() - 2);
      return result;
    }
  }
  return result;
}

void RTSPAudio::handle_control_connection_(int client_socket, const sockaddr_in &peer) {
  int nodelay = 1;
  setsockopt(client_socket, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
  timeval timeout{.tv_sec = 30, .tv_usec = 0};
  setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

  while (this->requested_.load()) {
    bool end = false;
    const std::string request_line = read_line(client_socket, end);
    if (end || request_line.empty()) {
      return;
    }

    std::string headers;
    while (true) {
      const std::string line = read_line(client_socket, end);
      if (end || line.empty()) {
        break;
      }
      headers += line;
      headers += "\r\n";
    }

    const std::string cseq = [this, &headers]() {
      const std::size_t pos = headers.find("CSeq:");
      if (pos == std::string::npos) {
        return std::string("0");
      }
      std::string value = headers.substr(pos + 5);
      value = value.substr(0, value.find("\r\n"));
      value.erase(0, value.find_first_not_of(" \t"));
      return value;
    }();

    std::string body;
    std::string status = "RTSP/1.0 200 OK\r\n";
    std::string extra;

    if (starts_with_(request_line, "OPTIONS ")) {
      extra = "Public: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN\r\n";
    } else if (starts_with_(request_line, "DESCRIBE ")) {
      body = this->sdp_();
      extra = "Content-Base: rtsp://" + std::string(inet_ntoa(peer.sin_addr)) + ":" +
              std::to_string(this->port_) + "/\r\nContent-Type: application/sdp\r\nContent-Length: " +
              std::to_string(body.size()) + "\r\n";
    } else if (starts_with_(request_line, "SETUP ")) {
      const uint16_t client_rtp_port = header_port_(headers, "client_port=");
      if (client_rtp_port == 0) {
        status = "RTSP/1.0 400 Bad Request\r\n";
      } else {
        if (this->rtp_socket_ < 0) {
          this->rtp_socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
          fcntl(this->rtp_socket_, F_SETFL, O_NONBLOCK);
        }
        this->rtp_peer_ = peer;
        this->rtp_peer_.sin_port = htons(client_rtp_port);
        extra = "Transport: RTP/AVP;unicast;client_port=" + std::to_string(client_rtp_port) + "-" +
                std::to_string(client_rtp_port + 1) + ";server_port=5004-5005;ssrc=" +
                "51535450\r\nSession: 51535450;timeout=30\r\n";
        this->reset_rtp_();
      }
    } else if (starts_with_(request_line, "PLAY ")) {
      if (this->rtp_socket_ < 0) {
        status = "RTSP/1.0 455 Method Not Valid in This State\r\n";
      } else {
        this->playing_ = true;
        extra = "Session: 51535450\r\nRange: npt=0.000-\r\nRTP-Info: url=rtsp://" +
                std::string(inet_ntoa(peer.sin_addr)) + ":" + std::to_string(this->port_) +
                "/track1;seq=" + std::to_string(this->rtp_sequence_) + ";rtptime=" +
                std::to_string(this->rtp_timestamp_) + "\r\n";
      }
    } else if (starts_with_(request_line, "TEARDOWN ")) {
      extra = "Session: 51535450\r\nConnection: close\r\n";
      const std::string response = status + "CSeq: " + cseq + "\r\n" + extra + "\r\n";
      send(client_socket, response.data(), response.size(), 0);
      return;
    } else {
      status = "RTSP/1.0 405 Method Not Allowed\r\n";
    }

    const std::string response = status + "CSeq: " + cseq + "\r\n" + extra + "\r\n" + body;
    if (send(client_socket, response.data(), response.size(), MSG_DONTWAIT) < 0) {
      return;
    }
  }
}

void RTSPAudio::on_audio_(const microphone::AudioCapture &capture) {
  if (!this->playing_ || this->rtp_socket_ < 0 || capture.data.empty()) {
    return;
  }

  const uint16_t channels = capture.stream_info.get_channels();
  const uint8_t bits = capture.stream_info.get_bits_per_sample();
  if (channels != 2 || bits != 32) {
    ESP_LOGW(TAG, "Unexpected microphone stream: %u-bit, %u channels", bits, channels);
    return;
  }

  const size_t sample_frames = capture.data.size() / 8;
  const auto *input = reinterpret_cast<const int32_t *>(capture.data.data());
  for (size_t frame = 0; frame < sample_frames; frame++) {
    // TAA5212 24-bit data is left-aligned in the 32-bit I2S slot. The upper
    // 16 bits become big-endian RTP/L16 samples.
    const int16_t left = static_cast<int16_t>(input[frame * 2] >> 16);
    const int16_t right = static_cast<int16_t>(input[frame * 2 + 1] >> 16);
    const uint16_t left_be = htons(static_cast<uint16_t>(left));
    const uint16_t right_be = htons(static_cast<uint16_t>(right));
    const auto *left_bytes = reinterpret_cast<const uint8_t *>(&left_be);
    const auto *right_bytes = reinterpret_cast<const uint8_t *>(&right_be);
    this->pcm16_buffer_.insert(this->pcm16_buffer_.end(), left_bytes, left_bytes + 2);
    this->pcm16_buffer_.insert(this->pcm16_buffer_.end(), right_bytes, right_bytes + 2);

    if (this->pcm16_buffer_.size() >= this->packet_samples_ * RTP_SAMPLE_BYTES) {
      this->send_rtp_packet_();
    }
  }
}

void RTSPAudio::send_rtp_packet_() {
  const size_t payload_bytes = this->packet_samples_ * RTP_SAMPLE_BYTES;
  if (this->pcm16_buffer_.size() < payload_bytes) {
    return;
  }

  this->rtp_packet_.resize(RTP_HEADER_SIZE + payload_bytes);
  auto *packet = this->rtp_packet_.data();
  packet[0] = 0x80;
  packet[1] = RTP_PAYLOAD_TYPE_L16;
  const uint16_t sequence = htons(this->rtp_sequence_++);
  const uint32_t timestamp = htonl(this->rtp_timestamp_);
  const uint32_t ssrc = htonl(this->rtp_ssrc_);
  std::memcpy(packet + 2, &sequence, 2);
  std::memcpy(packet + 4, &timestamp, 4);
  std::memcpy(packet + 8, &ssrc, 4);
  std::memcpy(packet + RTP_HEADER_SIZE, this->pcm16_buffer_.data(), payload_bytes);

  sendto(this->rtp_socket_, packet, this->rtp_packet_.size(), 0,
         reinterpret_cast<const sockaddr *>(&this->rtp_peer_), sizeof(this->rtp_peer_));
  this->rtp_timestamp_ += this->packet_samples_;
  this->pcm16_buffer_.erase(this->pcm16_buffer_.begin(), this->pcm16_buffer_.begin() + payload_bytes);
}

void RTSPAudio::reset_rtp_() {
  this->rtp_sequence_ = 0;
  this->rtp_timestamp_ = 0;
  this->pcm16_buffer_.clear();
  this->rtp_packet_.clear();
}

std::string RTSPAudio::sdp_() const {
  return "v=0\r\n"
         "o=- 0 0 IN IP4 0.0.0.0\r\n"
         "s=" +
         this->session_name_ +
         "\r\n"
         "c=IN IP4 0.0.0.0\r\n"
         "t=0 0\r\n"
         "a=control:*\r\n"
         "m=audio 0 RTP/AVP 96\r\n"
         "a=rtpmap:96 L16/48000/2\r\n"
         "a=control:track1\r\n";
}

bool RTSPAudio::starts_with_(const std::string &value, const char *prefix) {
  return value.rfind(prefix, 0) == 0;
}

std::string RTSPAudio::request_uri_(const std::string &request_line) {
  const std::size_t first = request_line.find(' ');
  const std::size_t second = request_line.find(' ', first + 1);
  if (first == std::string::npos || second == std::string::npos) {
    return {};
  }
  return request_line.substr(first + 1, second - first - 1);
}

uint16_t RTSPAudio::header_port_(const std::string &headers, const char *field) {
  const std::size_t position = headers.find(field);
  if (position == std::string::npos) {
    return 0;
  }
  return static_cast<uint16_t>(std::strtoul(headers.c_str() + position + std::strlen(field), nullptr, 10));
}

}  // namespace esphome::rtsp_audio
