add_library(sro_configtool_core STATIC
    ConfigCodec.h
    ConfigCodec.cpp
    FileUtil.h
    FileUtil.cpp
    GlobalIni.h
    GlobalIni.cpp
)

target_include_directories(sro_configtool_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(sro_configtool_core PUBLIC sro_launcher_x64_strict_flags)

add_executable(SroCfg
    main.cpp
    ConfigWindow.h
    ConfigWindow.cpp
)

target_link_libraries(SroCfg PRIVATE
    sro_configtool_core
    comdlg32
    shell32
    ole32
    user32
    gdi32
)

# GUI subsystem: double-clicking opens only the window.  main() stays the entry
# point, so --dump/--restore can still print through an attached console or pipe.
set_target_properties(SroCfg PROPERTIES
    WIN32_EXECUTABLE TRUE
    LINK_FLAGS "/ENTRY:mainCRTStartup"
)
