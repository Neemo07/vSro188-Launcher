add_library(sro_replacer_core STATIC
    ReplacerTexts.h
    ReplacerUi.h
    ReplacerVersion.h
    ReplacerVersion.cpp
    ReplacePackage.h
    ReplacePackage.cpp
    ReplacerUpdate.h
    ReplacerUpdate.cpp
    ReplacerDlg.h
    ReplacerDlg.cpp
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

# Vendor resources for the merged Silkroad.exe: the updater/About dialogs
# renumbered to 1202/1200 and the About string block 300 (the launcher's own
# 100/102 and string block 7 would collide), extracted byte for byte by
# tools/re/extract_replacer_resources.py. Icons, version info and the manifest
# stay with the launcher's own resources.
if(MSVC)
    get_filename_component(_vc_tool_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(_cvtres "${_vc_tool_dir}/cvtres.exe")
    if(EXISTS "${_cvtres}")
        set(_res_obj "${CMAKE_CURRENT_BINARY_DIR}/Replacer.res.obj")
        add_custom_command(
            OUTPUT "${_res_obj}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}"
            COMMAND "${_cvtres}" /MACHINE:X64 /NOLOGO /OUT:Replacer.res.obj
                    "${CMAKE_CURRENT_SOURCE_DIR}/Replacer.res"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Replacer.res"
            COMMENT "Converting Replacer native resources"
            VERBATIM
        )
        add_custom_target(replacer_resources DEPENDS "${_res_obj}")
        set(REPLACER_RES_OBJ "${_res_obj}" CACHE INTERNAL "")
    endif()
endif()

