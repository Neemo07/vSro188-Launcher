add_library(sro_launcher_app STATIC
    StdAfx.h
    StdAfx.cpp
    Resource.h
    Managers.h
    Managers.cpp
    AssetBytes.h
    AssetBytes.cpp
    ConfigModel.h
    ConfigModel.cpp
    LaunchFrame.h
    LaunchFrame.cpp
    WebView2Host.h
    WebView2Host.cpp
    HTMLDrawer.h
    HTMLDrawer.cpp
    Dialogs.h
    Dialogs.cpp
    Replacer.h
    Replacer.cpp
    PatchResume.h
    PatchResume.cpp
    BSClientDlg.h
    BSClientDlg.cpp
    BSClientApp.h
    _app_module.cpp
)

target_include_directories(sro_launcher_app PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
)
target_include_directories(sro_launcher_app SYSTEM PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party/WebView2/include
)

target_link_libraries(sro_launcher_app PUBLIC
    sro_launcher_ui
    sro_launcher_clientnet
    sro_launcher_x64_strict_flags
)

target_link_libraries(sro_launcher_app PRIVATE comctl32 shell32 shlwapi ole32 oleaut32 version winmm ws2_32 gdi32 user32 advapi32)
target_link_libraries(sro_launcher_app PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party/WebView2/lib/x64/WebView2LoaderStatic.lib
)

if(MSVC)
    get_filename_component(_vc_tool_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(_cvtres "${_vc_tool_dir}/cvtres.exe")
    if(EXISTS "${_cvtres}")
        set(_res_obj "${CMAKE_CURRENT_BINARY_DIR}/Silkroad.res.obj")
        add_custom_command(
            OUTPUT "${_res_obj}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}"
            COMMAND "${_cvtres}" /MACHINE:X64 /NOLOGO /OUT:Silkroad.res.obj "${CMAKE_CURRENT_SOURCE_DIR}/Silkroad.res"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Silkroad.res"
            COMMENT "Converting launcher native resources"
            VERBATIM
        )
        add_custom_target(silkroad_resources DEPENDS "${_res_obj}")
    endif()
endif()

add_executable(Silkroad_x64 WIN32 BSClientApp.cpp)
set_target_properties(Silkroad_x64 PROPERTIES OUTPUT_NAME "Silkroad")
if(_res_obj)
    add_dependencies(Silkroad_x64 silkroad_resources)
    target_link_libraries(Silkroad_x64 PRIVATE "${_res_obj}")
endif()

target_include_directories(Silkroad_x64 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Silkroad_x64 PRIVATE
    sro_launcher_app
    sro_launcher_ui
    sro_launcher_clientnet
    sro_zlib
    comctl32 shell32 shlwapi ole32 oleaut32 version winmm ws2_32 gdi32 user32 advapi32
    sro_launcher_x64_strict_flags
)

if(MSVC)
    target_link_options(Silkroad_x64 PRIVATE
        "/MANIFEST:NO"
        "/MAP"
        "/WHOLEARCHIVE:sro_launcher_app.lib"
        "/WHOLEARCHIVE:sro_launcher_ui.lib"
        "/WHOLEARCHIVE:sro_launcher_clientnet.lib"
    )
endif()

add_custom_command(TARGET Silkroad_x64 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:GFXFileManager>
        $<TARGET_FILE_DIR:Silkroad_x64>
)

