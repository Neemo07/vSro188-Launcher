add_executable(pk2tool_selftest pk2tool_selftest.cpp)

target_link_libraries(pk2tool_selftest PRIVATE sro_pk2tool_core)

target_compile_definitions(pk2tool_selftest PRIVATE
    "PK2TOOL_TEST_DLL=\"$<TARGET_FILE:GFXFileManager>\""
)

add_dependencies(pk2tool_selftest GFXFileManager)

add_test(NAME Pk2Tool_UnitTest COMMAND pk2tool_selftest)
