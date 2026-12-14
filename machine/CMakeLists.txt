# The layer over the cores (milestone 17; the NES from milestone 19): what the tools and the app call.
add_library(machine STATIC machine.c)
target_include_directories(machine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(machine PRIVATE -Wall -Wextra)
target_link_libraries(machine PUBLIC gbacore gbcore nescore smscore)
