cmake_minimum_required(VERSION 3.20)
project(silkroad_launcher_x64 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

# Strict C++20 x64 ABI & pointer-truncation enforcement interface
add_library(sro_launcher_x64_strict_flags INTERFACE)
target_compile_definitions(sro_launcher_x64_strict_flags INTERFACE
    _WIN64
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    _AFXDLL
    WINVER=0x0601
    _WIN32_WINNT=0x0601
)
if(MSVC)
    target_compile_options(sro_launcher_x64_strict_flags INTERFACE
        /std:c++20
        /W4
        /permissive-
        /we4311
        /we4312
        /we4267
        /we4244
    )
endif()

# Built-in boundary: GFXFileManager statically linked into the native
# executables; the shared build serves only Studio/Python tools (beside
# themselves, never the game directory).
add_subdirectory(GFXFileManager_x64)

# Layer 0: zlib 1.1.4 (file-transfer decompression)
add_subdirectory(third_party/zlib-1.1.4)

# Replacer helper port (native tree: Silkroad/Replacer/app + tests). Added
# before the launcher layers: the merged Silkroad.exe links its resources.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Silkroad/Replacer/CMakeLists.txt")
    add_subdirectory(Silkroad/Replacer)
endif()

# Native layers wired strictly bottom-up
foreach(layer
    JMX_Library/bslib
    JMX_Library/clientframework/core
    JMX_Library/clientframework/clientnet
    Silkroad/Launcher/ui
    Silkroad/Launcher/app
)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${layer}/CMakeLists.txt")
        add_subdirectory("${layer}")
    endif()
endforeach()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Silkroad/Launcher/tests/CMakeLists.txt")
    add_subdirectory(Silkroad/Launcher/tests)
endif()

# PK2 launcher-entry editor (native port of tools/pk2/pk2_editor.py)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Silkroad/Pk2Tool/CMakeLists.txt")
    add_subdirectory(Silkroad/Pk2Tool)
endif()

# Client configuration editor (silkcfg.dat + SilkRoadGlobal.ini)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Silkroad/ConfigTool/CMakeLists.txt")
    add_subdirectory(Silkroad/ConfigTool)
endif()
