cmake_minimum_required(VERSION 3.22)
project(gba_emulator LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(GBA_SANITIZE "Build host binaries with AddressSanitizer and UBSan" OFF)
if(GBA_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(core_common) # the rewind ring both cores share
add_subdirectory(core)
add_subdirectory(core_gb) # the Game Boy / Game Boy Color core (milestone 17)
add_subdirectory(core_nes) # the NES core (milestone 19)
add_subdirectory(core_sms) # the Master System, Game Gear and SG-1000 core (milestone 20)
add_subdirectory(core_snes) # the SNES core (milestone 21)
add_subdirectory(machine) # one layer over both cores

# The speed benchmark: on the PC with the other tools, for Android on its own (tools/dev.sh phone-bench).
option(GBA_BENCH_ONLY "Build only the core, gbabench and the unit tests (Android executables for the phone)" OFF)
if(GBA_BENCH_ONLY)
    add_subdirectory(tools/common)
    add_subdirectory(tools/bench)
    add_subdirectory(tests/unit) # the unit tests run on the phone too (tools/dev.sh phone-unit)
    return()
endif()

if(NOT ANDROID)
    enable_testing()
    add_subdirectory(tests/unit)
    # The game check tool's own tests (tools/game_check.py's pure parts), with the rest.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME game_check_tools COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_game_check.py)
        add_test(NAME public_scan_tools COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_public_scan.py)
        # core_nes/src/palette.c is what tools/gen_nes_palette.py writes, byte for byte.
        add_test(NAME nes_palette_table COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_nes_palette.py --check)
        # core_sms/src/palette.c is what tools/gen_sms_palette.py writes, byte for byte.
        add_test(NAME sms_palette_table COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_sms_palette.py --check)
        # core_snes/src/gauss.c is what tools/gen_snes_gauss.py writes, byte for byte.
        add_test(NAME snes_gauss_table COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_snes_gauss.py --check)
        # core_snes/src/dsp1_tables.c is what tools/gen_snes_dsp1_tables.py writes, byte for byte.
        add_test(NAME snes_dsp1_tables COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_snes_dsp1_tables.py --check)
    endif()
    add_subdirectory(tools/common)
    add_subdirectory(tools/testrunner)
    add_subdirectory(tools/bench)
    if(WIN32)
        add_subdirectory(tools/viewer)
    endif()

    # jsmolka/gba-tests ROMs, fetched by tools/fetch_test_roms.py; skipped when missing.
    # Each entry is name:result-register (the Thumb ROM keeps its result in r7).
    set(JSMOLKA_DIR ${PROJECT_SOURCE_DIR}/tests/roms/jsmolka)
    foreach(entry arm:12 thumb:7 memory:12 bios:12 sram:12 flash64:12 flash128:12 none:12)
        string(REPLACE ":" ";" parts "${entry}")
        list(GET parts 0 name)
        list(GET parts 1 reg)
        add_test(NAME jsmolka_${name} COMMAND testrunner ${JSMOLKA_DIR}/${name}.gba --result-reg ${reg})
        set_tests_properties(jsmolka_${name} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()

    # Our own test ROMs that report through r12 (0 = pass).
    foreach(name save_eeprom512 save_eeprom8k)
        add_test(NAME own_${name} COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/own_roms/${name}.gba --result-reg 12)
    endforeach()

    # A save state written by the build of 2026-10-05, before milestone 13's fixes: it must keep loading and
    # continue exactly (the second half of own_snd_mix), so players' saved states survive core changes.
    add_test(NAME oldstate_snd_mix
             COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/own_roms/snd_mix.gba
                     --load-state ${PROJECT_SOURCE_DIR}/tests/states/snd_mix_95.state --frames 95
                     --expect-hash 80a69197c1fb9325 --expect-audio-hash 7120fcf05baa3095)

    # Our own tilt cartridge (MBC7), steered by a key script: the ball right of the middle (through a save state),
    # below and left of it then above (through a rewind), and START writing the save chip (the square in the corner).
    # The level picture is in expected_frames.json like every other ROM's.
    set(GB_TILT ${PROJECT_SOURCE_DIR}/tests/own_roms/gb_tilt.gb)
    add_test(NAME own_gb_tilt_right
             COMMAND testrunner ${GB_TILT} --frames 60 --keys 5:TILT_RIGHT --state-at 30 --expect-hash 988e5ea9e0c147a5)
    add_test(NAME own_gb_tilt_down_left_then_up
             COMMAND testrunner ${GB_TILT} --frames 60 --keys 5:TILT_DOWN+TILT_LEFT,50:TILT_UP --rewind-at 40:5
                     --expect-hash 60c8ffd4e91d3ba5)
    add_test(NAME own_gb_tilt_saves
             COMMAND testrunner ${GB_TILT} --frames 60 --keys 5:START --state-at 30 --expect-hash e59526dba5898e25)

    # Our own NES demo on the European TV system, through a save state half-way (spec §5.6: a state keeps its timing).
    # Its NTSC picture and sound are in expected_frames.json.
    add_test(NAME own_nes_demo_pal_state
             COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/own_roms/nes_demo.nes --tv pal --state-at 100 --frames 200
                     --expect-hash 79db89acab059c83 --expect-audio-hash a7060e83da6d1a55)
    # A raw cheat holds the demo's seconds counter at $6000 (19a Task 13): the tone it picks changes, the picture not.
    add_test(NAME own_nes_demo_cheat
             COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/own_roms/nes_demo.nes --frames 200
                     --cheat ${PROJECT_SOURCE_DIR}/tests/own_roms/nes_demo_cheat.txt
                     --expect-hash ee384115fc1a31bf --expect-audio-hash 93583e08da126ab9)

    # Our own Master System demo (20a Task 12) on the European TV system through a save state half-way, on a Japanese
    # console (its region block), and twice on one save file (the seconds counter in the cartridge RAM carries on).
    # Its NTSC picture and sound, and the other own ROMs', are in expected_frames.json.
    set(SMS_DEMO ${PROJECT_SOURCE_DIR}/tests/own_roms/sms_demo.sms)
    add_test(NAME own_sms_demo_pal_state
             COMMAND testrunner ${SMS_DEMO} --tv pal --state-at 100 --frames 200
                     --expect-hash feafd7f6b4bb32c5 --expect-audio-hash 6596d71408f84a29)
    add_test(NAME own_sms_demo_japan
             COMMAND testrunner ${SMS_DEMO} --region japan --frames 200
                     --expect-hash adefbd8fc25242c5 --expect-audio-hash 3a8c0073c54adc59)
    add_test(NAME own_sms_demo_save
             COMMAND ${CMAKE_COMMAND} -DTR=$<TARGET_FILE:testrunner> -DROM=${SMS_DEMO}
                     -DSAVE=${CMAKE_CURRENT_BINARY_DIR}/own_sms_demo_save.sav -DFIRST=6f16fe3067e934b5
                     -DSECOND=51a15b50311ab3b5 -P ${PROJECT_SOURCE_DIR}/tests/sms_save_twice.cmake)
    # A raw cheat patches reads of the demo's seconds counter at $8000 (20a Task 13): the tone it picks stays, the
    # counter's colour (written as the read value + 1) does not change at frame 200.
    add_test(NAME own_sms_demo_cheat
             COMMAND testrunner ${SMS_DEMO} --frames 200 --cheat ${PROJECT_SOURCE_DIR}/tests/own_roms/sms_demo_cheat.txt
                     --expect-hash feafd7f6b4bb32c5 --expect-audio-hash d62aab1bc907ba21)

    # Our own SNES demo (21a Task 15) on the European TV system through a save state half-way (its PAL block green),
    # and twice on one save file (the seconds counter in the battery RAM carries on; the Sega script is generic).
    # Its NTSC picture and sound, and the other own SNES ROMs', are in expected_frames.json.
    set(SNES_DEMO ${PROJECT_SOURCE_DIR}/tests/own_roms/snes_demo.sfc)
    add_test(NAME own_snes_demo_pal_state
             COMMAND testrunner ${SNES_DEMO} --tv pal --state-at 100 --frames 200
                     --expect-hash e8d2b251d3f45685 --expect-audio-hash 6480f8f755b15985)
    add_test(NAME own_snes_demo_save
             COMMAND ${CMAKE_COMMAND} -DTR=$<TARGET_FILE:testrunner> -DROM=${SNES_DEMO}
                     -DSAVE=${CMAKE_CURRENT_BINARY_DIR}/own_snes_demo_save.srm -DFIRST=c32bc878fc16bf05
                     -DSECOND=c130def397959105 -P ${PROJECT_SOURCE_DIR}/tests/sms_save_twice.cmake)
    # Our own Super FX ROM (21b Task 6) twice on one save file: the boot counter in the GSU's battery RAM is the length
    # of a bar the GSU draws, so the second run's picture differs. Its picture is in expected_frames.json.
    add_test(NAME own_snes_superfx_save
             COMMAND ${CMAKE_COMMAND} -DTR=$<TARGET_FILE:testrunner> -DROM=${PROJECT_SOURCE_DIR}/tests/own_roms/snes_superfx.sfc
                     -DSAVE=${CMAKE_CURRENT_BINARY_DIR}/own_snes_superfx_save.srm -DFIRST=e92363c499fd4219
                     -DSECOND=a847a44f1733ce11 -P ${PROJECT_SOURCE_DIR}/tests/sms_save_twice.cmake)
    # Our own SA-1 ROM (21b Task 12) twice on one save file: the boot counter in the battery BW-RAM shows as eight
    # sprites, so the second run's picture differs. Its picture is in expected_frames.json.
    add_test(NAME own_snes_sa1_save
             COMMAND ${CMAKE_COMMAND} -DTR=$<TARGET_FILE:testrunner> -DROM=${PROJECT_SOURCE_DIR}/tests/own_roms/snes_sa1.sfc
                     -DSAVE=${CMAKE_CURRENT_BINARY_DIR}/own_snes_sa1_save.srm -DFIRST=9149c2267c4cdb0d
                     -DSECOND=0f1954ff0878620d -P ${PROJECT_SOURCE_DIR}/tests/sms_save_twice.cmake)
    # With a made-up raw cheat (21a Task 17): a read patch holds the seconds counter in the battery RAM at $2A.
    add_test(NAME own_snes_demo_cheat
             COMMAND testrunner ${SNES_DEMO} --frames 200 --cheat ${PROJECT_SOURCE_DIR}/tests/own_roms/snes_demo_cheat.txt
                     --expect-hash 38b4d02b339ddd05 --expect-audio-hash e7c6a4ed611cff5d)

    # Approved frame fingerprints; each runs a ROM for N frames and compares the picture hash.
    set(FRAMES_FILE ${PROJECT_SOURCE_DIR}/tests/expected_frames.json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FRAMES_FILE})
    file(READ ${FRAMES_FILE} FRAMES_JSON)
    string(JSON frame_count LENGTH "${FRAMES_JSON}" frames)
    if(frame_count GREATER 0)
        math(EXPR last_frame "${frame_count} - 1")
        foreach(i RANGE ${last_frame})
            string(JSON f_name GET "${FRAMES_JSON}" frames ${i} name)
            string(JSON f_rom GET "${FRAMES_JSON}" frames ${i} rom)
            string(JSON f_frames GET "${FRAMES_JSON}" frames ${i} frames)
            string(JSON f_hash GET "${FRAMES_JSON}" frames ${i} hash)
            string(JSON f_audio ERROR_VARIABLE audio_missing GET "${FRAMES_JSON}" frames ${i} audio)
            set(audio_args)
            if(NOT audio_missing)
                set(audio_args --expect-audio-hash ${f_audio})
            endif()
            add_test(NAME frame_${f_name}
                     COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/roms/${f_rom} --frames ${f_frames}
                             --expect-hash ${f_hash} ${audio_args})
            set_tests_properties(frame_${f_name} PROPERTIES SKIP_RETURN_CODE 77)
            # The same run through a save state: half-way it continues in a brand-new machine.
            math(EXPR f_half "${f_frames} / 2")
            if(f_half LESS 1)
                set(f_half 1)
            endif()
            add_test(NAME state_${f_name}
                     COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/roms/${f_rom} --frames ${f_frames}
                             --state-at ${f_half} --expect-hash ${f_hash} ${audio_args})
            set_tests_properties(state_${f_name} PROPERTIES SKIP_RETURN_CODE 77)
            # And through rewind (a snapshot every 4 frames): at two thirds (short runs: the last frame but one),
            # step back half of the snapshots so far, at least 2 - so every run unpacks at least one difference.
            math(EXPR f_rewind_at "${f_frames} * 2 / 3")
            if(f_rewind_at LESS 9)
                math(EXPR f_rewind_at "${f_frames} - 1")
            endif()
            math(EXPR f_rewind_steps "${f_rewind_at} / 4 / 2")
            if(f_rewind_steps LESS 2)
                set(f_rewind_steps 2)
            endif()
            add_test(NAME rewind_${f_name}
                     COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/roms/${f_rom} --frames ${f_frames}
                             --rewind-at ${f_rewind_at}:${f_rewind_steps} --expect-hash ${f_hash} ${audio_args})
            set_tests_properties(rewind_${f_name} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
    endif()

    # Game Boy / Game Boy Color test ROMs (tests/roms/gb/, fetched by tools/fetch_test_roms.py): tests/gb_tests.json
    # lists each ROM and how it reports - "serial" / "memtext" (the text to find, default "Passed") or "mooneye".
    set(GB_TESTS_FILE ${PROJECT_SOURCE_DIR}/tests/gb_tests.json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GB_TESTS_FILE})
    file(READ ${GB_TESTS_FILE} GB_TESTS_JSON)
    string(JSON gb_count LENGTH "${GB_TESTS_JSON}" tests)
    if(gb_count GREATER 0)
        math(EXPR last_gb "${gb_count} - 1")
        foreach(i RANGE ${last_gb})
            string(JSON g_name GET "${GB_TESTS_JSON}" tests ${i} name)
            string(JSON g_rom GET "${GB_TESTS_JSON}" tests ${i} rom)
            string(JSON g_mode GET "${GB_TESTS_JSON}" tests ${i} mode)
            string(JSON g_expect ERROR_VARIABLE no_expect GET "${GB_TESTS_JSON}" tests ${i} expect)
            if(no_expect)
                set(g_expect Passed)
            endif()
            string(JSON g_frames ERROR_VARIABLE no_frames GET "${GB_TESTS_JSON}" tests ${i} frames)
            if(no_frames)
                set(g_frames 2400)
            endif()
            if(g_mode STREQUAL "mooneye")
                set(g_args --gb-mooneye)
            else()
                set(g_args --gb-${g_mode} ${g_expect})
            endif()
            add_test(NAME gb_${g_name}
                     COMMAND testrunner "${PROJECT_SOURCE_DIR}/tests/roms/gb/${g_rom}" ${g_args} --frames ${g_frames})
            set_tests_properties(gb_${g_name} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
    endif()

    # NES test ROMs (tests/roms/nes/, fetched by tools/fetch_test_roms.py): tests/nes_tests.json lists each ROM and how
    # it reports - "log" (nestest's CPU log, "log": its file), "memtext" (blargg's text at $6000; "expect", default
    # "Passed") or "hash" (the picture after "frames"); "tv" (auto / ntsc / pal) is optional.
    set(NES_TESTS_FILE ${PROJECT_SOURCE_DIR}/tests/nes_tests.json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NES_TESTS_FILE})
    file(READ ${NES_TESTS_FILE} NES_TESTS_JSON)
    string(JSON nes_count LENGTH "${NES_TESTS_JSON}" tests)
    if(nes_count GREATER 0)
        math(EXPR last_nes "${nes_count} - 1")
        set(NES_DIR ${PROJECT_SOURCE_DIR}/tests/roms/nes)
        foreach(i RANGE ${last_nes})
            string(JSON n_name GET "${NES_TESTS_JSON}" tests ${i} name)
            string(JSON n_rom GET "${NES_TESTS_JSON}" tests ${i} rom)
            string(JSON n_mode GET "${NES_TESTS_JSON}" tests ${i} mode)
            string(JSON n_frames ERROR_VARIABLE no_frames GET "${NES_TESTS_JSON}" tests ${i} frames)
            if(no_frames)
                set(n_frames 2400)
            endif()
            if(n_mode STREQUAL "log")
                string(JSON n_log GET "${NES_TESTS_JSON}" tests ${i} log)
                set(n_args --nes-log "${NES_DIR}/${n_log}")
            elseif(n_mode STREQUAL "memtext")
                string(JSON n_expect ERROR_VARIABLE no_expect GET "${NES_TESTS_JSON}" tests ${i} expect)
                if(no_expect)
                    set(n_expect Passed)
                endif()
                set(n_args --nes-memtext ${n_expect} --frames ${n_frames})
            else()
                string(JSON n_hash GET "${NES_TESTS_JSON}" tests ${i} hash)
                set(n_args --frames ${n_frames} --expect-hash ${n_hash})
            endif()
            string(JSON n_tv ERROR_VARIABLE no_tv GET "${NES_TESTS_JSON}" tests ${i} tv)
            if(NOT no_tv)
                list(APPEND n_args --tv ${n_tv})
            endif()
            add_test(NAME nes_${n_name} COMMAND testrunner "${NES_DIR}/${n_rom}" ${n_args})
            set_tests_properties(nes_${n_name} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
    endif()

    # Master System, Game Gear and SG-1000 test ROMs (tests/roms/sms/, fetched by tools/fetch_test_roms.py):
    # tests/sms_tests.json lists each ROM and how it reports - "sramtext" (ZEXALL's text in the cartridge RAM;
    # "expect") or "hash" (the picture after "frames"); "tv", "region", "console" and "keys" (a button script) are
    # optional; "slow": true runs it only in the optimised build (tools/dev.sh test runs those from build/release,
    # label "slow").
    set(SMS_TESTS_FILE ${PROJECT_SOURCE_DIR}/tests/sms_tests.json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SMS_TESTS_FILE})
    file(READ ${SMS_TESTS_FILE} SMS_TESTS_JSON)
    string(JSON sms_count LENGTH "${SMS_TESTS_JSON}" tests)
    if(sms_count GREATER 0)
        math(EXPR last_sms "${sms_count} - 1")
        set(SMS_DIR ${PROJECT_SOURCE_DIR}/tests/roms/sms)
        foreach(i RANGE ${last_sms})
            string(JSON s_name GET "${SMS_TESTS_JSON}" tests ${i} name)
            string(JSON s_rom GET "${SMS_TESTS_JSON}" tests ${i} rom)
            string(JSON s_mode GET "${SMS_TESTS_JSON}" tests ${i} mode)
            string(JSON s_frames ERROR_VARIABLE no_frames GET "${SMS_TESTS_JSON}" tests ${i} frames)
            if(no_frames)
                set(s_frames 600)
            endif()
            if(s_mode STREQUAL "sramtext")
                string(JSON s_expect GET "${SMS_TESTS_JSON}" tests ${i} expect)
                set(s_args --sms-sramtext ${s_expect} --frames ${s_frames})
            else()
                string(JSON s_hash GET "${SMS_TESTS_JSON}" tests ${i} hash)
                set(s_args --frames ${s_frames} --expect-hash ${s_hash})
            endif()
            foreach(opt tv region console keys)
                string(JSON s_opt ERROR_VARIABLE no_opt GET "${SMS_TESTS_JSON}" tests ${i} ${opt})
                if(NOT no_opt)
                    list(APPEND s_args --${opt} ${s_opt})
                endif()
            endforeach()
            add_test(NAME sms_${s_name} COMMAND testrunner "${SMS_DIR}/${s_rom}" ${s_args})
            set_tests_properties(sms_${s_name} PROPERTIES SKIP_RETURN_CODE 77)
            string(JSON s_slow ERROR_VARIABLE no_slow GET "${SMS_TESTS_JSON}" tests ${i} slow)
            if(NOT no_slow AND s_slow)
                set_tests_properties(sms_${s_name} PROPERTIES LABELS slow TIMEOUT 3600)
            endif()
        endforeach()
    endif()

    # SNES test ROMs (tests/roms/snes/, fetched by tools/fetch_test_roms.py): tests/snes_tests.json lists each ROM and
    # how it reports - "screentext" (BG1's text; "expect", "text_base" default 0) or "hash" (the picture after
    # "frames", default 600; "audio": the sound's hash too); "tv" (auto / ntsc / pal) and "keys" (a button script) are
    # optional; "slow": true runs it only in the optimised build (label "slow").
    set(SNES_TESTS_FILE ${PROJECT_SOURCE_DIR}/tests/snes_tests.json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SNES_TESTS_FILE})
    file(READ ${SNES_TESTS_FILE} SNES_TESTS_JSON)
    string(JSON snes_count LENGTH "${SNES_TESTS_JSON}" tests)
    if(snes_count GREATER 0)
        math(EXPR last_snes "${snes_count} - 1")
        set(SNES_DIR ${PROJECT_SOURCE_DIR}/tests/roms/snes)
        foreach(i RANGE ${last_snes})
            string(JSON x_name GET "${SNES_TESTS_JSON}" tests ${i} name)
            string(JSON x_rom GET "${SNES_TESTS_JSON}" tests ${i} rom)
            string(JSON x_mode GET "${SNES_TESTS_JSON}" tests ${i} mode)
            string(JSON x_frames ERROR_VARIABLE no_frames GET "${SNES_TESTS_JSON}" tests ${i} frames)
            if(no_frames)
                set(x_frames 600)
            endif()
            if(x_mode STREQUAL "screentext")
                string(JSON x_expect GET "${SNES_TESTS_JSON}" tests ${i} expect)
                set(x_args --snes-screentext ${x_expect} --frames ${x_frames})
                string(JSON x_base ERROR_VARIABLE no_base GET "${SNES_TESTS_JSON}" tests ${i} text_base)
                if(NOT no_base)
                    list(APPEND x_args --text-base ${x_base})
                endif()
            else()
                string(JSON x_hash GET "${SNES_TESTS_JSON}" tests ${i} hash)
                set(x_args --frames ${x_frames} --expect-hash ${x_hash})
                string(JSON x_audio ERROR_VARIABLE no_audio GET "${SNES_TESTS_JSON}" tests ${i} audio)
                if(NOT no_audio)
                    list(APPEND x_args --expect-audio-hash ${x_audio})
                endif()
            endif()
            foreach(opt tv keys)
                string(JSON x_opt ERROR_VARIABLE no_opt GET "${SNES_TESTS_JSON}" tests ${i} ${opt})
                if(NOT no_opt)
                    list(APPEND x_args --${opt} ${x_opt})
                endif()
            endforeach()
            add_test(NAME snes_${x_name} COMMAND testrunner "${SNES_DIR}/${x_rom}" ${x_args})
            set_tests_properties(snes_${x_name} PROPERTIES SKIP_RETURN_CODE 77)
            string(JSON x_slow ERROR_VARIABLE no_slow GET "${SNES_TESTS_JSON}" tests ${i} slow)
            if(NOT no_slow AND x_slow)
                set_tests_properties(snes_${x_name} PROPERTIES LABELS slow TIMEOUT 3600)
            endif()
        endforeach()
    endif()

    # mGBA test suite (tests/roms/mgba/suite.gba): each group must reach its minimum score.
    set(SUITE_FILE ${PROJECT_SOURCE_DIR}/tests/suite_targets.json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SUITE_FILE})
    file(READ ${SUITE_FILE} SUITE_JSON)
    string(JSON suite_count LENGTH "${SUITE_JSON}" groups)
    math(EXPR last_group "${suite_count} - 1")
    foreach(i RANGE ${last_group})
        string(JSON s_group MEMBER "${SUITE_JSON}" groups ${i})
        string(JSON s_min GET "${SUITE_JSON}" groups ${s_group})
        add_test(NAME mgba_suite_${s_group}
                 COMMAND testrunner ${PROJECT_SOURCE_DIR}/tests/roms/mgba/suite.gba --suite ${s_group} --suite-min ${s_min})
        set_tests_properties(mgba_suite_${s_group} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
endif()
