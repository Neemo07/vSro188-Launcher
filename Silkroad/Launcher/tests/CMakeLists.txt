# BSClientApp.cpp defines theApp and the snapshot worker the dialog calls; it
# lives in the Silkroad_x64 executable target, so the test compiles it too.
add_executable(launcher_selftest launcher_selftest.cpp
    ${CMAKE_SOURCE_DIR}/Silkroad/Launcher/app/BSClientApp.cpp)

target_link_libraries(launcher_selftest PRIVATE
    sro_launcher_app
    sro_launcher_clientnet
    sro_replacer_core
    sro_launcher_x64_strict_flags
)

# CFileTransMgr imports completed transfers through GFXFileManager.dll, so the
# transfer test needs the built DLL beside the test binary.
add_custom_command(TARGET launcher_selftest POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:GFXFileManager>
            $<TARGET_FILE_DIR:launcher_selftest>
)

add_test(NAME Launcher_UnitTest COMMAND launcher_selftest)
