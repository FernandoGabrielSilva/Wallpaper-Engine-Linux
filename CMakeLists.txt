cmake_minimum_required(VERSION 3.20)
project(linux-wallpaper-engine-app VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Network Widgets)

qt_policy(SET QTP0001 NEW)

add_library(lwe_core STATIC
    src/core/Logger.cpp
    src/core/Paths.cpp
    src/core/Config.cpp
    src/core/Monitor.cpp
    src/core/PowerSupply.cpp
    src/core/HyprlandIpc.cpp
    src/core/WallpaperProject.cpp
    src/core/WallpaperProperties.cpp
    src/core/WallpaperResolver.cpp
    src/core/PkgReader.cpp
    src/core/PkgMaterializer.cpp
    src/core/TexReader.cpp
    src/core/PlaylistScheduler.cpp
    src/core/AutostartManager.cpp
    src/steam/SteamLibraryScanner.cpp
    src/backend/ControlClient.cpp
    src/backend/EngineBackend.cpp
    src/backend/WallpaperProcess.cpp
    src/daemon/PauseRules.cpp
    src/daemon/WallpaperDaemon.cpp
    src/app/WallpaperModel.cpp
    src/app/PropertyModel.cpp
    src/app/SingleInstance.cpp
    src/app/WindowLifecycle.cpp
    src/app/TrayController.cpp
)
target_include_directories(lwe_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(LZ4 IMPORTED_TARGET liblz4 QUIET)
endif()
target_link_libraries(lwe_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Widgets)
if(TARGET PkgConfig::LZ4)
    target_link_libraries(lwe_core PUBLIC PkgConfig::LZ4)
    target_compile_definitions(lwe_core PUBLIC LWE_HAVE_LZ4=1)
endif()

qt_add_executable(linux-wallpaper-engine
    src/app/main.cpp
)
qt_add_qml_module(linux-wallpaper-engine
    URI LinuxWallpaperEngine
    VERSION 1.0
    QML_FILES
        src/app/Main.qml
        src/app/SettingsDialog.qml
        src/app/HistoryDialog.qml
    RESOURCES
        src/app/star.png
)
target_link_libraries(linux-wallpaper-engine PRIVATE lwe_core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets)

enable_testing()
find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(lwe_tests tests/CoreTests.cpp)
target_link_libraries(lwe_tests PRIVATE lwe_core Qt6::Test)
add_test(NAME core COMMAND lwe_tests)

# --- Engine core (plan Task 14+) ---
set(LWE_QSB_DIR "${CMAKE_BINARY_DIR}/.qsb/shaders")
file(MAKE_DIRECTORY "${LWE_QSB_DIR}")
set(_lwe_qsb_outputs)
foreach(_shader transitions.frag effects.frag)
    set(_in "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/shaders/${_shader}")
    set(_out "${LWE_QSB_DIR}/${_shader}.qsb")
    add_custom_command(
        OUTPUT "${_out}"
        COMMAND /usr/lib/qt6/bin/qsb --glsl "100es,120,150" --hlsl 50 --msl 12 -o "${_out}" "${_in}"
        DEPENDS "${_in}"
        COMMENT "Compiling shader ${_shader}"
        VERBATIM
    )
    list(APPEND _lwe_qsb_outputs "${_out}")
endforeach()
set(LWE_SHADERS_QRC "${CMAKE_BINARY_DIR}/lwe_engine_shaders.qrc")
file(WRITE "${LWE_SHADERS_QRC}" "<RCC>\n  <qresource prefix=\"/shaders\">\n")
foreach(_shader transitions.frag effects.frag)
    file(APPEND "${LWE_SHADERS_QRC}" "    <file alias=\"${_shader}.qsb\">${LWE_QSB_DIR}/${_shader}.qsb</file>\n")
endforeach()
file(APPEND "${LWE_SHADERS_QRC}" "  </qresource>\n</RCC>\n")

add_library(lwe_engine_core STATIC
    src/engine/pkg/PkgArchive.cpp
    src/engine/tex/TexDecoder.cpp
    src/engine/SceneDocument.cpp
    src/engine/scene/SceneLoader.cpp
    src/engine/scene/SceneScript.cpp
    src/engine/web/WebLocalServer.cpp
    src/engine/audio/AudioSpectrum.cpp
    src/engine/audio/MprisMonitor.cpp
    src/engine/EngineControlServer.cpp
    src/engine/EngineRenderLogic.cpp
    ${LWE_SHADERS_QRC}
)
target_sources(lwe_engine_core PRIVATE ${_lwe_qsb_outputs})
target_include_directories(lwe_engine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(PkgConfig QUIET)
pkg_check_modules(PULSESIMPLE QUIET libpulse-simple)
if(PULSESIMPLE_FOUND)
    target_include_directories(lwe_engine_core PUBLIC ${PULSESIMPLE_INCLUDE_DIRS})
    target_link_libraries(lwe_engine_core PUBLIC lwe_core Qt6::Core Qt6::Gui Qt6::Qml Qt6::Network Qt6::DBus ${PULSESIMPLE_LIBRARIES})
    target_compile_definitions(lwe_engine_core PUBLIC LWE_HAVE_PULSE=1)
else()
    target_link_libraries(lwe_engine_core PUBLIC lwe_core Qt6::Core Qt6::Gui Qt6::Qml Qt6::Network Qt6::DBus)
endif()

add_executable(lwe_pkg_tests tests/engine/PkgArchiveTests.cpp)
target_include_directories(lwe_pkg_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_pkg_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME pkg_archive COMMAND lwe_pkg_tests)

add_executable(lwe_tex_tests tests/engine/TexDecoderTests.cpp)
target_include_directories(lwe_tex_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_tex_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME tex_decoder COMMAND lwe_tex_tests)

add_executable(lwe_scene_loader_tests tests/engine/SceneLoaderTests.cpp)
target_include_directories(lwe_scene_loader_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_scene_loader_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml)
add_test(NAME scene_loader COMMAND lwe_scene_loader_tests)

add_executable(lwe_scene_script_tests tests/engine/SceneScriptTests.cpp)
target_include_directories(lwe_scene_script_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_scene_script_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml)
add_test(NAME scene_script COMMAND lwe_scene_script_tests)

add_executable(lwe_web_server_tests tests/engine/WebLocalServerTests.cpp)
target_include_directories(lwe_web_server_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_web_server_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Network)
add_test(NAME web_server COMMAND lwe_web_server_tests)

add_executable(lwe_shader_tests tests/engine/ShaderResourceTests.cpp ${LWE_SHADERS_QRC})
target_include_directories(lwe_shader_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_shader_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui)
target_sources(lwe_shader_tests PRIVATE ${_lwe_qsb_outputs})
add_test(NAME shader_resources COMMAND lwe_shader_tests)

add_executable(lwe_audio_mpris_tests tests/engine/AudioMprisTests.cpp)
target_include_directories(lwe_audio_mpris_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_audio_mpris_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus)
add_test(NAME audio_mpris COMMAND lwe_audio_mpris_tests)

add_executable(lwe_control_server_tests tests/engine/EngineControlServerTests.cpp)
target_include_directories(lwe_control_server_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_control_server_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Network)
add_test(NAME engine_control_server COMMAND lwe_control_server_tests)

add_executable(lwe_render_logic_tests tests/engine/EngineRenderLogicTests.cpp)
target_include_directories(lwe_render_logic_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lwe_render_logic_tests PRIVATE lwe_engine_core Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME engine_render_logic COMMAND lwe_render_logic_tests)

# --- Shaders (Task 18) ---
find_package(Qt6 COMPONENTS ShaderTools QUIET)
find_package(Qt6 COMPONENTS ShaderToolsTools QUIET)
include("/usr/lib/cmake/Qt6ShaderToolsTools/Qt6ShaderToolsMacros.cmake" OPTIONAL)

# --- Native engine (lwe-engine) ---
find_package(Qt6 COMPONENTS Multimedia QUIET)
find_package(Qt6 COMPONENTS WebEngineQuick QUIET)
if(TARGET Qt6::Multimedia)
    qt_add_executable(lwe-engine
        src/engine/main.cpp
    )
    qt_add_qml_module(lwe-engine
        URI LweEngine
        VERSION 1.0
        QML_FILES
            src/engine/qml/EngineRoot.qml
            src/engine/qml/WebView.qml
        RESOURCE_PREFIX /lwe/engine
    )
    target_include_directories(lwe-engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(lwe-engine PRIVATE
        lwe_core
        lwe_engine_core
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Multimedia
    )
    if(TARGET Qt6::WebEngineQuick)
        target_link_libraries(lwe-engine PRIVATE Qt6::WebEngineQuick)
        target_compile_definitions(lwe-engine PRIVATE LWE_HAVE_WEBENGINE=1)
    endif()
endif()

# --- Native Wayland layer-shell plugin (optional build when QtWayland private headers exist) ---
find_package(Qt6 COMPONENTS WaylandClient QUIET)
find_package(Qt6 COMPONENTS WaylandClientPrivate QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(WaylandClientPkg IMPORTED_TARGET wayland-client QUIET)
endif()
if(TARGET Qt6::WaylandClientPrivate AND TARGET PkgConfig::WaylandClientPkg)
    if(NOT TARGET Wayland::Scanner)
        find_program(WAYLAND_SCANNER_EXECUTABLE NAMES wayland-scanner)
        if(WAYLAND_SCANNER_EXECUTABLE)
            add_executable(Wayland::Scanner IMPORTED GLOBAL)
            set_target_properties(Wayland::Scanner PROPERTIES IMPORTED_LOCATION "${WAYLAND_SCANNER_EXECUTABLE}")
        endif()
    endif()
    if(TARGET Wayland::Scanner)
        add_library(lwe-layer-shell MODULE
            src/engine/layershell/layershell.cpp
            src/engine/layershell/plugin.cpp
            src/engine/layershell/plugin.json
        )
        set_target_properties(lwe-layer-shell PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/wayland-shell-integration"
            OUTPUT_NAME "lwe-layer-shell"
        )
        target_include_directories(lwe-layer-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        qt6_generate_wayland_protocol_client_sources(lwe-layer-shell
            FILES ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml
        )
        target_link_libraries(lwe-layer-shell PRIVATE Qt6::Core Qt6::Gui Qt6::WaylandClientPrivate PkgConfig::WaylandClientPkg)

        add_executable(lwe_layershell_tests tests/layershell/LayerShellPluginTests.cpp)
        target_link_libraries(lwe_layershell_tests PRIVATE Qt6::Core Qt6::Test)
        target_compile_definitions(lwe_layershell_tests PRIVATE LWE_LAYER_SHELL_PLUGIN_DIR="${CMAKE_BINARY_DIR}/plugins/wayland-shell-integration")
        add_test(NAME layer_shell COMMAND lwe_layershell_tests)
    endif()
endif()

install(TARGETS linux-wallpaper-engine RUNTIME DESTINATION bin)
if(TARGET lwe-engine)
    install(TARGETS lwe-engine RUNTIME DESTINATION bin)
endif()
if(TARGET lwe-layer-shell)
    install(TARGETS lwe-layer-shell LIBRARY DESTINATION lib/qt6/plugins/wayland-shell-integration)
endif()
