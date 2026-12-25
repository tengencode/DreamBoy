file(GLOB UNIT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.c)
add_executable(unit_tests ${UNIT_SOURCES})
target_link_libraries(unit_tests PRIVATE gbacore gbcore nescore smscore snescore machine)
target_include_directories(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/core/src ${PROJECT_SOURCE_DIR}/core_gb/src
                           ${PROJECT_SOURCE_DIR}/core_nes/src
                           ${PROJECT_SOURCE_DIR}/core_sms/src ${PROJECT_SOURCE_DIR}/core_snes/src
                           ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(unit_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
add_test(NAME unit_tests COMMAND unit_tests)
# The user's own BIOS for the twin tests against the real BIOS (gitignored; those tests skip without it).
target_compile_definitions(unit_tests PRIVATE GBA_TEST_BIOS="${PROJECT_SOURCE_DIR}/tests/bios/gba_bios.bin")
# SingleStepTests for the SNES's processors, from tools/fetch_test_roms.py (gitignored; those tests skip without them).
target_compile_definitions(unit_tests PRIVATE SNES_SST_DIR="${PROJECT_SOURCE_DIR}/tests/roms/snes/sst")
# Our own test ROMs (committed), for the tests that run them whole; on a phone beside the program (dev.sh phone-unit).
if(ANDROID)
    target_compile_definitions(unit_tests PRIVATE OWN_ROMS_DIR="own_roms")
else()
    target_compile_definitions(unit_tests PRIVATE OWN_ROMS_DIR="${PROJECT_SOURCE_DIR}/tests/own_roms")
endif()

# The PC tools' button scripts (the key bits the machine layer is given).
target_sources(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/tools/common/key_script.c)
target_include_directories(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/tools/common)

# The Android platform layer's plain-C pieces are tested here too (they use no Android API).
set(PLATFORM_DIR ${PROJECT_SOURCE_DIR}/platform/android)
target_sources(unit_tests PRIVATE ${PLATFORM_DIR}/fit_rect.c ${PLATFORM_DIR}/frame_pacer.c ${PLATFORM_DIR}/triple_buffer.c)
target_include_directories(unit_tests PRIVATE ${PLATFORM_DIR})
find_package(Threads REQUIRED)
target_link_libraries(unit_tests PRIVATE Threads::Threads)
target_sources(unit_tests PRIVATE ${PLATFORM_DIR}/audio_ring.c ${PLATFORM_DIR}/rate_control.c)
target_sources(unit_tests PRIVATE ${PLATFORM_DIR}/resampler.c)
target_sources(unit_tests PRIVATE ${PLATFORM_DIR}/key_latch.c ${PLATFORM_DIR}/turbo.c)
target_sources(unit_tests PRIVATE ${PLATFORM_DIR}/save_file.c ${PLATFORM_DIR}/save_timer.c)

# RetroAchievements (milestone 14): rcheevos, the glue and its pretend server.
include(${PROJECT_SOURCE_DIR}/third_party/rcheevos.cmake)
target_link_libraries(unit_tests PRIVATE rcheevos)
target_sources(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/platform/ra/ra.c ${PROJECT_SOURCE_DIR}/platform/ra/ra_fake.c)
target_include_directories(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/platform/ra)
