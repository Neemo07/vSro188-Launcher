add_library(sro_zlib STATIC
    zlib.h
    zlib.c
)

set_source_files_properties(zlib.c PROPERTIES LANGUAGE CXX)

target_include_directories(sro_zlib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(sro_zlib PUBLIC sro_launcher_x64_strict_flags)
