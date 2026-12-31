# ESP32 Audio Input Board Firmware

Initial firmware for Rev B. It uses ESPHome 2026.12.x with the ESP-IDF framework.

The YAML is intentionally thin. Board-specific behavior lives in two local external components:

- `taa5212`: configures the ADC, external 24.576 MHz clock, 48 kHz stereo I²S controller mode, and the mutually exclusive Mic/Line input mode.
- `rtsp_audio`: exposes the ESPHome I²S microphone stream as an RTP/L16 RTSP source.

## Hardware mapping

- I²C SDA: GPIO16
- I²C SCL: GPIO17
- I²S DOUT/ESP32 DIN: GPIO9
- I²S LRCK: GPIO10
- I²S BCLK: GPIO11
- TAA/TMUX MICBIAS enable: GPIO13
- TAA5212 I²C address: 0x50

## v1 behavior

- Safe reset default: line mode, MICBIAS/TMUX off.
- Microphone mode enables TAA MICBIAS at 2.75 V and the TMUX together.
- Line mode disables the TMUX first, then TAA MICBIAS.
- No UI path exposes MICBIAS and TMUX independently.
- Wi-Fi AP + captive portal is available until provisioning is complete.
- RTSP starts only through the web UI and is stopped on Wi-Fi disconnect.
- Audio format: 48 kHz stereo, 24-bit source captured in 32-bit I²S slots, converted to stereo L16 for RTSP compatibility.

## Build

```bash
mkdir -p firmware/.esphome-cache
docker run --rm \
  -v "$PWD/firmware:/config" \
  -v "$PWD/firmware/.esphome-cache:/cache" \
  -e PLATFORMIO_BUILD_CACHE_DIR=/cache/.pio-cache \
  esphome/esphome:latest \
  compile /config/esp32-audio-input-board.yaml
```

## RTSP URL

```text
rtsp://<device-name>.local:8554/
```

or:

```text
rtsp://<device-ip>:8554/
```

The v1 server is one-client, UDP/RTP, audio-only RTSP. This keeps the transport implementation small and predictable. Slow or intermittent clients drop packets rather than stalling ADC capture.

## Bring-up order

1. Connect only to power and confirm the AP appears.
2. Provision Wi-Fi and confirm the web UI loads on the station network.
3. Start line mode and confirm the TAA controls report ready.
4. Start RTSP and validate 48 kHz stereo I²S with a known source.
5. Switch to microphone mode and confirm GPIO13 and TAA MICBIAS change together.
6. Measure startup, mode-switch settling, noise floor, THD+N, clipping and Wi‑Fi packet stability.
