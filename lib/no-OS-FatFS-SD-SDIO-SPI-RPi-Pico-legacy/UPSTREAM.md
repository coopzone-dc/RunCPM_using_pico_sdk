# Legacy SDSC-compatible driver

This is the `src/` tree from carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico v1.1.1.
That release supports standard-capacity SD (SDSC) cards using byte-addressed
sectors. The current project target uses SPI only, so its CMake target omits
upstream SDIO sources and the SDIO constructor branch in `sd_driver/sd_card.c`.
See `LICENSE` for the upstream license.

On RP2350/Pico 2, `source/rtc_pico2.c` replaces the upstream RP2040-only RTC
implementation and supplies a fixed 2022-01-01 FAT timestamp.
