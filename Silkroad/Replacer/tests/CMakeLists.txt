add_executable(replacer_selftest replacer_selftest.cpp)

target_link_libraries(replacer_selftest PRIVATE
    sro_replacer_core
    GFXFileManager
)

add_custom_command(TARGET replacer_selftest POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:GFXFileManager>
            $<TARGET_FILE_DIR:replacer_selftest>
)

add_test(NAME Replacer_UnitTest COMMAND replacer_selftest)

# verify_replacer_port.py installs this as <client>\Silkroad.exe and reads the
# marker it writes when the helper relaunches the launcher.
add_executable(replacer_launch_stub WIN32 launch_stub.cpp)
target_link_libraries(replacer_launch_stub PRIVATE sro_launcher_x64_strict_flags)

