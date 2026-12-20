# DipStick for LiteVNA 64

[![License: MITNC-1.0](https://img.shields.io/badge/License-MITNC--1.0-red.svg)](LICENSE)

![DipStick Antenna Check](docs/screenshot.png)

A native Omarchy Qt Quick / C++ antenna analyzer companion app for the **Zeenko LiteVNA 64** (model `ZN-406`), inspired by [HamRadioDude's NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick).

Keep your LiteVNA 64 on stock firmware with zero flashing risk while getting the full DipStick handheld workflow across the entire **50 kHz – 6.3 GHz** LiteVNA 64 range over USB (`/dev/ttyACM0`).

## Features

- **Antenna Check:** 28 amateur, ISM, and utility bands (160m through 23cm, LoRa 433/868/915, CB, Airband, MURS, Marine, GMRS, ADS-B, plus 2.4 GHz and 5.8 GHz ISM/FPV) with ITU Region 1/2/3 limits, operating mode targets (`BAND`, `CW`, `DIGITAL`, `SSB`, `AM`, `FM`), big SWR readout, 5-square rating, parabolic dip interpolation, 2:1 bandwidth, `50 Ω` / `75 Ω` re-referencing, and `SHORTEN` / `LENGTHEN` / `ON TARGET` trim hints.
- **Live Tune Mode:** Continuous single-frequency SWR meter with color-graded gauge, step-size cycling, and direct frequency entry.
- **Interactive SWR & Smith Charts:** Synchronized custom `QQuickPaintedItem` SWR curve (with shaded band limits and dip callout) and vector Smith chart (constant-R/X circles, 2:1 SWR match circle, click/drag marker).
- **Multi-Band Scan:** Sweeps HF, VHF/UHF, or all bands in one pass; click any band row to jump straight into Antenna Check.
- **Cable Check & Coax Test:** Measure coax length (m/ft), far-end state (`OPEN`/`SHORT`/`LOADED`), multi-band feedline loss (9 coax presets + custom VF), and unknown cable characteristic impedance ($Z_0$) and velocity factor via two-step `OPEN` + `SHORT` sweeps.
- **Guided 1-Port SOL Calibration:** Step-by-step `OPEN` → `SHORT` → `50 Ω LOAD` calibration wizard with standard sanity checks, 3-term host-side error correction ($e_{00}, e_{11}, e_{10}e_{01}$), and atomic per-range persistence (`~/.local/share/dipstick/calibrations.json`).
- **Built-in Simulator (`T`):** Full offline demo mode when no VNA is connected.
- **Omarchy Native:** Follows your Omarchy theme (dark and light), Hyprland rounding, and language (`en`, `da`) live.

## Keyboard Shortcuts

| Key | Action |
|---|---|
| `Space` | Sweep / Start-Stop Tune / Capture step |
| `1` – `6` | Switch workspace mode (Antenna Check, Tune, Charts, Multi-Band, Cable & Coax, Calibrate) |
| `[` / `]` | Previous / next band |
| `B` | Open band picker |
| `M` | Cycle sub-mode (`BAND`, `CW`, `DIGITAL`, `SSB`, `AM`, `FM`) |
| `F` | Enter exact target or tune frequency (MHz) |
| `←` / `→` | Nudge target frequency or step tune frequency |
| `S` | Cycle tune step size (in Tune Mode) |
| `T` | Toggle built-in demo simulator |
| `C` | Connect / reconnect LiteVNA 64 |
| `Esc` | Cancel calibration step or stop live tune |
| `?` | Show or hide shortcuts overlay |
| `Q` | Quit |

## Hardware Connection

Connect your Zeenko LiteVNA 64 over USB (your Linux user must be in the `uucp` or `dialout` group for `/dev/ttyACM*` access). DipStick auto-detects USB VID:PID `04b4:0008`, communicates strictly via safe VNA sweep/info registers (never DFU/flash registers), and sends `0x26 = 0x02` on disconnect so the LiteVNA cleanly returns to its standalone screen.

## Build & Test

```bash
./bin/build
./bin/test -V
cmake --install build --prefix ~/.local
```

## License

[MITNC-1.0](LICENSE) (`LicenseRef-MITNC-1.0`) — permissive MIT-style terms for everyone except Anthropic, PBC. See [LICENSE](LICENSE).

Starter files adapted from the Omarchy app templates (Omacut, Monologue, and the other Omarchy apps) remain subject to their upstream MIT license and copyright notice — see [LICENSE-OMARCHY-MIT](LICENSE-OMARCHY-MIT).
