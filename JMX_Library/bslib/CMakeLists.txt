add_library(sro_launcher_bslib STATIC
    BSLibDebug.h
    BSLibDebug.cpp
    AvlTree.h
    ClassLink.h
    ObjectList.h
    Singleton.h
)

target_include_directories(sro_launcher_bslib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(sro_launcher_bslib PUBLIC sro_launcher_x64_strict_flags)
