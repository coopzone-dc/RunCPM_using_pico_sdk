# RunCPM v6.9 – pico-sdk port

Port of `RunCPM_v6_9_Pico_276Mhz_Internal_06072026` (Arduino-Pico) to plain pico-sdk + FatFS.
Builds for Pico (RP2040) and Pico 2 (RP2350).

## SD card layout
All CP/M files live in a `runcpm` folder on the SD card (created at boot if missing):
`runcpm/A/0/...`, `runcpm/B/0/...`. Move any existing `A`, `B`, ... folders from the card root into it.
The folder name is `RUNCPM_SD_FOLDER` in `src/abstraction_pico.h`.

## Layout
- `runcpm/`  portable core, unchanged except the tiny edits in `PATCHES.diff`
- `src/main.cpp`  the old `.ino` (`setup()` → `main()`)
- `src/abstraction_pico.h`  replaces `abstraction_arduino.h` (SdFat → FatFS, Serial → stdio, pinMode etc.)
- `src/hw_config.c`  SD wiring: SPI0, MISO16 CS17 SCK18 MOSI19, 12 MHz

## Build
```
git init   # if not already a repo
git submodule add https://github.com/carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico.git lib/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico
git submodule update --init --recursive
export PICO_SDK_PATH=/path/to/pico-sdk        # 2.x
cmake -B build -DPICO_BOARD=pico              # or pico2
cmake --build build -j
```
### Select the SD card library

The default is the current `no-OS-FatFS-SD-SDIO-SPI-RPi-Pico` library. Select it explicitly with `RUNCPM_LEGACY_SD=OFF`:
```
cmake -S . -B build-current -DPICO_BOARD=pico -DRUNCPM_LEGACY_SD=OFF
cmake --build build-current -j
```
For SD cards under 2 GB (SDSC), select the bundled legacy v1.1.1 library, which supports byte-addressed sectors:
```
cmake -S . -B build-legacy -DPICO_BOARD=pico -DRUNCPM_LEGACY_SD=ON
cmake --build build-legacy -j
```
Choose `pico2` instead of `pico` for a Pico 2. Use a separate build directory for each selection; CMake caches option values per build directory. Flash the corresponding `build-current/runcpm.uf2` or `build-legacy/runcpm.uf2`.
Console: USB CDC (same as before). `-DRUNCPM_STDIO_USB=OFF` → UART0 GPIO0/1.

## Z80 LED output latch
Z80 I/O port `10h` acts as an 8-bit output latch. Bits 0–3 drive GP2–GP5 respectively (1 = LED on, 0 = off); bits 4–7 are retained in the latch but unused. The port decodes the low 8 bits, so Z80 `OUT (10h),A` and `OUT (C),A` with `C=10h` both address it. Reading port `10h` returns the last written byte.

The counter example is in `asm/ledcount.asm`. Assemble it as a CP/M `.COM` program with origin `0100h`, copy `LEDCOUNT.COM` to `runcpm/A/0` on the SD card, then run `LEDCOUNT`. It repeatedly displays 0–15 in binary with an approximately one-second pause per value; adjust its delay constant if needed for your measured Z80 speed.

Options (`-DNAME=value` on the cmake line):
- `RUNCPM_CPM=3|2.2` (default 3), `RUNCPM_BANKS=n` (default 2 for CP/M 3, 1 for 2.2), `RUNCPM_CPU=1..4` (default 4)
- `RUNCPM_Z80_IN_RAM=ON|OFF` (default OFF; ON may overflow RAM with 2 banks)
- `RUNCPM_LEGACY_SD=ON|OFF` (default OFF; ON supports older SDSC cards under 2 GB)
- `RUNCPM_SYS_KHZ` + `RUNCPM_VREG` overclock, e.g. `-DRUNCPM_SYS_KHZ=200000 -DRUNCPM_VREG=VREG_VOLTAGE_1_15`.
  Default is 150 MHz on both RP2040 and RP2350; 276 MHz @1.20 V did not enumerate USB on the test board.

Example CP/M 2.2 build: `cmake -S . -B build -DRUNCPM_CPM=2.2`

## Status
Builds with pico-sdk 2.x / carlk3 library, boots and runs `dir` on a Pico at 125 MHz. The 150 MHz RP2040 default and other options above have only been compile-checked.

## Behaviour differences vs the Arduino build
- `_sys_extendfile` fixed (original had an unsigned underflow and never padded).
- CP/M 3 file date stamps, read-only attribute and BDOS 99 truncate now implemented from FAT.
- Pico W LED (CYW43) not supported.
