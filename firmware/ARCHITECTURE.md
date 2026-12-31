# Firmware architecture and v1 scope

## Requirements archaeology

The earlier firmware discussion was for a different USB-audio project, so its implementation choices are reference material rather than binding requirements. It did establish useful product behavior: an AP-based standalone appliance, a small web UI, no unnecessary DSP, a simple stream start/stop control, and separation of capture from network transport.

The current board adds the hard requirements: TAA5212 clock-controller mode, external 24.576 MHz clocking, safe MICBIAS/TMUX mode control, 48 kHz capture, and an RTSP endpoint.

## Framework decision

Use ESPHome 2026.12.x with `esp-idf` and local external components.

Reasons:

1. ESPHome already provides I²S receive, Wi-Fi, captive portal, web UI, NVS persistence, OTA, logger and GPIO/I²C building blocks.
2. The custom requirements fit in two focused C++ components rather than hundreds of YAML lambdas.
3. The web UI and AP provisioning configuration stays small and declarative.
4. Existing ESPHome 2026.12 source builds with GNU C++20; at least C++17 is available. The firmware is written using C++17-compatible language features and is validated by the actual C++20 build.
5. Keeping the RTSP implementation local avoids making the BSD hardware repository depend on a GPL RTSP component.

Use ESP-IDF directly later only if bring-up shows that ESPHome's I²S microphone callback, task scheduling, or web/runtime overhead materially prevents reliable streaming.

## Runtime model

### Tasks

- ESPHome I²S microphone task: captures 48 kHz stereo I²S and publishes audio callbacks.
- RTSP control task: accepts one RTSP TCP client, parses control requests and manages RTP state.
- ESPHome main loop: controls TAA mode, UI entities and component lifecycle.
- ESPHome Wi-Fi/web tasks: networking, captive portal and web UI.

Audio encoding and UDP transmission happen in the microphone callback. The callback only converts 32-bit I²S samples to RTP/L16, buffers five-millisecond packets and performs non-blocking UDP sends. There is no codec or resampling task in v1.

### Audio path

```text
TAA5212 I²S controller
  24-bit samples in 32-bit slots, 48 kHz stereo
        │
        ▼
ESPHome I2S Audio Microphone (secondary role)
        │ AudioCapture callback
        ▼
16-bit big-endian stereo conversion
        │
        ▼
5 ms RTP/L16 packets
        │
        ▼
Single RTSP client / UDP RTP
```

L16 is chosen because RTSP clients broadly support it, implementation is small, and the board is not expected to serve many clients over constrained bandwidth. Moving to Opus is a later optimization.

## Input mode state machine

Only one UI state exists: `Line` or `Microphone`.

### Boot / line mode

- GPIO13 low: TMUX disconnected from MICBIAS.
- TAA `PWR_CFG.MICBIAS_PDZ = 0`.
- Differential/pseudo-differential ADC path remains active.

### Enter microphone mode

1. Program TAA MICBIAS/VREF configuration to 2.75 V.
2. Power MICBIAS on while the TMUX remains disconnected.
3. Drive GPIO13 high to connect MICBIAS to the jack feeds.
4. Mark mode active only after both operations succeed.

### Enter line mode

1. Drive GPIO13 low to disconnect MICBIAS from the jack.
2. Power TAA MICBIAS down.
3. On a failure, leave GPIO13 low and retry MICBIAS shutdown.

No external API exposes the TMUX or TAA MICBIAS independently.

## TAA5212 initialization

- 24.576 MHz external clock enters GPI1.
- `CLK_SRC_SEL = fixed cclk`.
- CCLK/FS ratio = 512 for 48 kHz.
- TAA controls BCLK and FSYNC.
- BCLK/FS ratio = 64 for stereo 32-bit I²S.
- I²S word/slot width = 32 bits.
- ADC1/ADC2 enabled.
- Pseudo-differential line input uses INxP as signal and INxM AC-grounded.
- MICBIAS uses 2.75 V regulated output in microphone mode.

## RTSP v1

- One client.
- TCP RTSP control on port 8554.
- UDP RTP/L16, 48 kHz stereo, dynamic payload 96.
- 5 ms packets to stay below a normal Ethernet/Wi-Fi MTU at uncompressed stereo L16.
- No RTSP-over-TCP initially.
- No authentication initially; intended for a trusted LAN. Authentication remains a possible later configuration option.
- Slow clients lose packets; ADC capture does not wait for them.
- RTSP is stopped on Wi-Fi disconnect and can be restarted from the web UI.

## Wi-Fi and web UI

- No station credentials embedded in the image.
- ESPHome fallback AP + captive portal is the initial provisioning path.
- A web server exposes:
  - Input Mode: Line / Microphone
  - RTSP Stream: on / off
  - station IP address
  - RTSP URL
- The RTSP switch refuses to start without a station Wi-Fi connection, so the setup AP never becomes an audio endpoint.

## v1 non-goals

- Opus/AAC/FLAC
- RTSP-over-TCP interleaving
- Multiple simultaneous clients
- Home Assistant/MQTT control
- OTA release server and browser update manifest
- Gain/EQ/AGC/DSP controls
- Runtime sample-rate conversion
- Authentication beyond trusted-LAN operation
- Core-frequency reduction policy before thermal/audio profiling

## Bring-up risks

- Confirm the TAA register sequence and I²S framing on real hardware.
- Verify 24-bit samples are left-aligned in the ESP32's 32-bit receive words.
- Verify RTSP clients accept audio-only SDP and UDP RTP on the chosen port behavior.
- Measure packet loss and Wi-Fi behavior with 48 kHz stereo L16.
- Add RTSP Basic authentication only after the transport is stable.
- If L16 bandwidth is too aggressive, first reduce client count or add optional 16 kHz/G.711; do not add complexity to the initial TAA path.
