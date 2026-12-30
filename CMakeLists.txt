cmake_minimum_required(VERSION 3.20)
project(Argos VERSION 1.3.0 LANGUAGES CXX)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/app.manifest" argos_manifest)
string(FIND "${argos_manifest}" "version=\"${PROJECT_VERSION}.0\"" version_position)
if(version_position EQUAL -1)
  message(FATAL_ERROR "app.manifest must match the project version")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/argos-version.txt" "${PROJECT_VERSION}")

# Ship a self-contained executable in the portable archive.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT WIN32)
  message(FATAL_ERROR "Argos only builds for Windows.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(argos_engine STATIC
    src/engine/D2DContext.cpp
    src/engine/LayeredWindow.cpp
    src/engine/MonitorUtil.cpp
    src/engine/Snap.cpp
    src/engine/D2DWindow.cpp
)
target_include_directories(argos_engine PUBLIC src)
target_compile_definitions(argos_engine PUBLIC UNICODE _UNICODE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_link_libraries(argos_engine PUBLIC d2d1 dwrite gdi32 user32 shcore)

add_executable(argos_engine_demo WIN32
    src/demo/main.cpp
)
target_link_libraries(argos_engine_demo PRIVATE argos_engine)

if(MSVC)
  # /MANIFEST:EMBED is incompatible with /INCREMENTAL (on by default for Debug
  # builds); without /INCREMENTAL:NO, CMake's link wrapper still generates a
  # second manifest via mt.exe and the two collide (LNK1123 duplicate
  # resource). Forcing /INCREMENTAL:NO here makes the embed path the only one.
  set_target_properties(argos_engine_demo PROPERTIES
      LINK_FLAGS "/MANIFEST:EMBED /MANIFESTINPUT:\"${CMAKE_SOURCE_DIR}/app.manifest\" /INCREMENTAL:NO")
endif()

# Pure logic, no Windows/D2D dependency -- compiled as its own tiny target
# (not linked against argos_engine or argos_skin) so it builds fast and
# stays a true unit test of the parser alone.
add_executable(argos_ini_parser_test
    src/skin/IniParser.cpp
    src/skin/IniParserTest.cpp
)
target_include_directories(argos_ini_parser_test PRIVATE src)

add_executable(argos_skin_registry_test
    src/manager/SkinRegistry.cpp
    src/manager/SkinRegistryTest.cpp
)
target_include_directories(argos_skin_registry_test PRIVATE src)

add_library(argos_skin STATIC
    src/skin/IniParser.cpp
    src/skin/Skin.cpp
    src/measures/Desktop.cpp
    src/measures/WindowsDesktop.cpp
    src/measures/TilingIpc.cpp
    src/measures/Media.cpp
    src/measures/Gpu.cpp
    src/measures/Measure.cpp
    src/meters/Meter.cpp
)
target_include_directories(argos_skin PUBLIC src)
target_link_libraries(argos_skin PUBLIC argos_engine dxgi ws2_32 crypt32 bcrypt windowsapp iphlpapi ole32 advapi32)

add_executable(argos_skin_demo WIN32
    src/demo/skin_demo.cpp
)
target_link_libraries(argos_skin_demo PRIVATE argos_skin)
if(MSVC)
  set_target_properties(argos_skin_demo PROPERTIES
      LINK_FLAGS "/MANIFEST:EMBED /MANIFESTINPUT:\"${CMAKE_SOURCE_DIR}/app.manifest\" /INCREMENTAL:NO")
endif()

enable_language(RC)
add_executable(argos_manager WIN32
    src/manager/Argos.rc
    src/manager/SkinRegistry.cpp
    src/manager/ManagerWindow.cpp
    src/persistence/State.cpp
    src/persistence/AutoStart.cpp
    src/persistence/SeedSkins.cpp
    src/manager/main.cpp
)
target_link_libraries(argos_manager PRIVATE argos_skin comdlg32 uiautomationcore oleaut32 shell32 ole32 advapi32)
if(MSVC)
  set_target_properties(argos_manager PROPERTIES
      LINK_FLAGS "/MANIFEST:EMBED /MANIFESTINPUT:\"${CMAKE_SOURCE_DIR}/app.manifest\" /INCREMENTAL:NO")
endif()

add_executable(argos_bar WIN32 src/appbar/main.cpp src/appbar/Notifications.cpp)
target_link_libraries(argos_bar PRIVATE argos_skin shell32 dwmapi uxtheme)
if(MSVC)
  set_target_properties(argos_bar PROPERTIES
      LINK_FLAGS "/MANIFEST:EMBED /MANIFESTINPUT:\"${CMAKE_SOURCE_DIR}/app.manifest\" /INCREMENTAL:NO")
endif()
install(TARGETS argos_bar RUNTIME DESTINATION .)

add_library(argos_chroma STATIC src/chroma/Palette.cpp src/chroma/Wallpaper.cpp)
target_link_libraries(argos_chroma PUBLIC windowscodecs ole32 user32)
target_include_directories(argos_chroma PUBLIC src)

enable_testing()
add_executable(argos_chrome_test src/chrome/ChromeTest.cpp)
add_executable(argos_chroma_test src/chroma/PaletteTest.cpp)
target_link_libraries(argos_chroma_test PRIVATE argos_chroma)
add_executable(argos_features_test src/FeaturesTest.cpp)
target_link_libraries(argos_features_test PRIVATE argos_skin shell32)

add_executable(argos_persistence_test
    src/persistence/PersistenceTest.cpp
    src/persistence/State.cpp
    src/skin/IniParser.cpp
)
target_include_directories(argos_persistence_test PRIVATE src)

add_executable(argos_seed_skins_test
    src/persistence/SeedSkinsTest.cpp
    src/manager/SkinRegistry.cpp
    src/persistence/SeedSkins.cpp
)
target_include_directories(argos_seed_skins_test PRIVATE src)

add_executable(argos_snap_test src/engine/Snap.cpp src/engine/SnapTest.cpp)
target_include_directories(argos_snap_test PRIVATE src)

add_executable(argos_canvas_test src/engine/CanvasTest.cpp src/skin/IniParser.cpp)
target_include_directories(argos_canvas_test PRIVATE src)

add_executable(argos_phase2_test src/skin/Phase2Test.cpp)
target_link_libraries(argos_phase2_test PRIVATE argos_skin uiautomationcore oleaut32)
add_executable(argos_desktop_test src/measures/DesktopTest.cpp src/measures/Desktop.cpp)
target_include_directories(argos_desktop_test PRIVATE src)

add_executable(argos_appbar_test src/appbar/AppBarTest.cpp)
target_include_directories(argos_appbar_test PRIVATE src)

foreach(test IN ITEMS argos_chrome_test argos_chroma_test argos_appbar_test argos_desktop_test argos_phase2_test argos_features_test argos_canvas_test argos_snap_test argos_seed_skins_test argos_ini_parser_test argos_skin_registry_test argos_persistence_test)
  if(MSVC)
    target_compile_options(${test} PRIVATE /UNDEBUG)
  endif()
  add_test(NAME ${test} COMMAND ${test})
endforeach()

foreach(skin IN ITEMS Clock CPU RAM Disk)
  configure_file(skins/${skin}/skin.ini skins/${skin}/skin.ini COPYONLY)
  configure_file(skins/${skin}/skin.ini defaults/skins/${skin}/skin.ini COPYONLY)
  install(FILES skins/${skin}/skin.ini DESTINATION defaults/skins/${skin})
endforeach()
set_target_properties(argos_manager PROPERTIES OUTPUT_NAME ArgosManager)
install(TARGETS argos_manager RUNTIME DESTINATION .)
install(FILES README.md CHANGELOG.md LICENSE NOTICE DESTINATION .)
install(FILES docs/SKIN_FORMAT.md DESTINATION docs)
set(CPACK_PACKAGE_VENDOR "Mashiron Labs")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "Argos-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")

add_executable(argos_upgrade_test src/persistence/UpgradeTest.cpp src/persistence/State.cpp
    src/persistence/SeedSkins.cpp src/skin/IniParser.cpp)
target_include_directories(argos_upgrade_test PRIVATE src)
target_link_libraries(argos_upgrade_test PRIVATE shell32 ole32 uuid)
target_compile_options(argos_upgrade_test PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/UNDEBUG,-UNDEBUG>)
add_dependencies(argos_upgrade_test argos_manager argos_bar)
add_test(NAME argos_upgrade_test COMMAND ${CMAKE_COMMAND}
    "-Dtest=$<TARGET_FILE:argos_upgrade_test>" "-Dconfig=$<CONFIG>"
    "-Dpackage=${CPACK_PACKAGE_FILE_NAME}" "-Dbinaries=$<TARGET_FILE_DIR:argos_manager>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/src/persistence/UpgradeTest.cmake")
set_tests_properties(argos_upgrade_test PROPERTIES RUN_SERIAL TRUE TIMEOUT 100)

# CPack can change CPACK_PACKAGE_FILE_NAME to the source package stem.
# Register the binary ZIP check above before including it.
include(CPack)

function(argos_logic_test name source)
  add_executable(${name} ${source} ${ARGN})
  target_include_directories(${name} PRIVATE src)
  target_compile_options(${name} PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/UNDEBUG,-UNDEBUG>)
  add_test(NAME ${name} COMMAND ${name})
endfunction()
argos_logic_test(argos_ini_update_test src/persistence/IniUpdateTest.cpp src/skin/IniParser.cpp)
argos_logic_test(argos_drawers_test src/drawers/DrawersTest.cpp)
argos_logic_test(argos_manager_v2_test src/manager/ManagerV2Test.cpp src/skin/IniParser.cpp)
argos_logic_test(argos_pack_test src/packs/ThemePackTest.cpp src/skin/IniParser.cpp)
target_link_libraries(argos_manager PRIVATE argos_chroma)
target_link_libraries(argos_bar PRIVATE argos_chroma)
target_link_libraries(argos_manager_v2_test PRIVATE argos_chroma)
argos_logic_test(argos_wiring_test src/appbar/WiringTest.cpp src/skin/IniParser.cpp)
target_link_libraries(argos_wiring_test PRIVATE argos_chroma)
argos_logic_test(argos_tiling_test src/measures/TilingIpcTest.cpp)
target_link_libraries(argos_tiling_test PRIVATE argos_skin)

argos_logic_test(argos_shell_test src/appbar/ShellTest.cpp)
argos_logic_test(argos_recovery_test src/appbar/RecoveryTest.cpp)
argos_logic_test(argos_transient_test src/TransientTest.cpp)
target_sources(argos_bar PRIVATE src/appbar/Mixer.cpp)
target_link_libraries(argos_bar PRIVATE comctl32 uuid uiautomationcore oleaut32)
argos_logic_test(argos_controls_test src/appbar/ControlsTest.cpp src/measures/Desktop.cpp)
target_link_libraries(argos_controls_test PRIVATE argos_engine comctl32 shell32 ole32 uuid advapi32 uiautomationcore oleaut32)
