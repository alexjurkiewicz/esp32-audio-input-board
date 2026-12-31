# ESP32 Audio Input Board

An open-hardware ESP32 audio input board. Stream 3.5mm/USB audio input over Wi-Fi.

![ESP32 Audio Input Board 3D render](render.png)

Features:
- 3.5mm stereo input
- USB-C powered
- Up to 96kHz 24-bit audio capture
- Wi-Fi streaming via RTSP or [SendSpin](https://www.sendspin-audio.com/)

Use cases:
- Stream microphone audio to [BirdNET-Go](https://github.com/tphakala/birdnet-go)
- Stream hi-fi audio from your line-in equipment to networked speakers via [Home Assistant/Music Assistant](https://www.music-assistant.io/player-support/sendspin/#audio-inputs).

## Design goals

- Small and compact form factor
- Reliable, works in hot & cold climates
- Excellent audio quality, the only limiting factor is your input device
- Support 3.5 mm stereo input (line-level and microphone)
- USB-C powered

Non-goals:
- Audio output -- this board is for audio _input_ only. For ESP32-based audio output, consider:
  - Amplified: [Sonocotta](https://sonocotta.com/)
  - Unamplified: [Home Assistant AUX-2](https://www.home-assistant.io/connect/aux-2/), or [Apollo CAST-1](https://apolloautomation.com/products/cast-1-audio-casting-device)
- XLR phantom power -- this board supplies up to 3.3V plug-in power for microphones. If you want to use a 48V XLR mic you need a separate phantom power supply.

## Hardware

This is a **36.8 × 40 mm**, four-layer KiCAD 10 PCB.

Fabrication note: the four 0.30 mm vias in U2's TAA5212 exposed pad require a resin-plugged, component-side planarized/capped via-in-pad construction for PCBA. Ordinary solder-mask tenting is not an acceptable substitute because those vias sit beneath open stencil apertures.

Component highlights:

- **MCU:** ESP32-S3-WROOM-1-N4R2 with 4 MB flash and 2 MB PSRAM
- **Dedicated Audio 3.3 V rail:** [TPS7A2033](https://www.ti.com/product/TPS7A20), a low-noise analog LDO
- **Audio ADC:** [Texas Instruments TAA5212](https://www.ti.com/product/TAA5212)
  - stereo ADC with 119 dB differential dynamic range
  - programmable gain
  - switchable microphone bias up to 3.3 V

### Analog and interference-sensitive design choices

- **Separate analog and digital 3.3 V rails.** Two separate LDOs supply analog and digital components respectively. This helps to minimise noise from eg, the ESP32 affecting our audio-sensitive analog circuitry.
  - NO split ground plane.
  - Low-noise analog LDO. The TPS7A20 is designed for analog circuitry. It has very low output noise (PSRR).
- **Noise filtering across analog circuitry.**
  - Ferrite bead + RC filter on 5 V USB supply
  - RC filter on TRS input
- **Short, local audio paths.** TRS jack -> ADC traces are kept as short as possible to minimise noise pickup and signal degradation.
- **Soft-termination capacitors.** We use soft-termination 0805 X7R capacitors throughout the analog circuitry.
- **Digital buses avoid sensitive analog loops.** I²C and I²S are routed away from the analog circuitry.

### Cost

Prices in USD based on JLCPCB PCBA quotes.

* 5x: $230 ($45ea)
* 20x: $500 ($25ea)

## Project Status

Rev C hardware includes the post-filter RC topology, compact 0201 RF shunts, updated ground returns, assembly-oriented footprint fixes, consolidated BOM selections, and explicit TAA-as-I²S-master net naming.

| Component | Status |
| --- | --- |
| PCB design | ✅ Rev C in repo |
| Firmware | 🚧 Bring-up/validation outside the current hardware repo |
| Case design | ❌ Not started |
| Electrical/audio testing | ⏳ Pending assembled boards |

Hardware testing next step:

- Assemble Rev C boards
- Validate audio quality
- Validate thermal performance

## License and provenance

BSD 3-clause. Exceptions:
- `third_party/`
- `hardware/pcb/JLCImport`
