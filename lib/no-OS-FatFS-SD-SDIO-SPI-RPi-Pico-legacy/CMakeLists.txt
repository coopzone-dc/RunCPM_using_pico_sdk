add_library(FatFs_SPI INTERFACE)

target_compile_definitions(FatFs_SPI INTERFACE
    PICO_MAX_SHARED_IRQ_HANDLERS=8u
)
target_compile_options(FatFs_SPI INTERFACE -ffile-prefix-map=${CMAKE_CURRENT_LIST_DIR}=)

target_sources(FatFs_SPI INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/ff15/source/ff.c
    ${CMAKE_CURRENT_LIST_DIR}/ff15/source/ffsystem.c
    ${CMAKE_CURRENT_LIST_DIR}/ff15/source/ffunicode.c
    ${CMAKE_CURRENT_LIST_DIR}/sd_driver/sd_card.c
    ${CMAKE_CURRENT_LIST_DIR}/sd_driver/SPI/crc.c
    ${CMAKE_CURRENT_LIST_DIR}/sd_driver/SPI/sd_spi.c
    ${CMAKE_CURRENT_LIST_DIR}/sd_driver/SPI/sd_card_spi.c
    ${CMAKE_CURRENT_LIST_DIR}/sd_driver/SPI/spi.c
    ${CMAKE_CURRENT_LIST_DIR}/source/f_util.c
    ${CMAKE_CURRENT_LIST_DIR}/source/ff_stdio.c
    ${CMAKE_CURRENT_LIST_DIR}/source/glue.c
    ${CMAKE_CURRENT_LIST_DIR}/source/my_debug.c
    ${CMAKE_CURRENT_LIST_DIR}/source/util.c
)
if (PICO_BOARD STREQUAL "pico2")
    # RP2350 does not provide the RP2040 hardware RTC used by upstream v1.1.1.
    target_sources(FatFs_SPI INTERFACE ${CMAKE_CURRENT_LIST_DIR}/source/rtc_pico2.c)
else()
    target_sources(FatFs_SPI INTERFACE ${CMAKE_CURRENT_LIST_DIR}/source/rtc.c)
endif()
target_include_directories(FatFs_SPI INTERFACE
    ff15/source
    sd_driver
    tests
    include
)
target_link_libraries(FatFs_SPI INTERFACE
    hardware_dma
    hardware_pio
    hardware_spi
    pico_stdlib
    cmsis_core
)
if (PICO_BOARD STREQUAL "pico2")
    # RP2350 has no hardware_rtc target; rtc_pico2.c uses a fixed FAT timestamp.
else()
    target_link_libraries(FatFs_SPI INTERFACE hardware_rtc)
endif()
