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

# Vendor resources (dialog 100/102, string table 7, icon group 129) extracted
# byte for byte by tools/re/extract_replacer_resources.py.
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
    endif()
endif()

add_executable(Replacer_x64 WIN32
    Replacer.cpp
    ReplacerDlg.h
    ReplacerDlg.cpp
)
set_target_properties(Replacer_x64 PROPERTIES OUTPUT_NAME "Replacer")
if(_res_obj)
    add_dependencies(Replacer_x64 replacer_resources)
    target_link_libraries(Replacer_x64 PRIVATE "${_res_obj}")
    # The extracted .res already carries the native manifest slot; keep the
    # linker from generating a second .rsrc section (LNK4078).
    target_link_options(Replacer_x64 PRIVATE "/MANIFEST:NO")
endif()

target_link_libraries(Replacer_x64 PRIVATE
    sro_replacer_core
    comctl32
    user32
)
