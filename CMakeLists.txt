cmake_minimum_required(VERSION 3.24)
project(Hearthenchant VERSION 0.1.20 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- CommonLibSSE-NG (git submodule: alandtse/CommonLibSSE-NG v15.7.3, as Skyrim Yacht): one DLL for SE 1.5.97, AE and
# 1.7.x (the new Address Library format)
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/CommonLibSSE-NG EXCLUDE_FROM_ALL)
include(extern/CommonLibSSE-NG/cmake/CommonLibSSE.cmake)

find_package(imgui CONFIG REQUIRED)

add_commonlibsse_plugin(${PROJECT_NAME}
    AUTHOR "evodube"
    USE_ADDRESS_LIBRARY
    SOURCES src/plugin/main.cpp src/plugin/Config.cpp src/plugin/Overlay.cpp src/plugin/Scene.cpp src/plugin/Enchant.cpp src/plugin/GameSound.cpp
            src/plugin/Audio.cpp src/plugin/Menu.cpp src/plugin/SteamOverlay.cpp src/plugin/Render3D.cpp src/plugin/Ui.cpp src/plugin/Lang.cpp
            src/sim/Rune.cpp)

target_include_directories(${PROJECT_NAME} PRIVATE src/plugin extern/SKSEMenuFramework)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/plugin/PCH.h)
target_compile_definitions(${PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(${PROJECT_NAME} PRIVATE imgui::imgui d3d11 dxgi d3dcompiler ole32)

if (MSVC)
    # /EHa: a crash caught by one of our __try blocks still runs the destructors on the way out, so a held lock is let go
    # and the game's graphics state (saved on the stack while the lab draws) is put back. With the default /EHsc they
    # were skipped: the enchanter's lock stayed held and closing it threw "resource deadlock would occur".
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8 /permissive- /Zc:preprocessor /EHa)
    target_link_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:Release>:/DEBUG:FULL;/OPT:REF;/OPT:ICF>")
    # the enchanting's rules are plain C++ with no PCH of their own
    set_source_files_properties(src/sim/Rune.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endif()
