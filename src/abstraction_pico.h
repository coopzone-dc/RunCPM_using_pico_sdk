#ifndef ABSTRACT_H
#define ABSTRACT_H

/*
  RunCPM host abstraction for pico-sdk (RP2040 / RP2350) + FatFS.

  Replaces abstraction_arduino.h. Same function names, same return-value
  conventions, so disk.h / cpm.h / ccp.h are used unchanged.

  Must be included AFTER the pico-sdk / ff.h headers and globals.h, and
  BEFORE the cpu*.h headers (cpu register macros such as A, B, F would clash).
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#define HIGH 1
#define LOW 0

#define HostOS 0x07 // same id the Arduino-Pico build reports, so CP/M programs keep working

/*===============================================================================*/
/* Arduino-style helpers used by the portable core                               */
/*===============================================================================*/
static inline uint32 millis(void) {
    return to_ms_since_boot(get_absolute_time());
}

static inline void delay(uint32 ms) {
    sleep_ms(ms);
}

#define RC_LED_ON() gpio_put(LED, HIGH ^ LEDinv)
#define RC_LED_OFF() gpio_put(LED, LOW ^ LEDinv)

/* Write-only emulated 8-bit output latch at Z80 I/O port 10h.
   Latch bits 0..3 drive GP2..GP5 as active-high LED outputs. */
#define RC_LED_LATCH_PORT 0x10u
#define RC_LED_LATCH_GPIO_MASK (0x0fu << 2)
static uint8_t rc_led_latch = 0;

/* BDOS 220..224 (board_digital_io / board_analog_io) - Arduino semantics:
   INPUT=0 OUTPUT=1 INPUT_PULLUP=2 INPUT_PULLDOWN=3, analogRead 10 bit, analogWrite 8 bit */
static inline void pinMode(uint pin, uint mode) {
    if (pin >= NUM_BANK0_GPIOS)
        return;
    gpio_init(pin);
    gpio_set_dir(pin, mode != 0);
    if (mode == 2)
        gpio_pull_up(pin);
    else if (mode == 3)
        gpio_pull_down(pin);
    else
        gpio_disable_pulls(pin);
}

static inline void digitalWrite(uint pin, uint val) {
    if (pin < NUM_BANK0_GPIOS)
        gpio_put(pin, val != 0);
}

static inline uint digitalRead(uint pin) {
    return pin < NUM_BANK0_GPIOS ? (uint)gpio_get(pin) : 0;
}

static inline uint analogRead(uint pin) {
    static bool adc_ready = false;
    if (pin < 26 || pin > 29) // GPIO26..29 = ADC0..3
        return 0;
    if (!adc_ready) {
        adc_init();
        adc_ready = true;
    }
    adc_gpio_init(pin);
    adc_select_input(pin - 26);
    return adc_read() >> 2; // 12 bit -> 10 bit like arduino-pico
}

static inline void analogWrite(uint pin, uint val) {
    static uint32_t slice_ready = 0;
    if (pin >= NUM_BANK0_GPIOS)
        return;
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(pin);
    if (!(slice_ready & (1u << slice))) {
        pwm_config c = pwm_get_default_config();
        pwm_config_set_wrap(&c, 65535);
        pwm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (65536.0f * 1000.0f)); // ~1 kHz
        pwm_init(slice, &c, true);
        slice_ready |= (1u << slice);
    }
    pwm_set_gpio_level(pin, (val & 0xff) * 257u);
}

/*===============================================================================*/
/* Memory abstraction functions                                                  */
/*===============================================================================*/

/* One persistent open file (used for the PUN: and LST: devices). */
struct File {
    FIL f;
    bool opened;
    File() : opened(false) {}
    operator bool() const { return opened; }
};

/* Scratch objects shared by all short-lived file operations. RunCPM opens, uses and
   closes a file inside each _sys_ call and these never nest, so one FIL / FILINFO is
   enough and keeps ~1 KB off the (small) stack. */
static FIL gF;
static FILINFO gI;

/* All CP/M files live inside one folder on the SD card (default "runcpm"):
   the core still builds paths like "A/0/FILE.TXT", and every path that reaches FatFS
   gets the folder prepended here. */
#ifndef RUNCPM_SD_FOLDER
#define RUNCPM_SD_FOLDER "runcpm"
#endif

static char gPath1[64], gPath2[64];

static inline const char *rc_path(char *buf, const char *name) {
    snprintf(buf, 64, RUNCPM_SD_FOLDER "/%s", name);
    return buf;
}
static inline FRESULT rc_open(FIL *f, const char *n, BYTE m) { return f_open(f, rc_path(gPath1, n), m); }
static inline FRESULT rc_stat(const char *n, FILINFO *i) { return f_stat(rc_path(gPath1, n), i); }
static inline FRESULT rc_unlink(const char *n) { return f_unlink(rc_path(gPath1, n)); }
static inline FRESULT rc_rename(const char *a, const char *b) { return f_rename(rc_path(gPath1, a), rc_path(gPath2, b)); }
static inline FRESULT rc_mkdir(const char *n) { return f_mkdir(rc_path(gPath1, n)); }
static inline FRESULT rc_opendir(DIR *d, const char *n) { return f_opendir(d, rc_path(gPath1, n)); }

static inline bool sd_open(const char *name, BYTE mode) {
    return rc_open(&gF, name, mode) == FR_OK;
}

uint16 _RamLoad(uint8 *filename, uint16 address, uint16 maxsize) {
    uint16 bytesread = 0;
    uint8 buf[128];

    if (sd_open((const char *)filename, FA_READ)) {
        for (;;) {
            UINT want = sizeof(buf), got = 0;
            if (maxsize && (uint16)(maxsize - bytesread) < want)
                want = maxsize - bytesread;
            if (want == 0 || f_read(&gF, buf, want, &got) != FR_OK || got == 0)
                break;
            for (UINT i = 0; i < got; ++i)
                _RamWrite(address++, buf[i]);
            bytesread += got;
        }
        f_close(&gF);
    }
    return (bytesread);
}

/* Filesystem (disk) abstraction functions */
/*===============================================================================*/
static DIR rootdir, userdir;
static bool rootdir_open = false, userdir_open = false;
#define FOLDERCHAR '/'
#define FILEBASE "./"

typedef struct {
    uint8 dr;
    uint8 fn[8];
    uint8 tp[3];
    uint8 ex, s1, s2, rc;
    uint8 al[16];
    uint8 cr, r0, r1, r2;
} CPM_FCB;

typedef struct {
    uint8 dr;
    uint8 fn[8];
    uint8 tp[3];
    uint8 ex, s1, s2, rc;
    uint8 al[16];
} CPM_DIRENTRY;

bool _sys_exists(uint8 *filename) {
    return (rc_stat((const char *)filename, &gI) == FR_OK);
}

File _sys_fopen_w(uint8 *filename) {
    File r;
    /* same as Arduino: create if missing, do not truncate, start writing at offset 0 */
    r.opened = (rc_open(&r.f, (const char *)filename, FA_OPEN_ALWAYS | FA_WRITE) == FR_OK);
    return r;
}

int _sys_fputc(uint8 ch, File &f) {
    UINT bw = 0;
    if (!f.opened)
        return 0;
    return (f_write(&f.f, &ch, 1, &bw) == FR_OK && bw == 1) ? 1 : 0;
}

void _sys_fflush(File &f) {
    if (f.opened)
        f_sync(&f.f);
}

void _sys_fclose(File &f) {
    if (f.opened) {
        f_close(&f.f);
        f.opened = false;
    }
}

int _sys_select(uint8 *disk) {
    uint8 result = FALSE;

    RC_LED_ON();
    if (rc_stat((const char *)disk, &gI) == FR_OK && (gI.fattrib & AM_DIR))
        result = TRUE;
    RC_LED_OFF();
    return (result);
}

long _sys_filesize(uint8 *filename) {
    long l = -1;

    RC_LED_ON();
    if (rc_stat((const char *)filename, &gI) == FR_OK)
        l = (long)gI.fsize;
    RC_LED_OFF();
    return (l);
}

#ifdef CPM3
/* FAT date/time -> time_t (local time), 0 if the file has no usable stamp */
unsigned long _sys_filemtime(uint8 *filename) {
    unsigned long r = 0;

    if (rc_stat((const char *)filename, &gI) == FR_OK && gI.fdate) {
        struct tm t;
        memset(&t, 0, sizeof(t));
        t.tm_year = ((gI.fdate >> 9) & 0x7f) + 80;
        t.tm_mon = ((gI.fdate >> 5) & 0x0f) - 1;
        t.tm_mday = gI.fdate & 0x1f;
        t.tm_hour = (gI.ftime >> 11) & 0x1f;
        t.tm_min = (gI.ftime >> 5) & 0x3f;
        t.tm_sec = (gI.ftime & 0x1f) * 2;
        t.tm_isdst = -1;
        time_t tt = mktime(&t);
        if (tt != (time_t)-1)
            r = (unsigned long)tt;
    }
    return (r);
}

uint8 _sys_isreadonly(uint8 *filename) {
    if (rc_stat((const char *)filename, &gI) == FR_OK && (gI.fattrib & AM_RDO))
        return (1);
    return (0);
}

/* BDOS 99: truncate to 'length' bytes. Returns 0 on success (same as posix port). */
int _sys_truncate(uint8 *filename, long length) {
    int result = -1;

    if (length < 0)
        return result;

    RC_LED_ON();
    if (sd_open((const char *)filename, FA_READ | FA_WRITE)) {
        if ((FSIZE_t)length >= f_size(&gF)) {
            result = 0; // nothing to cut
        } else if (f_lseek(&gF, (FSIZE_t)length) == FR_OK && f_truncate(&gF) == FR_OK) {
            result = 0;
        }
        f_close(&gF);
    }
    RC_LED_OFF();
    return (result);
}
#endif

int _sys_openfile(uint8 *filename) {
    int result = 0;

    RC_LED_ON();
    if (rc_stat((const char *)filename, &gI) == FR_OK)
        result = 1;
    RC_LED_OFF();
    return (result);
}

int _sys_makefile(uint8 *filename) {
    int result = 0;

    RC_LED_ON();
    if (sd_open((const char *)filename, FA_OPEN_ALWAYS | FA_WRITE)) {
        f_close(&gF);
        result = 1;
    }
    RC_LED_OFF();
    return (result);
}

int _sys_deletefile(uint8 *filename) {
    int result;

    RC_LED_ON();
    result = (rc_unlink((const char *)filename) == FR_OK);
    RC_LED_OFF();
    return (result);
}

int _sys_renamefile(uint8 *filename, uint8 *newname) {
    int result;

    RC_LED_ON();
    result = (rc_rename((const char *)filename, (const char *)newname) == FR_OK);
    RC_LED_OFF();
    return (result);
}

#ifdef DEBUGLOG
void _sys_logbuffer(uint8 *buffer) {
    #ifdef CONSOLELOG
    puts((char *)buffer);
    #else
    UINT bw;
    if (sd_open(LogName, FA_OPEN_ALWAYS | FA_WRITE)) {
        f_lseek(&gF, f_size(&gF));
        f_write(&gF, buffer, strlen((char *)buffer), &bw);
        f_close(&gF);
    }
    #endif
}
#endif

/* Pads a file with zeros up to 'fpos'. (The Arduino version of this loop had an
   unsigned underflow - size()-fpos - and could never pad correctly.) */
bool _sys_extendfile(char *fn, unsigned long fpos) {
    static const uint8 zeros[512] = {0};
    bool result = true;

    RC_LED_ON();
    if (sd_open(fn, FA_WRITE)) { // must already exist
        FSIZE_t size = f_size(&gF);
        if (fpos > size) {
            if (f_lseek(&gF, size) != FR_OK) {
                result = false;
            } else {
                unsigned long left = fpos - size;
                while (left) {
                    UINT n = left > sizeof(zeros) ? sizeof(zeros) : (UINT)left, bw = 0;
                    if (f_write(&gF, zeros, n, &bw) != FR_OK || bw != n) {
                        result = false;
                        break;
                    }
                    left -= n;
                }
            }
        }
        f_close(&gF);
    } else {
        result = false;
    }
    RC_LED_OFF();
    return (result);
}

/* Reads one 128 byte record at fpos into the DMA area. Short records are padded with ^Z. */
static uint8 _readrecord(uint8 *filename, long fpos, bool rand) {
    uint8 result = 0xff;
    uint8 dmabuf[BlkSZ];

    RC_LED_ON();
    if (sd_open((const char *)filename, FA_READ)) {
        if ((FSIZE_t)fpos <= f_size(&gF) && f_lseek(&gF, (FSIZE_t)fpos) == FR_OK) { // SdFat: seek past EOF fails
            UINT bytesread = 0;
            memset(dmabuf, 0x1a, BlkSZ);
            FRESULT read_result = f_read(&gF, dmabuf, BlkSZ, &bytesread);
            if (read_result != FR_OK) {
                result = 0x10;
            } else if (bytesread) {
                for (uint8 i = 0; i < BlkSZ; ++i)
                    _RamWrite(dmaAddr + i, dmabuf[i]);
                result = 0x00;
            } else {
                result = 0x01;
            }
        } else if (!rand) {
            result = 0x01;
        } else if (fpos >= 65536L * BlkSZ) {
            result = 0x06; // seek past 8MB (largest file size in CP/M)
        } else {
            long extSize = (long)f_size(&gF);
            // round file size up to next full logical extent
            extSize = ExtSZ * ((extSize / ExtSZ) + ((extSize % ExtSZ) ? 1 : 0));
            if (fpos < extSize)
                result = 0x01; // reading unwritten data
            else
                result = 0x04; // seek to unwritten extent
        }
        f_close(&gF);
    } else {
        result = 0x10;
    }
    RC_LED_OFF();
    return (result);
}

uint8 _sys_readseq(uint8 *filename, long fpos) {
    return _readrecord(filename, fpos, false);
}

uint8 _sys_readrand(uint8 *filename, long fpos) {
    return _readrecord(filename, fpos, true);
}

static uint8 _writerecord(uint8 *filename, long fpos, uint8 seekfail) {
    uint8 result = 0xff;

    RC_LED_ON();
    if (_sys_extendfile((char *)filename, fpos) && sd_open((const char *)filename, FA_READ | FA_WRITE)) {
        if ((FSIZE_t)fpos <= f_size(&gF) && f_lseek(&gF, (FSIZE_t)fpos) == FR_OK) {
            UINT bw = 0;
            if (f_write(&gF, _RamSysAddr(dmaAddr), BlkSZ, &bw) == FR_OK && bw == BlkSZ)
                result = 0x00;
        } else {
            result = seekfail;
        }
        f_close(&gF); // also flushes
    } else {
        result = 0x10;
    }
    RC_LED_OFF();
    return (result);
}

uint8 _sys_writeseq(uint8 *filename, long fpos) {
    return _writerecord(filename, fpos, 0x01);
}

uint8 _sys_writerand(uint8 *filename, long fpos) {
    return _writerecord(filename, fpos, 0x06);
}

static uint8 findNextDirName[13];
static uint16 fileRecords = 0;
static uint16 fileExtents = 0;
static uint16 fileExtentsUsed = 0;
static uint16 firstFreeAllocBlock;

/* Next regular file (<= 12 chars, not a directory) from an open directory, or false at the end */
static bool _nextfile(DIR *d, uint32 *bytes) {
    for (;;) {
        if (f_readdir(d, &gI) != FR_OK || gI.fname[0] == 0)
            return false;
        if (gI.fattrib & AM_DIR)
            continue;
        if (strlen(gI.fname) > 12)
            continue; // cannot be a CP/M name
        strcpy((char *)findNextDirName, gI.fname);
        *bytes = (uint32)gI.fsize;
        return true;
    }
}

uint8 _findnext(uint8 isdir) {
    uint8 result = 0xff;
    uint32 bytes;

    RC_LED_ON();
    if (allExtents && fileRecords) {
        _mockupDirEntry(0);
        result = 0;
    } else if (userdir_open) {
        while (_nextfile(&userdir, &bytes)) {
            _HostnameToFCBname(findNextDirName, fcbname);
            if (match(fcbname, pattern)) {
                if (isdir) {
                    // account for host files that aren't multiples of the block size
                    // by rounding their bytes up to the next multiple of blocks
                    if (bytes & (BlkSZ - 1)) {
                        bytes = (bytes & ~(BlkSZ - 1)) + BlkSZ;
                    }
                    fileRecords = bytes / BlkSZ;
                    fileExtents = fileRecords / BlkEX + ((fileRecords & (BlkEX - 1)) ? 1 : 0);
                    fileExtentsUsed = 0;
                    firstFreeAllocBlock = firstBlockAfterDir;
                    _mockupDirEntry(0);
                } else {
                    fileRecords = 0;
                    fileExtents = 0;
                    fileExtentsUsed = 0;
                    firstFreeAllocBlock = firstBlockAfterDir;
                }
                _RamWrite(tmpFCB, filename[0] - '@');
                _HostnameToFCB(tmpFCB, findNextDirName);
                result = 0x00;
                break;
            }
        }
    }
    RC_LED_OFF();
    return (result);
}

uint8 _findfirst(uint8 isdir) {
    char path[4] = {'?', FOLDERCHAR, '?', 0};
    path[0] = filename[0];
    path[2] = filename[2];
    if (userdir_open) {
        f_closedir(&userdir);
        userdir_open = false;
    }
    userdir_open = (rc_opendir(&userdir, path) == FR_OK); // search starts at the first entry
    _HostnameToFCBname(filename, pattern);
    fileRecords = 0;
    fileExtents = 0;
    fileExtentsUsed = 0;
    return (_findnext(isdir));
}

uint8 _findnextallusers(uint8 isdir) {
    uint8 result = 0xFF;
    bool done = false;

    while (!done) {
        while (!userdir_open) {
            if (!rootdir_open || f_readdir(&rootdir, &gI) != FR_OK || gI.fname[0] == 0) {
                done = true;
                break;
            }
            if ((gI.fattrib & AM_DIR) && strlen(gI.fname) == 1 && isxdigit((unsigned char)gI.fname[0])) {
                char path[4] = {(char)filename[0], FOLDERCHAR, gI.fname[0], 0};
                currFindUser = gI.fname[0] <= '9' ? gI.fname[0] - '0' : toupper(gI.fname[0]) - 'A' + 10;
                if (rc_opendir(&userdir, path) == FR_OK) {
                    userdir_open = true;
                    break;
                }
            }
        }
        if (userdir_open) {
            result = _findnext(isdir);
            if (result) {
                f_closedir(&userdir);
                userdir_open = false;
            } else {
                done = true;
            }
        } else {
            result = 0xFF;
            done = true;
        }
    }
    return result;
}

uint8 _findfirstallusers(uint8 isdir) {
    char path[2] = {'?', 0};

    path[0] = filename[0];
    if (rootdir_open) {
        f_closedir(&rootdir);
        rootdir_open = false;
    }
    if (userdir_open) {
        f_closedir(&userdir);
        userdir_open = false;
    }
    rootdir_open = (rc_opendir(&rootdir, path) == FR_OK);
    strcpy((char *)pattern, "???????????");
    if (!rootdir_open)
        return 0xFF;
    fileRecords = 0;
    fileExtents = 0;
    fileExtentsUsed = 0;
    return (_findnextallusers(isdir));
}

/* Truncates to rc CP/M records. Returns 1 on success. Fails if the file is shorter (like SdFat). */
uint8 _Truncate(char *filename, uint8 rc) {
    int result = 0;

    RC_LED_ON();
    if (sd_open(filename, FA_READ | FA_WRITE)) {
        if ((FSIZE_t)rc * BlkSZ <= f_size(&gF) && f_lseek(&gF, (FSIZE_t)rc * BlkSZ) == FR_OK && f_truncate(&gF) == FR_OK)
            result = 1;
        f_close(&gF);
    }
    RC_LED_OFF();
    return (result);
}

/* mkdir that also creates the parent (SdFat's mkdir did) and accepts "already exists" */
static bool sd_mkdir(const char *path) {
    FRESULT r = rc_mkdir(path);
    if (r == FR_NO_PATH) {
        char parent[16];
        const char *slash = strrchr(path, FOLDERCHAR);
        if (slash && (size_t)(slash - path) < sizeof(parent)) {
            memcpy(parent, path, slash - path);
            parent[slash - path] = 0;
            if (sd_mkdir(parent))
                r = rc_mkdir(path);
        }
    }
    return (r == FR_OK || r == FR_EXIST);
}

void _MakeUserDir() {
    uint8 dFolder = cDrive + 'A';
    uint8 uFolder = toupper(tohex(userCode));

    char path[4] = {(char)dFolder, FOLDERCHAR, (char)uFolder, 0};

    RC_LED_ON();
    sd_mkdir(path);
    RC_LED_OFF();
}

uint8 _sys_makedisk(uint8 drive) {
    uint8 result = 0;
    if (drive < 1 || drive > 16) {
        result = 0xff;
    } else {
        uint8 dFolder = drive + '@';
        char disk[2] = {(char)dFolder, 0};
        RC_LED_ON();
        if (!sd_mkdir(disk)) {
            result = 0xfe;
        } else {
            char path[4] = {(char)dFolder, FOLDERCHAR, '0', 0};
            sd_mkdir(path);
        }
        RC_LED_OFF();
    }

    return (result);
}

/* Hardware abstraction functions */
/*===============================================================================*/
void _HardwareInit(void) {
    rc_led_latch = 0;
    for (uint pin = 2; pin <= 5; ++pin) {
        gpio_init(pin);
        gpio_put(pin, 0);
        gpio_set_dir(pin, GPIO_OUT);
    }
}

void _HardwareOut(const uint32 Port, const uint32 Value) {
    // Decode the low 8 bits, as with a typical partially-decoded Z80 I/O bus.
    if ((Port & 0xffu) == RC_LED_LATCH_PORT) {
        rc_led_latch = (uint8_t)Value;
        gpio_put_masked(RC_LED_LATCH_GPIO_MASK,
                        ((uint32)rc_led_latch & 0x0fu) << 2);
    }
}

uint32 _HardwareIn(const uint32 Port) {
    if ((Port & 0xffu) == RC_LED_LATCH_PORT)
        return rc_led_latch;
    return 0;
}

/* Console abstraction functions (stdio: USB CDC or UART, chosen in CMakeLists.txt) */
/*===============================================================================*/
static int _peekch = -1; // stdio has no "available()", so keep one character of look-ahead

int _kbhit(void) {
    if (_peekch < 0) {
        int c = getchar_timeout_us(0);
        if (c >= 0)
            _peekch = c;
    }
    return (_peekch >= 0);
}

uint8 _getch(void) {
    while (!_kbhit())
        tight_loop_contents();
    uint8 c = (uint8)_peekch;
    _peekch = -1;
    return (c);
}

void _putch(uint8 ch) {
    putchar_raw(ch); // raw: no LF -> CRLF translation, CP/M sends its own CR/LF
}

uint8 _getche(void) {
    uint8 ch = _getch();
    _putch(ch);
    return (ch);
}

void _clrscr(void) {
    for (const char *s = "\e[H\e[J\r\n"; *s; ++s) // same bytes Serial.println("\e[H\e[J") sent
        _putch(*s);
}

#endif
