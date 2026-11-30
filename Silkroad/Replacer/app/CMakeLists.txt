add_library(sro_replacer_core STATIC
    ReplacerTexts.h
    ReplacerUi.h
    ReplacerVersion.h
    ReplacerVersion.cpp
    ReplacePackage.h
    ReplacePackage.cpp
    ReplacerUpdate.h
    ReplacerUpdate.cpp
)

target_include_directories(sro_replacer_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/GFXFileManager_x64/include
)

target_link_libraries(sro_replacer_core PUBLIC
    sro_launcher_clientnet
    sro_launcher_x64_strict_flags
)

target_link_libraries(sro_replacer_core PRIVATE user32)

add_executable(Replacer_x64 WIN32
    Replacer.cpp
    ReplacerDlg.h
    ReplacerDlg.cpp
)
set_target_properties(Replacer_x64 PROPERTIES OUTPUT_NAME "Replacer")

target_link_libraries(Replacer_x64 PRIVATE
    sro_replacer_core
    comctl32
    user32
)
