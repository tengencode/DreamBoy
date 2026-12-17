# The SNES core (milestone 21): plain C11, depends only on libc and core_common.
file(GLOB SNESCORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
add_library(snescore STATIC ${SNESCORE_SOURCES})
target_include_directories(snescore PUBLIC include PRIVATE src)
target_link_libraries(snescore PUBLIC corecommon) # the rewind ring the cores share
target_compile_options(snescore PRIVATE -Wall -Wextra -Wno-unused-parameter)
# The CPU loop, the bus and the chips live in different files: optimised builds let the compiler inline across them.
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT SNESCORE_IPO OUTPUT SNESCORE_IPO_WHY LANGUAGES C)
    if(SNESCORE_IPO)
        set_property(TARGET snescore PROPERTY INTERPROCEDURAL_OPTIMIZATION ON)
    endif()
endif()
