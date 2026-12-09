add_executable(pk2tool_selftest pk2tool_selftest.cpp)

target_link_libraries(pk2tool_selftest PRIVATE sro_pk2tool_core)

add_test(NAME Pk2Tool_UnitTest COMMAND pk2tool_selftest)
