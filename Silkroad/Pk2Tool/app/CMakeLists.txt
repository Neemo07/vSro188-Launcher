add_library(sro_pk2tool_core STATIC
    Pk2Archive.h
    Pk2Archive.cpp
    Pk2Rebuild.h
    Pk2Rebuild.cpp
    LauncherEntries.h
    LauncherEntries.cpp
    EditorWindow.h
    EditorWindow.cpp
)

target_include_directories(sro_pk2tool_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/GFXFileManager_x64/include
)

target_link_libraries(sro_pk2tool_core PUBLIC
    sro_launcher_clientnet
    sro_launcher_x64_strict_flags
    comdlg32
    user32
    gdi32
)

add_executable(PK2ipinput main.cpp)
target_link_libraries(PK2ipinput PRIVATE sro_pk2tool_core)

# GUI subsystem: double-clicking the editor must not open a console window.
# main() stays the entry point; mainCRTStartup calls it, and --dump/--restore
# print through an attached parent console or an inherited pipe.
set_target_properties(PK2ipinput PROPERTIES
    WIN32_EXECUTABLE TRUE
    LINK_FLAGS "/ENTRY:mainCRTStartup"
)

