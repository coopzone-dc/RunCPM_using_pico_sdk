cmake_minimum_required(VERSION 3.13)

# ---- user options ------------------------------------------------------------------------
set(PICO_BOARD pico CACHE STRING "pico (RP2040) or pico2 (RP2350)")
option(RUNCPM_Z80_IN_RAM "Run the Z80 interpreter loop from RAM instead of flash (XIP)" OFF)
option(RUNCPM_STDIO_USB  "Console on USB CDC (OFF = UART0 GPIO0/1 @115200)" ON)
option(RUNCPM_LEGACY_SD "Use the legacy SD driver with SDSC (<2 GB) card support" OFF)
set(RUNCPM_SYS_KHZ "" CACHE STRING "Override system clock in kHz (default: 150000 on RP2040 and RP2350)")
set(RUNCPM_VREG    "" CACHE STRING "Override core voltage, e.g. VREG_VOLTAGE_1_20")

set(RUNCPM_CPM "3" CACHE STRING "CP/M version to emulate: 3 or 2.2")
set_property(CACHE RUNCPM_CPM PROPERTY STRINGS 3 2.2)
set(RUNCPM_BANKS "" CACHE STRING "RAM banks (default: 2 for CP/M 3, 1 for CP/M 2.2; 1 = fastest)")
set(RUNCPM_CPU "4" CACHE STRING "Z80 core: 1, 2, 3 or 4 (cpuN.h)")

if (NOT RUNCPM_CPM STREQUAL "3" AND NOT RUNCPM_CPM STREQUAL "2.2")
    message(FATAL_ERROR "RUNCPM_CPM must be 3 or 2.2 (got '${RUNCPM_CPM}')")
endif()
if (NOT RUNCPM_CPU MATCHES "^[1-4]$")
    message(FATAL_ERROR "RUNCPM_CPU must be 1, 2, 3 or 4 (got '${RUNCPM_CPU}')")
endif()

# the Arduino 276 MHz build pushes the QSPI flash clock past its rating at div 2 -> use div 4
set(PICO_FLASH_SPI_CLKDIV 4 CACHE STRING "")

# ---- pico-sdk ----------------------------------------------------------------------------
if (NOT PICO_SDK_PATH AND DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(runcpm C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

pico_sdk_init()

# ---- FatFS + SD-over-SPI driver -----------------------------------------------------------
if (RUNCPM_LEGACY_SD)
    # v1.1.1 predates the newer driver's removal of SDSC byte-addressed cards.
    set(FATFS_LIB_DIR ${CMAKE_CURRENT_LIST_DIR}/lib/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico-legacy)
else()
    set(FATFS_LIB_DIR ${CMAKE_CURRENT_LIST_DIR}/lib/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico)
endif()
if (RUNCPM_LEGACY_SD)
    set(FATFS_CMAKE_FILE ${FATFS_LIB_DIR}/CMakeLists.txt)
else()
    set(FATFS_CMAKE_FILE ${FATFS_LIB_DIR}/src/CMakeLists.txt)
endif()
if (NOT EXISTS ${FATFS_CMAKE_FILE})
    message(FATAL_ERROR "FatFS library missing: ${FATFS_LIB_DIR}. Initialize the project submodules with:\n  git submodule update --init --recursive")
endif()
if (RUNCPM_LEGACY_SD)
    add_subdirectory(${FATFS_LIB_DIR} build_fatfs)
else()
    add_subdirectory(${FATFS_LIB_DIR}/src build_fatfs)
endif()
if (TARGET no-OS-FatFS-SD-SDIO-SPI-RPi-Pico)
    set(FATFS_TARGET no-OS-FatFS-SD-SDIO-SPI-RPi-Pico)
elseif (TARGET FatFs_SPI)
    set(FATFS_TARGET FatFs_SPI)
else()
    message(FATAL_ERROR "Could not find the FatFS library target - check lib/.../src/CMakeLists.txt for the library name")
endif()

# ---- RunCPM ------------------------------------------------------------------------------
add_executable(runcpm
    src/main.cpp
    src/hw_config.c
)

target_include_directories(runcpm PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/runcpm
)

if (RUNCPM_CPM STREQUAL "2.2")
    set(_cpm3 0)
    set(_banks_default 1)
else()
    set(_cpm3 1)
    set(_banks_default 2)
endif()
if (NOT RUNCPM_BANKS)
    set(RUNCPM_BANKS ${_banks_default})
endif()
target_compile_definitions(runcpm PRIVATE
    RUNCPM_CPM3=${_cpm3}
    RUNCPM_BANKS=${RUNCPM_BANKS}
    RUNCPM_CPU=${RUNCPM_CPU}
    RUNCPM_PICO_SDK=1
    PICO_STACK_SIZE=0x1000
)
if (RUNCPM_Z80_IN_RAM)
    target_compile_definitions(runcpm PRIVATE RUNCPM_Z80_IN_RAM=1)
else()
    target_compile_definitions(runcpm PRIVATE RUNCPM_Z80_IN_RAM=0)
endif()
if (RUNCPM_SYS_KHZ)
    target_compile_definitions(runcpm PRIVATE RUNCPM_SYS_KHZ=${RUNCPM_SYS_KHZ})
    if (NOT RUNCPM_VREG)
        message(FATAL_ERROR "Set RUNCPM_VREG together with RUNCPM_SYS_KHZ")
    endif()
    target_compile_definitions(runcpm PRIVATE RUNCPM_VREG=${RUNCPM_VREG})
endif()

# the core is one translation unit of headers; these are harmless in the original code
target_compile_options(runcpm PRIVATE -Wno-unused-function -Wno-unused-variable -Wno-sign-compare $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>)

target_link_libraries(runcpm PRIVATE
    pico_stdlib
    hardware_adc
    hardware_pwm
    hardware_spi
    hardware_dma
    hardware_clocks
    hardware_vreg
    ${FATFS_TARGET}
)

if (RUNCPM_STDIO_USB)
    pico_enable_stdio_usb(runcpm 1)
    pico_enable_stdio_uart(runcpm 0)
else()
    pico_enable_stdio_usb(runcpm 0)
    pico_enable_stdio_uart(runcpm 1)
endif()

pico_add_extra_outputs(runcpm)
