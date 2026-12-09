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

add_test(NAME Launcher_UnitTest COMMAND launcher_selftest)
