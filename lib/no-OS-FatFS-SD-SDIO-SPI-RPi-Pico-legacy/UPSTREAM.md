# Legacy SDSC-compatible driver

This is the `src/` tree from carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico v1.1.1.
That release supports standard-capacity SD (SDSC) cards using byte-addressed
sectors. The current project target uses SPI only, so its CMake target omits
upstream SDIO sources and the SDIO constructor branch in `sd_driver/sd_card.c`.
See `LICENSE` for the upstream license.
