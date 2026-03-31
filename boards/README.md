## Boards

This project supports multiple RP2350 + Radio Module 2 boards via `PICO_BOARD`.

### Supported targets

- `pico2_w` (Raspberry Pi Pico 2 W)
- `waveshare_rp2350b_plus_w` (Waveshare RP2350B-Plus-W)

### How Waveshare support works

The Waveshare board header is not always bundled in the Pico SDK version shipped with toolchains.
We provide `boards/waveshare_rp2350b_plus_w.h` and enable it using CMake `PICO_BOARD_HEADER_DIRS`.

### Build switch

Top-level CMake option:

- `APP_BOARD=pico2w` (default) -> `PICO_BOARD=pico2_w`
- `APP_BOARD=ws_rp2350b_plus_w` -> `PICO_BOARD=waveshare_rp2350b_plus_w` + `PICO_BOARD_HEADER_DIRS=boards`

