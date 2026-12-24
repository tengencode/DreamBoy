# The NES core (milestone 19): plain C11, depends only on libc.
file(GLOB NESCORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
add_library(nescore STATIC ${NESCORE_SOURCES})
target_include_directories(nescore PUBLIC include PRIVATE src)
target_link_libraries(nescore PUBLIC corecommon) # the rewind ring the cores share
target_compile_options(nescore PRIVATE -Wall -Wextra -Wno-unused-parameter)
# arm64 would join a multiply and an add into one instruction that rounds once: other sound than on the PC.
target_compile_options(nescore PRIVATE -ffp-contract=off)
# Every CPU cycle passes through nes_tick into the picture, sound and cartridge files: optimised builds let the
# compiler inline across them (as the Android build does for everything).
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT NESCORE_IPO OUTPUT NESCORE_IPO_WHY LANGUAGES C)
    if(NESCORE_IPO)
        set_property(TARGET nescore PROPERTY INTERPROCEDURAL_OPTIMIZATION ON)
    endif()
endif()
