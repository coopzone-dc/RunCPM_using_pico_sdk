/*
 * RP2350 timestamp fallback for the legacy FatFS driver.
 * Upstream v1.1.1 uses the RP2040-only hardware/rtc.h API. The RunCPM port
 * does not initialize that library RTC, so use FatFS's configured default date.
 */
#include "ff.h"

DWORD get_fattime(void) {
    /* 2022-01-01 00:00:00, matching FF_NORTC_* defaults in ffconf.h. */
    return ((DWORD)(2022 - 1980) << 25) | ((DWORD)1 << 21) | ((DWORD)1 << 16);
}
