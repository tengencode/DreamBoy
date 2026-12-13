# The Master System, Game Gear and SG-1000 core (milestone 20): plain C11, depends only on libc.
file(GLOB SMSCORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
add_library(smscore STATIC ${SMSCORE_SOURCES})
target_include_directories(smscore PUBLIC include PRIVATE src)
target_link_libraries(smscore PUBLIC corecommon) # the rewind ring the cores share
target_compile_options(smscore PRIVATE -Wall -Wextra -Wno-unused-parameter)
# The CPU loop, the bus and the chips live in different files: optimised builds let the compiler inline across them.
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT SMSCORE_IPO OUTPUT SMSCORE_IPO_WHY LANGUAGES C)
    if(SMSCORE_IPO)
        set_property(TARGET smscore PROPERTY INTERPROCEDURAL_OPTIMIZATION ON)
    endif()
endif()
