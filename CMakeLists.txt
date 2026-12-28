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

# =====================================================================================================
#  HEM Snake Charmer 3D: a second product next to the first. Same engine, controls and behaviour;
#  its own screen, name, plugin ids, program, folders and settings. Nothing above is changed by it.
# =====================================================================================================
include(three/Glue.cmake)
set(N1 "HEM Snake Charmer")
set(N3 "HEM Snake Charmer 3D")
hsc3_copy(plugin/Plugin.hpp "#include \"Engine.hpp\"" "#include \"Tap.hpp\"" "Engine                     engine_" "TappedEngine               engine_"
    "shared_ptr<Telemetry>" "shared_ptr<Telemetry3D>" "Telemetry* telemetry()" "Telemetry3D* telemetry()" "${N1}" "${N3}"
    "0x77D0A239, 0x88562C4A, 0x1F8152F2, 0x0FECA427" "0x4B8E6F60, 0x08AF4673, 0x8F76501A, 0x7999D1A6"
    "0xD99999A5, 0xA994DEDC, 0x1BD5BB3E, 0x310E7028" "0x44335500, 0x2FD04118, 0xACB758FA, 0xD30A8C86")
hsc3_copy(plugin/Plugin.cpp "weak_ptr<Telemetry>" "weak_ptr<Telemetry3D>" "make_shared<Telemetry>" "make_shared<Telemetry3D>" "hem.snakecharmer.telemetry" "hem.snakecharmer3d.telemetry")
hsc3_copy(plugin/Factory.cpp "${N1}" "${N3}")
hsc3_copy(app/AudioHost.hpp "#include \"Engine.hpp\"" "#include \"Tap.hpp\"" "Engine                     engine_" "TappedEngine               engine_"
    "unique_ptr<Telemetry>" "unique_ptr<Telemetry3D>" "make_unique<Telemetry>" "make_unique<Telemetry3D>" "Telemetry*  telemetry()" "Telemetry3D* telemetry()")
hsc3_copy(app/AudioHost.cpp)
hsc3_copy(app/main.cpp "HEMSnakeCharmerWindow" "HEMSnakeCharmer3DWindow" "${N1}" "${N3}")
hsc3_copy(app/resources/SnakeCharmer.rc.in "${N1}" "${N3}")

add_library(hsc_ui3 STATIC ui/Art.cpp three/Panel.cpp three/PanelWindow.cpp three/Landscape.cpp three/Scene.cpp)
target_include_directories(hsc_ui3 PUBLIC three ui)      # three/ first: its Panel and PanelWindow are the ones used
target_link_libraries(hsc_ui3 PUBLIC hsc_engine hc::ui PRIVATE comctl32 user32 gdi32)

set(HSC3_PLUGIN_SOURCES "${HSC3_GLUE}/Plugin.cpp" "${HSC3_GLUE}/Factory.cpp" "${vst3sdk_SOURCE_DIR}/public.sdk/source/common/pluginview.cpp")
smtg_add_vst3plugin(SnakeCharmer3DVST3 PACKAGE_NAME "${N3}" SOURCES_LIST ${HSC3_PLUGIN_SOURCES})
set_target_properties(SnakeCharmer3DVST3 PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
target_include_directories(SnakeCharmer3DVST3 SYSTEM PRIVATE "${vst3sdk_SOURCE_DIR}")
target_compile_definitions(SnakeCharmer3DVST3 PRIVATE HSC_VERSION="${PROJECT_VERSION}")
target_link_libraries(SnakeCharmer3DVST3 PRIVATE sdk hsc_ui3)
get_target_property(HSC3_BUNDLE SnakeCharmer3DVST3 SMTG_PLUGIN_PACKAGE_PATH)
add_custom_command(TARGET SnakeCharmer3DVST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${HSC3_BUNDLE}/Contents/Resources/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HSC_FONTS} "${HSC3_BUNDLE}/Contents/Resources/fonts/"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${HSC3_BUNDLE}/Contents/Resources/art"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HSC_ART} "${HSC3_BUNDLE}/Contents/Resources/art/" VERBATIM)

configure_file("${HSC3_GLUE}/SnakeCharmer.rc.in" "${HSC3_GLUE}/SnakeCharmer.rc" @ONLY)
add_executable(SnakeCharmer3D WIN32 "${HSC3_GLUE}/main.cpp" "${HSC3_GLUE}/AudioHost.cpp" app/WasapiInput.cpp "${HSC3_GLUE}/SnakeCharmer.rc" app/resources/SnakeCharmer.manifest)
set_target_properties(SnakeCharmer3D PROPERTIES OUTPUT_NAME "${N3}")
target_include_directories(SnakeCharmer3D PRIVATE app)
target_link_libraries(SnakeCharmer3D PRIVATE hsc_ui3 hc::io hc::asio_sdk ole32 shell32 user32 gdi32)
add_dependencies(SnakeCharmer3D SnakeCharmer)            # shares the fonts and art folders next to the programs in the build folder

# ---- its tests: the original's own window and picture tests on the 3D version, and new ones ----
hsc3_copy(tests/plugin_tests.cpp "${N1}" "${N3}")
hsc3_copy(tests/DemoVoice.hpp "#include \"Engine.hpp\"" "#include \"Tap.hpp\"" "hsc::Telemetry*" "hsc::Telemetry3D*" "hsc::Engine&" "hsc::TappedEngine&")
hsc3_copy(tests/snapshot.cpp "Engine e" "TappedEngine e" "make_unique<Telemetry>" "make_unique<Telemetry3D>")
add_executable(plugin_tests3 "${HSC3_GLUE}/plugin_tests.cpp" tests/MemoryHook.cpp ${HSC3_PLUGIN_SOURCES} "${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp")
target_include_directories(plugin_tests3 PRIVATE tests)
target_include_directories(plugin_tests3 SYSTEM PRIVATE "${vst3sdk_SOURCE_DIR}")
target_compile_definitions(plugin_tests3 PRIVATE HSC_VERSION="${PROJECT_VERSION}")
target_link_libraries(plugin_tests3 PRIVATE sdk sdk_hosting hsc_ui3 user32 gdi32)
add_executable(snapshot3 "${HSC3_GLUE}/snapshot.cpp")
target_include_directories(snapshot3 PRIVATE tests)
target_link_libraries(snapshot3 PRIVATE hsc_ui3)
add_executable(landscape_tests tests/landscape_tests.cpp tests/MemoryHook.cpp)
target_include_directories(landscape_tests PRIVATE tests)
target_link_libraries(landscape_tests PRIVATE hsc_ui3)
add_executable(side_by_side tests/side_by_side.cpp)
target_include_directories(side_by_side PRIVATE tests)
target_include_directories(side_by_side SYSTEM PRIVATE "${vst3sdk_SOURCE_DIR}")
target_link_libraries(side_by_side PRIVATE sdk sdk_hosting hsc_ui3 user32 gdi32)
foreach(t plugin_tests3 snapshot3 landscape_tests side_by_side)
    target_link_options(${t} PRIVATE /STACK:67108864)
endforeach()
