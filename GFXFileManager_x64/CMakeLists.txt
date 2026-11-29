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

add_library(GFXFileManager SHARED
    ${GFX_FM_SOURCES}
    GFXFileManager.def
)

target_include_directories(GFXFileManager
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(GFXFileManager PRIVATE
    GFXFILEMANAGER_EXPORTS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if(WIN32)
    target_link_libraries(GFXFileManager PRIVATE user32 gdi32 advapi32 ws2_32)
    set_target_properties(GFXFileManager PROPERTIES
        PREFIX ""
        OUTPUT_NAME "GFXFileManager"
    )
endif()

if(MSVC)
    target_compile_options(GFXFileManager PRIVATE /W4 /permissive- /we4311 /we4312 /we4267 /we4244)
else()
    target_compile_options(GFXFileManager PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(test_gfx_fm tests/test_gfx_fm.cpp src/CBlowFish.cpp)
target_include_directories(test_gfx_fm PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(test_gfx_fm PRIVATE GFXFileManager)
target_compile_definitions(test_gfx_fm PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    target_compile_options(test_gfx_fm PRIVATE /W4 /permissive- /we4311 /we4312 /we4267 /we4244)
else()
    target_compile_options(test_gfx_fm PRIVATE -Wall -Wextra)
endif()
add_test(NAME GFXFileManager_UnitTest COMMAND test_gfx_fm)
