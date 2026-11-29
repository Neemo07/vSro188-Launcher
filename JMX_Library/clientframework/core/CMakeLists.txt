add_library(sro_launcher_core STATIC
    SynchObject.h
    SynchObject.cpp
    Que.h
    ServiceObject.h
    ServiceObject.cpp
)

target_include_directories(sro_launcher_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(sro_launcher_core PUBLIC
    sro_launcher_bslib
    sro_launcher_x64_strict_flags
)
