/*
  RunCPM v6.9 for Raspberry Pi Pico / Pico 2 - pico-sdk port of the Arduino-Pico sketch
  (ex RunCPM_v6_9_Pico_276Mhz_Internal_06072026.ino)

  SD card on SPI0, same pins as the sketch (see hw_config.c):
   MISO GPIO16, CS GPIO17, SCK GPIO18, MOSI GPIO19
*/

// =================================================
// Selected from CMake (-DRUNCPM_CPM=3|2.2, -DRUNCPM_BANKS=n, -DRUNCPM_CPU=1..4)
// =================================================
#ifndef RUNCPM_CPM3
#define RUNCPM_CPM3 1
#endif
#if RUNCPM_CPM3
#define CPM3
#endif

#ifndef RUNCPM_BANKS
#define RUNCPM_BANKS 2
#endif
#define BANKS RUNCPM_BANKS

#ifndef RUNCPM_CPU
#define RUNCPM_CPU 4
#endif
#if RUNCPM_CPU == 1
#define CPU "cpu1.h"
#elif RUNCPM_CPU == 2
#define CPU "cpu2.h"
#elif RUNCPM_CPU == 3
#define CPU "cpu3.h"
#else
#define CPU "cpu4.h"
#endif
// =================================================

// Guido Lehwalder's Code-Revision-Number
#define GL_REV "GL20260706.0"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/stdio.h"
#include "pico/time.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/adc.h"
#include "hardware/pwm.h"
#if LIB_PICO_STDIO_USB
#include "pico/stdio_usb.h"
#endif

extern "C" {
#include "ff.h"
#include "sd_card.h"
}

#include "globals.h"

// Where the Z80 interpreter loop lives (patched into cpu4.h as RUNCPM_RAMFUNC_ATTR)
#ifndef RUNCPM_Z80_IN_RAM
#define RUNCPM_Z80_IN_RAM 1
#endif
#if RUNCPM_Z80_IN_RAM
#define RUNCPM_RAMFUNC_ATTR __attribute__((noinline, section(".time_critical.Z80run")))
#else
#define RUNCPM_RAMFUNC_ATTR
#endif

// =========================================================================================
// Clock / core voltage. Override with -DRUNCPM_SYS_KHZ=... -DRUNCPM_VREG=... (see CMakeLists.txt)
//   RP2040 (Pico)   : 150 MHz @ 1.10 V   (276 MHz @ 1.20 V failed to enumerate USB on the test board)
//   RP2350 (Pico 2) : 150 MHz @ 1.10 V   (stock)
// Overclock with e.g. -DRUNCPM_SYS_KHZ=200000 -DRUNCPM_VREG=VREG_VOLTAGE_1_15
// =========================================================================================
#ifndef RUNCPM_SYS_KHZ
  #if PICO_RP2350
    #define RUNCPM_SYS_KHZ 150000
  #else
    #define RUNCPM_SYS_KHZ 150000
  #endif
  #define RUNCPM_VREG VREG_VOLTAGE_1_10
#endif

#if PICO_RP2350
  #define BOARD_TXT "Pico 2"
#else
  #define BOARD_TXT " Pico "
#endif

// =========================================================================================
// Board definitions (was hardware/pico/pico_sd_spi.h)
// =========================================================================================
#ifdef PICO_DEFAULT_LED_PIN
  #define LED PICO_DEFAULT_LED_PIN
#else
  #define LED 25 // Pico W / Pico 2 W: LED is on the wireless chip, not supported here
#endif
#define LEDinv 0
#define board_pico
#define board_analog_io
#define board_digital_io
#define BOARD "Raspberry Pi Pico"

// Delays for LED blinking
#define sDELAY 200
#define DELAY 400

#define SDMHZ_TXT "12" // keep in sync with SD_SPI_MHZ in hw_config.c

#include "abstraction_pico.h"

// =========================================================================================
// PUN: device configuration
// =========================================================================================
#ifdef USE_PUN
File pun_dev;
int pun_open = FALSE;
#endif

// =========================================================================================
// LST: device configuration
// =========================================================================================
#ifdef USE_LST
File lst_dev;
int lst_open = FALSE;
#endif

#include "ram.h"
#include "console.h"
// CPU Type is selected at the top of this file
#include CPU
#include "disk.h"
#include "host.h"
#include "cpm.h"
#ifdef CCP_INTERNAL
#include "ccp.h"
#endif

static FATFS sd_fs;

static bool sd_mount(void) {
    if (!sd_init_driver())
        return false;
    if (f_mount(&sd_fs, "", 1) != FR_OK)
        return false;
    FRESULT r = f_mkdir(RUNCPM_SD_FOLDER); // all CP/M files live in this folder; "exists" is fine
    return r == FR_OK || r == FR_EXIST;
}

static void blink_forever(void) {
    for (;;) {
        gpio_put(LED, HIGH ^ LEDinv);
        sleep_ms(DELAY);
        gpio_put(LED, LOW ^ LEDinv);
        sleep_ms(DELAY);
        gpio_put(LED, HIGH ^ LEDinv);
        sleep_ms(DELAY);
        gpio_put(LED, LOW ^ LEDinv);
        sleep_ms(DELAY * 4);
    }
}

int main(void) {
    // ---- clocks first (stdio baud / USB depend on them) --------------------------------
    vreg_set_voltage(RUNCPM_VREG);
    sleep_ms(10);
    bool clock_set = set_sys_clock_khz(RUNCPM_SYS_KHZ, false); // false if the requested clock is not achievable

    gpio_init(LED);
    gpio_set_dir(LED, GPIO_OUT);
    gpio_put(LED, LOW);
    _HardwareInit();

    stdio_init_all();
#if LIB_PICO_STDIO_USB
    while (!stdio_usb_connected()) { // wait until a terminal is attached (was: while (!Serial))
        gpio_put(LED, HIGH ^ LEDinv);
        sleep_ms(sDELAY);
        gpio_put(LED, LOW ^ LEDinv);
        sleep_ms(DELAY);
    }
#endif

#ifdef DEBUGLOG
    _sys_deletefile((uint8 *)LogName);
#endif

    char buf[64];

    // =====================================================================================
    // Printing the Startup-Messages
    // =====================================================================================
    _clrscr();

    _puts("CP/M Emulator \e[1mv" VERSION "\e[0m   by   \e[1mMarcelo  Dantas\e[0m\r\n");

#ifdef ABDOS
    _puts("     (A)BDOS.SYS     by   \e[1mPavel    Zampach\e[0m\r\n");
#endif

    _puts("----------------------------------------------------------------\r\n");
    _puts("     running    on   Raspberry Pi  [\e[1m" BOARD_TXT "\e[0m]\r\n");
    _puts("     compiled with   pico-sdk      [\e[1m" PICO_SDK_VERSION_STRING "\e[0m]\r\n");
    _puts("               and   FatFS+SPI     \r\n");

    _puts("                     Revision      [\e[1m");
    _puts(GL_REV);
    _puts("\e[0m]\r\n");

    _puts("----------------------------------------------------------------\r\n");

    _puts("BIOS              at [\e[1m0x");
    _puthex16(BIOSjmppage);
    _puts("\e[0m]\r\n");

#ifdef ABDOS
    _puts("ABDOS.SYS \e[1menabled\e[0m at [\e[1m0x");
    _puthex16(BDOSjmppage);
    _puts("\e[0m]\r\n");
#else
    _puts("BDOS              at [\e[1m0x");
    _puthex16(BDOSjmppage);
    _puts("\e[0m]\r\n");
#endif

    _puts("CCP               at [\e[1m0x");
    _puthex16(CCPaddr);
    _puts("\e[0m]     [\e[1m");
    _puts(CCPname);
    _puts("\e[0m]\r\n");

    _puts("CP/M     Mode        [\e[1m " CPM " \e[0m]\r\n");

#if BANKS > 1
    _puts("Banked   Memory      [\e[1m");
    _puthex8(BANKS);
    _puts("\e[0m]banks\r\n");
#else
    _puts("Banked   Memory      [\e[1m");
    _puthex8(BANKS);
    _puts("\e[0m]bank\r\n");
#endif

    _puts("Z80 CPU  Type        [\e[1m");
    _puts(CPU_IS);
    _puts("\e[0m]\r\n");

    Z80estimateClock();

    snprintf(buf, sizeof(buf), "CPU-Clock            [\e[1m%luMhz\e[0m]\r\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000));
    _puts(buf);
    if (!clock_set) {
        _puts("Warning: requested system clock unavailable; using the clock shown above.\r\n");
    }

    // =====================================================================================
    // SD card (SPI pins and speed are in hw_config.c)
    // =====================================================================================
    _puts("Init MicroSD-Card    [ \e[1m");

    if (sd_mount()) {
        _puts(SDMHZ_TXT);
        _puts("Mhz\e[0m]\r\n");
        _puts("----------------------------------------------------------------");

        if (VersionCCP >= 0x10 || _sys_exists((uint8 *)CCPname)) {
#ifdef ABDOS
            _PatchBIOS();
#endif
            while (true) {
                _puts(CCPHEAD);
                _PatchCPM();
                Status = STATUS_RUNNING;

#ifdef CCP_INTERNAL
                _ccp();
#else
                if (!_RamLoad((uint8 *)CCPname, CCPaddr, 0)) {
                    _puts("Unable to load the CCP.\r\nCPU halted.\r\n");
                    break;
                }
                // Loads an autoexec file if it exists and this is the first boot
                // The file contents are loaded at ccpAddr+8 up to 126 bytes then the size loaded is stored at ccpAddr+7
                if (firstBoot) {
                    if (_sys_exists((uint8 *)AUTOEXEC)) {
                        uint16 cmd = CCPaddr + 8;
                        uint8 bytesread = (uint8)_RamLoad((uint8 *)AUTOEXEC, cmd, 125);
                        uint8 blen = 0;
                        while (blen < bytesread && _RamRead(cmd + blen) > 31)
                            blen++;
                        _RamWrite(cmd + blen, 0x00);
                        _RamWrite(--cmd, blen);
                    }
                    if (BOOTONLY)
                        firstBoot = FALSE;
                }
                Z80reset();
                SET_LOW_REGISTER(BC, _RamRead(DSKByte));
                PC = CCPaddr;
                Z80run(cpuDelayInstructions);
#endif
                if (Status == STATUS_EXIT)
#ifdef DEBUG
  #ifdef DEBUGONHALT
                    Debug = 1;
                    Z80debug();
  #endif
#endif
                    break;

#ifdef USE_PUN
                if (pun_dev)
                    _sys_fflush(pun_dev);
#endif
#ifdef USE_LST
                if (lst_dev)
                    _sys_fflush(lst_dev);
#endif
            }
        } else {
            _puts("Unable to load CP/M CCP.\r\nCPU halted.\r\n");
        }
    } else {
        _puts("Unable to initialize SD card.\r\nCPU halted.\r\n");
    }

    blink_forever(); // was loop()
    return 0;
}
