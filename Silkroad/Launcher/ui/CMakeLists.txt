add_library(sro_launcher_ui STATIC
    DIB.h
    DIB.cpp
    LauncherControls.h
    LauncherControls.cpp
)

target_include_directories(sro_launcher_ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(sro_launcher_ui PUBLIC
    sro_launcher_clientnet
    sro_launcher_x64_strict_flags
)

target_link_libraries(sro_launcher_ui PRIVATE comctl32 gdi32 user32 msimg32 ole32 windowscodecs)
