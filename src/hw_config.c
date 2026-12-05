/*
  SD card wiring for the carlk3 no-OS-FatFS-SD-SDIO-SPI-RPi-Pico library.

  Same pins as the Arduino sketch (SPI0):
     MISO GPIO16 (pin 21)   CS GPIO17 (pin 22)   SCK GPIO18 (pin 24)   MOSI GPIO19 (pin 25)

  This is the ONLY file that depends on the field names of that library's hw_config
  API (written for the v3.x "sd_spi_if_t" style). If your checkout differs, compare
  with the hw_config.c in the library's examples/ folder - the values stay the same.
*/
#include "hw_config.h"

#define SD_SPI_MHZ 12 // keep in sync with SDMHZ_TXT in main.cpp (the Arduino build used 12 MHz)

static spi_t spi0_bus = {
    .hw_inst = spi0,
    .miso_gpio = 16,
    .mosi_gpio = 19,
    .sck_gpio = 18,
    .baud_rate = SD_SPI_MHZ * 1000 * 1000,
};

static sd_spi_if_t spi0_if = {
    .spi = &spi0_bus,
    .ss_gpio = 17,
};

static sd_card_t sd_card0 = {
    .type = SD_IF_SPI,
    .spi_if_p = &spi0_if,
    .use_card_detect = false,
};

size_t sd_get_num(void) { return 1; }

sd_card_t *sd_get_by_num(size_t num) {
    return (num == 0) ? &sd_card0 : NULL;
}

/* only needed by variants of the library that have SPI-bus enumeration */
size_t spi_get_num(void) { return 1; }

spi_t *spi_get_by_num(size_t num) {
    return (num == 0) ? &spi0_bus : NULL;
}
