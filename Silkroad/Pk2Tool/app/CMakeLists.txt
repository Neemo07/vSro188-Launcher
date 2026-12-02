add_library(sro_pk2tool_core STATIC
    Pk2Archive.h
    Pk2Archive.cpp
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

add_executable(Pk2Editor main.cpp)
target_link_libraries(Pk2Editor PRIVATE sro_pk2tool_core)
add_dependencies(Pk2Editor GFXFileManager)

# The editor loads the shipped interface at run time; keep a copy beside it so
# --dump/--restore work on archives outside a client folder.
add_custom_command(TARGET Pk2Editor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:GFXFileManager>
        $<TARGET_FILE_DIR:Pk2Editor>/GFXFileManager.dll
)
