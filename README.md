# ESP32 Audio Input Board

An open-hardware ESP32 audio input board. Stream 3.5mm/USB audio input over Wi-Fi using RTSP or [SendSpin](https://www.sendspin-audio.com/).

![ESP32 Audio Input Board 3D render](render.png)

Features:
- 3.5mm stereo input (with line-level support)
- USB-C powered
- 96kHz 24-bit audio capture
- Wi-Fi streaming via RTSP or SendSpin

Use cases:
- Stream microphone audio to [BirdNET-Go](https://github.com/tphakala/birdnet-go) or [BirdNET-Pi](https://birdnet.cornell.edu/birdnet-pi/).
- Stream hi-fi audio (CD, Vinyl, etc) to networked speakers via [Home Assistant/Music Assistant](https://www.music-assistant.io/player-support/sendspin/#audio-inputs).

## Design goals

- Small, simple, reliable board
- Excellent audio quality -- the only limiting factor is your microphone / input
- Support 3.5 mm stereo input with optional plug-in power
- USB-C powered

Non-goals:
- Audio output -- this board is for audio _input_ only. Check out the excellent [Sonocotta](https://sonocotta.com/) project for open source ESP32-based amplifiers.
- XLR phantom power -- this board optionally supplies 2.75V plug-in power. If you want to use an XLR mic you need a separate phantom power supply.

## Hardware

PCB built in KiCAD 10.

Component highlights:

- **MCU:** ESP32-S3. 8 MB flash and 2 MB PSRAM, or better
- **Analog 3.3 V rail:** [TPS7A2033](https://www.ti.com/product/TPS7A20). Designed specifically for low-noise analog circuitry
- **Audio ADC:** [Texas Instruments TAA5212](https://www.ti.com/product/TAA5212)
  - High-quality stereo ADC, 119dB dynamic range
  - Configurable gain
  - Switchable microphone bias

### Costs

(All prices in USD, as of Dec 2026)

Total component cost is USD$20 from LCSC. Most expensive components are the TAA5212 (ADC) @ $8.70 and the ESP32-S3 at $4.70.

Indicative JLCPCB fabrication + assembly costs, including setup, stencil and Extended-part loading fees:

- 1x: $100/ea
- 5x: $30–45/ea
- 50x: $18–25/ea

Prices exclude shipping, tax and hand assembly; confirm the current PCBA quote before ordering.

## Project Status

This is an early prototype still under test.

| Component | Status |
| --- | --- |
| PCB design | ⏳ Rev A in repo |
| Firmware code | ❌ Not started |
| Case design | ❌ Not started |

Hardware testing next step:

- Assemble Rev A board
- Test audio performance
- Test thermal performance
- Move onto firmware

## License and provenance

BSD 3-clause. Exceptions:
- `third_party/`
- `hardware/pcb/JLCImport`
