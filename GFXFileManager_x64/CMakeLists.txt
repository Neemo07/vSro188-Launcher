cmake_minimum_required(VERSION 3.20)
project(GFXFileManager VERSION 1.0.7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GFX_FM_SOURCES
    src/DllMain.cpp
    src/IFileManager.cpp
    src/CBlowFish.cpp
    src/CPFileManager.cpp
    src/CWFileManager.cpp
    src/CNFileManager.cpp
    src/CFMFile.cpp
    src/JMDataSafe/IIO.cpp
    src/JMDataSafe/MsgStreamBuffer.cpp
    src/JMDataSafe/CStringProcess.cpp
    src/JMDataSafe/INetEngine.cpp
    src/JMDataSafe/CDataSafeBody.cpp
)

function(gfx_fm_common target)
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_compile_definitions(${target} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
    )
    if(WIN32)
        target_link_libraries(${target} PRIVATE user32 gdi32 advapi32 ws2_32)
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /we4311 /we4312 /we4267 /we4244)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# Built-in build: statically linked into the launcher, replacer phase,
# PK2ipinput and the test binaries, which then need no GFXFileManager.dll
# beside them (and none in the game directory). GFX_FM_STATIC switches the
# API header off dllimport for every consumer of this target.
add_library(GFXFileManager STATIC ${GFX_FM_SOURCES})
gfx_fm_common(GFXFileManager)
target_compile_definitions(GFXFileManager PUBLIC GFX_FM_STATIC)

# Shared build: the same sources as GFXFileManager.dll, still produced for
# the .NET LauncherStudio (P/Invoke by name) and the Python tools/verifiers,
# which load a copy beside themselves. Native executables never use it.
# The import library goes to its own directory so it cannot overwrite the
# static GFXFileManager.lib of the same name.
add_library(GFXFileManagerDll SHARED
    ${GFX_FM_SOURCES}
    GFXFileManager.def
)
gfx_fm_common(GFXFileManagerDll)
target_compile_definitions(GFXFileManagerDll PRIVATE GFXFILEMANAGER_EXPORTS)
if(WIN32)
    set_target_properties(GFXFileManagerDll PROPERTIES
        PREFIX ""
        OUTPUT_NAME "GFXFileManager"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/importlib"
    )
endif()

enable_testing()
add_executable(test_gfx_fm tests/test_gfx_fm.cpp)
target_include_directories(test_gfx_fm PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(test_gfx_fm PRIVATE GFXFileManager)
target_compile_definitions(test_gfx_fm PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    target_compile_options(test_gfx_fm PRIVATE /W4 /permissive- /we4311 /we4312 /we4267 /we4244)
else()
    target_compile_options(test_gfx_fm PRIVATE -Wall -Wextra)
endif()
add_test(NAME GFXFileManager_UnitTest COMMAND test_gfx_fm)
