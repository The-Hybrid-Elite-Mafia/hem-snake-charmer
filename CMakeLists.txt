# HEM Snake Charmer: VST3 + standalone. Windows x64, Visual Studio 2022, C++23. GPLv3.
cmake_minimum_required(VERSION 3.28)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" HSC_VERSION)
string(STRIP "${HSC_VERSION}" HSC_VERSION)
set(CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "" FORCE)
project(HEMSnakeCharmer VERSION ${HSC_VERSION} LANGUAGES C CXX RC)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # nothing extra to install on the PC

include(FetchContent)

# ---- The Hybrid Core (GPLv3), read only, pinned to one exact commit ----
set(HC_BUILD_APPS OFF CACHE BOOL "" FORCE)
set(HC_WITH_ASIO ON CACHE BOOL "" FORCE)
set(HC_REQUIRE_ASIO_SDK ON CACHE BOOL "" FORCE)      # HC_ASIO_SDK_DIR says where tools/fetch-asio-sdk.ps1 put it
FetchContent_Declare(hybridcore
    GIT_REPOSITORY https://github.com/The-Hybrid-Elite-Mafia/HybridCore.git
    GIT_TAG        162a09d6480c9a5a8f1649366981bdba9a62f9cc
    GIT_PROGRESS   FALSE)
FetchContent_MakeAvailable(hybridcore)

# ---- Steinberg VST3 SDK (C++17 code), fetched, never committed ----
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES  OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT        OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK           OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR            ON  CACHE BOOL "" FORCE)
set(SMTG_USE_STATIC_CRT               ON  CACHE BOOL "" FORCE)
set(CMAKE_CXX_STANDARD 17)
FetchContent_Declare(vst3sdk
    GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
    GIT_TAG        v3.8.1_build_84
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES base cmake pluginterfaces public.sdk
    GIT_PROGRESS   FALSE)
FetchContent_MakeAvailable(vst3sdk)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(HSC_FONTS "${hybridcore_SOURCE_DIR}/assets/fonts/Poppins-Medium.ttf" "${hybridcore_SOURCE_DIR}/assets/fonts/Poppins-SemiBold.ttf"
              "${hybridcore_SOURCE_DIR}/assets/fonts/Poppins-Bold.ttf" "${hybridcore_SOURCE_DIR}/assets/fonts/OFL.txt")

set(HSC_ART "${PROJECT_SOURCE_DIR}/assets/panel.jpg" "${PROJECT_SOURCE_DIR}/assets/sheet.png")
set(HSC_ART_ALONE "${PROJECT_SOURCE_DIR}/assets/panel-standalone.jpg")

# ---- engine and panel: the same code in the plugin, the standalone and the tests ----
add_library(hsc_engine STATIC engine/Engine.cpp engine/Params.cpp engine/Displays.cpp)
target_include_directories(hsc_engine PUBLIC engine)
target_link_libraries(hsc_engine PUBLIC hc::build_flags hc::fx)

add_library(hsc_ui STATIC ui/Art.cpp ui/Panel.cpp ui/PanelWindow.cpp)
target_include_directories(hsc_ui PUBLIC ui)
target_link_libraries(hsc_ui PUBLIC hsc_engine hc::ui PRIVATE comctl32 user32 gdi32)

# ---- VST3 ----
set(HSC_PLUGIN_SOURCES "${PROJECT_SOURCE_DIR}/plugin/Plugin.cpp" "${PROJECT_SOURCE_DIR}/plugin/Factory.cpp"
                       "${vst3sdk_SOURCE_DIR}/public.sdk/source/common/pluginview.cpp")
smtg_add_vst3plugin(SnakeCharmerVST3 PACKAGE_NAME "HEM Snake Charmer" SOURCES_LIST ${HSC_PLUGIN_SOURCES})
set_target_properties(SnakeCharmerVST3 PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
target_include_directories(SnakeCharmerVST3 PRIVATE plugin)
target_include_directories(SnakeCharmerVST3 SYSTEM PRIVATE "${vst3sdk_SOURCE_DIR}")
target_compile_definitions(SnakeCharmerVST3 PRIVATE HSC_VERSION="${PROJECT_VERSION}")
target_link_libraries(SnakeCharmerVST3 PRIVATE sdk hsc_ui)
get_target_property(HSC_BUNDLE SnakeCharmerVST3 SMTG_PLUGIN_PACKAGE_PATH)
add_custom_command(TARGET SnakeCharmerVST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${HSC_BUNDLE}/Contents/Resources/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HSC_FONTS} "${HSC_BUNDLE}/Contents/Resources/fonts/"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${HSC_BUNDLE}/Contents/Resources/art"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HSC_ART} "${HSC_BUNDLE}/Contents/Resources/art/" VERBATIM)

# ---- standalone ----
configure_file(app/resources/SnakeCharmer.rc.in "${CMAKE_CURRENT_BINARY_DIR}/SnakeCharmer.rc" @ONLY)
add_executable(SnakeCharmer WIN32 app/main.cpp app/AudioHost.cpp app/WasapiInput.cpp "${CMAKE_CURRENT_BINARY_DIR}/SnakeCharmer.rc" app/resources/SnakeCharmer.manifest)
set_target_properties(SnakeCharmer PROPERTIES OUTPUT_NAME "HEM Snake Charmer")
target_link_libraries(SnakeCharmer PRIVATE hsc_ui hc::io hc::asio_sdk ole32 shell32 user32 gdi32)
add_custom_command(TARGET SnakeCharmer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:SnakeCharmer>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HSC_FONTS} "$<TARGET_FILE_DIR:SnakeCharmer>/fonts/"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:SnakeCharmer>/art"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HSC_ART} ${HSC_ART_ALONE} "$<TARGET_FILE_DIR:SnakeCharmer>/art/" VERBATIM)

# ---- tests (never installed) ----
add_executable(engine_tests tests/engine_tests.cpp tests/MemoryHook.cpp)
target_include_directories(engine_tests PRIVATE tests)
target_link_libraries(engine_tests PRIVATE hsc_engine)

add_executable(bridge_tests tests/bridge_tests.cpp)
target_include_directories(bridge_tests PRIVATE tests app)
target_link_libraries(bridge_tests PRIVATE hc::build_flags hc::core)

add_executable(plugin_tests tests/plugin_tests.cpp tests/MemoryHook.cpp ${HSC_PLUGIN_SOURCES}
    "${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp")
target_include_directories(plugin_tests PRIVATE tests plugin)
target_include_directories(plugin_tests SYSTEM PRIVATE "${vst3sdk_SOURCE_DIR}")
target_compile_definitions(plugin_tests PRIVATE HSC_VERSION="${PROJECT_VERSION}")
target_link_libraries(plugin_tests PRIVATE sdk sdk_hosting hsc_ui user32 gdi32)

add_executable(snapshot tests/snapshot.cpp)
target_include_directories(snapshot PRIVATE tests)
target_link_libraries(snapshot PRIVATE hsc_ui)

add_library(TestAsioDriver MODULE tests/asio_driver/TestAsioDriver.cpp tests/asio_driver/exports.def)
target_link_libraries(TestAsioDriver PRIVATE hc::build_flags hc::asio_sdk advapi32 ole32)
add_executable(asio_check tests/asio_check.cpp)
target_include_directories(asio_check PRIVATE tests)
target_link_libraries(asio_check PRIVATE hsc_engine)

# The tests keep whole engines and recordings in local variables.
foreach(t engine_tests bridge_tests plugin_tests snapshot asio_check)
    target_link_options(${t} PRIVATE /STACK:67108864)
endforeach()
