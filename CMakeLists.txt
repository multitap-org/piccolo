# piccolo: a libretro frontend, minimal in looks (inspired by classic emulator
# frontends of the 90s). Self-contained: every dependency is a submodule in
# deps/ (third-party ones, and multitap's libraries in deps/common and
# deps/libretro). Build:
#   git clone --recursive https://github.com/multitap-org/piccolo.git
#   cmake -S piccolo -B piccolo/build -G Ninja && cmake --build piccolo/build

cmake_minimum_required(VERSION 3.25)

# ccache as a compiler launcher when it's installed. Better than putting its
# wrapper folder first on PATH: on MSYS2 those wrappers are bash scripts, and
# ninja (a native Windows program) can't run them.
# Only when it actually runs (a half-updated MSYS2 can leave a ccache.exe that
# doesn't start, and then every compile fails).
find_program(MULTITAP_CCACHE ccache)
if(MULTITAP_CCACHE)
    execute_process(COMMAND "${MULTITAP_CCACHE}" --version
                    RESULT_VARIABLE _ccache_result OUTPUT_QUIET ERROR_QUIET)
    if(_ccache_result EQUAL 0)
        set(CMAKE_C_COMPILER_LAUNCHER   "${MULTITAP_CCACHE}" CACHE STRING "")
        set(CMAKE_CXX_COMPILER_LAUNCHER "${MULTITAP_CCACHE}" CACHE STRING "")
    else()
        message(WARNING "ccache (${MULTITAP_CCACHE}) doesn't run; building without it")
    endif()
endif()

project(piccolo LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Options (the MULTITAP_ names are the project's: its libraries read them)
# ---------------------------------------------------------------------------
option(MULTITAP_SYSTEM_SDL3        "Use the system SDL3 instead of deps/SDL" OFF)
option(MULTITAP_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors"    OFF)
option(MULTITAP_SANITIZE           "Build our own code with ASan + UBSan"         OFF)
option(MULTITAP_BUILD_TESTS        "Build tests and register CTest tests"         ON)
option(MULTITAP_DRMINGW           "Windows (MSYS2 UCRT64): a crash leaves a report with its stack, piccolo-debug.RPT" OFF)
if(WIN32 AND MULTITAP_DRMINGW)
    # What the report reads: DWARF line numbers, and the frame pointers to walk
    # the stack, in the libraries too.
    add_compile_options(-g -fno-omit-frame-pointer)
endif()
# OpenGL ES path (docs/gl.md): the window falls back to GLES when Vulkan isn't usable
# (MULTITAP_GPU=gl forces it). ImGui's GL backend is built either in its desktop mode
# (GLES 3 / desktop GL, functions loaded at run time) or, with this ON, for GLES 2:
# the Android 5 APK (Tegra 4), or a Linux build that tests like it.
option(MULTITAP_GL_ES2             "ImGui's GL backend for GLES 2 (and GLES 2.0 contexts)" OFF)
# Vulkan in the build. OFF: OpenGL ES only, nothing links libvulkan (the
# browser build, web/build.sh: WebGL 2; the Android 5 APK, android/build-apk.sh --legacy).
option(MULTITAP_GPU_VULKAN         "Vulkan in the build (OFF: OpenGL ES only, the browser and the Android 5 APK)" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Submodule check
# ---------------------------------------------------------------------------
foreach(_dep imgui/imgui.cpp libretro-common/include/libretro.h libsamplerate/src/samplerate.c
             common/hosts-common/CMakeLists.txt common/multitap-net/CMakeLists.txt common/frontends-common/CMakeLists.txt
             common/retroui/CMakeLists.txt
             libretro/host-libretro/CMakeLists.txt libretro/frontend-libretro/CMakeLists.txt)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/${_dep}")
        message(FATAL_ERROR "deps/${_dep} is missing. Run: git submodule update --init --recursive")
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Third-party dependencies (built with their own defaults, not our warnings)
# ---------------------------------------------------------------------------
if(MULTITAP_GPU_VULKAN)
    find_package(Vulkan REQUIRED)
endif()

if(MULTITAP_SYSTEM_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
else()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL/CMakeLists.txt")
        message(FATAL_ERROR "deps/SDL is empty. Run: git submodule update --init --recursive")
    endif()
    set(SDL_SHARED       OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC       ON  CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES     OFF CACHE BOOL "" FORCE)
    add_subdirectory(deps/SDL EXCLUDE_FROM_ALL SYSTEM)
endif()

# Dear ImGui core + SDL3 platform backend + Vulkan and OpenGL renderer backends.
# Sources come straight from the submodule; nothing is copied or patched.
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/imgui")
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)
if(MULTITAP_GPU_VULKAN)
    target_sources(imgui PRIVATE ${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp)
    target_link_libraries(imgui PUBLIC Vulkan::Vulkan)
endif()
if(MULTITAP_GL_ES2)
    # GLES 2 mode calls libGLESv2 directly (its own header, no loader).
    find_library(MULTITAP_GLESV2_LIBRARY NAMES GLESv2 REQUIRED)
    target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_ES2)
    target_link_libraries(imgui PUBLIC ${MULTITAP_GLESV2_LIBRARY})
elseif(EMSCRIPTEN)
    # The browser: WebGL 2. ImGui's backend would pick ES 2 ("#version 100")
    # by itself under Emscripten; gl_context makes an ES 3.0 context and
    # gives ImGui "#version 300 es", so both are told ES 3.
    target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
elseif(ANDROID)
    # On Android ImGui's backend picks GLES 3 itself and calls libGLESv3 directly.
    target_link_libraries(imgui PUBLIC GLESv3)
else()
    # Desktop mode loads GL at run time (dlopen).
    target_link_libraries(imgui PUBLIC ${CMAKE_DL_LIBS})
endif()

# libretro API header. Only include/libretro*.h is used; none of
# libretro-common's .c files are compiled (one of them is GPL).
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/libretro-common/include/libretro.h")
    message(FATAL_ERROR "deps/libretro-common is empty. Run: git submodule update --init --recursive")
endif()
add_library(libretro_api INTERFACE)
target_include_directories(libretro_api SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/deps/libretro-common/include")

if(MULTITAP_BUILD_TESTS)
    enable_testing()
endif()

# ---------------------------------------------------------------------------
# multitap's libraries (submodules). hosts-common first: it brings the
# project's CMake helpers (multitap_set_project_flags, ...).
# ---------------------------------------------------------------------------
set(MULTITAP_DEPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps")
add_subdirectory(deps/common/hosts-common)

# Where builds are copied so they're easy to find and run: piccolo's own
# folder, the same one it uses for its data (frontends-common's app_paths.h;
# multitap_default_install_dir says where). Empty = don't copy. A git
# worktree doesn't copy there unless MULTITAP_COPY_FROM_WORKTREE is on
# (multitap_install_dir_for_checkout): parallel work in worktrees would
# otherwise overwrite the piccolo the main checkout installed. The copy
# steps use _piccolo_install.
multitap_default_install_dir(_piccolo_dir_default piccolo)
set(MULTITAP_PICCOLO_DIR "${_piccolo_dir_default}" CACHE PATH "Copy piccolo here after building (empty = don't)")
multitap_install_dir_for_checkout(_piccolo_install "${MULTITAP_PICCOLO_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}" piccolo)

# Test libretro (optional submodule, not cloned by default:
#   git submodule update --init --recursive --checkout deps/test-libretro
# ): into piccolo's cores folder, and host-libretro's tests run with it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/test-libretro/CMakeLists.txt")
    add_subdirectory(deps/test-libretro)
    if(_piccolo_install)
        multitap_copy_after_build(test_libretro "${_piccolo_install}/cores")
    endif()
endif()
add_subdirectory(deps/libretro/host-libretro)
# The network core (no GUI), before frontends-common: its frontend_net builds on it.
add_subdirectory(deps/common/multitap-net)
add_subdirectory(deps/common/frontends-common)
# The pixel font, the themes, the themed widgets, the pad picture (shared with piccoletto).
add_subdirectory(deps/common/retroui)
add_subdirectory(deps/libretro/frontend-libretro)

# ---------------------------------------------------------------------------
# piccolo
# ---------------------------------------------------------------------------
# Plays games through frontend-libretro's core session, with a retro-style UI
# (retroui: themed ImGui widgets with the pixel font).

set(PICCOLO_SOURCES
    # app/: main and the glue (struct App and one file per topic)
    src/app/main.cpp
    src/app/app_continue.cpp
    src/app/app_prepare.cpp
    src/app/app_debug.cpp
    src/app/app_cache.cpp
    src/app/app_devices.cpp
    src/app/app_load.cpp
    src/app/app_rollback.cpp
    src/app/app_second.cpp
    src/app/app_link_ui.cpp
    src/app/app_log.cpp
    src/input/link_start.cpp
    src/input/link_request.cpp
    src/settings/link_saves.cpp
    src/settings/save_files.cpp
    src/ui/link_names.cpp
    src/app/app_button_guide.cpp
    src/app/app_files.cpp
    src/app/app_game.cpp
    src/app/app_guest.cpp
    src/app/app_join.cpp
    src/app/app_help.cpp
    src/app/app_input.cpp
    src/app/app_menus.cpp
    src/app/app_mice.cpp
    src/app/app_overlay.cpp
    src/app/app_net.cpp
    src/app/app_net_remote.cpp
    src/app/app_headless.cpp
    src/app/app_background.cpp
    src/app/app_stream.cpp
    src/app/app_netplay.cpp
    src/app/app_web.cpp
    src/app/app_pair.cpp
    src/app/app_picture.cpp
    src/app/app_remapper.cpp
    src/app/app_screenshots.cpp
    src/app/app_settings.cpp
    src/app/app_shaders.cpp
    src/app/app_share.cpp
    src/app/app_save_file.cpp
    src/app/app_slots.cpp
    src/app/app_states.cpp
    src/app/app_statistics.cpp
    src/app/app_tour.cpp
    src/app/app_ui.cpp
    src/app/app_ui_modes.cpp
    src/app/app_vhs.cpp
    src/app/app_views.cpp
    # windows/: the windows and what only they use
    src/windows/about_window.cpp
    src/windows/help_window.cpp
    src/windows/continue_window.cpp
    src/windows/core_config_editors.cpp
    src/windows/core_config_remap.cpp
    src/windows/core_config_window.cpp
    src/windows/core_options_ui.cpp
    src/windows/core_options_ui_state.cpp
    src/windows/cores_window.cpp
    src/windows/debug_window.cpp
    src/windows/file_manager_layout.cpp
    src/windows/file_manager_window.cpp
    src/windows/file_picker.cpp
    src/windows/load_game_page.cpp
    src/windows/load_page.cpp
    src/windows/load_game_rules.cpp
    src/windows/netplay_room.cpp
    src/windows/netplay_room_text.cpp
    src/windows/netplay_pages.cpp
    src/windows/netplay_text.cpp
    src/windows/netplay_panel.cpp
    src/windows/netplay_window.cpp
    src/windows/adjust_panel.cpp
    src/windows/image_window.cpp
    src/windows/image_window_state.cpp
    src/windows/params_window.cpp
    src/windows/input_window.cpp
    src/windows/map_window.cpp
    src/windows/mobile_home.cpp
    src/windows/panel_strip.cpp
    src/windows/net_caps_ui.cpp
    src/windows/net_window.cpp
    src/windows/devices_window.cpp
    src/windows/pair_window.cpp
    src/windows/device_game_window.cpp
    src/windows/load_core_window.cpp
    src/windows/safe_start_window.cpp
    src/windows/link_cable_window.cpp
    src/windows/overlay_window.cpp
    src/windows/screen_manager_window.cpp
    src/windows/settings_error_window.cpp
    src/windows/settings_ui.cpp
    src/windows/settings_pages.cpp
    src/windows/settings_window.cpp
    src/windows/save_file_window.cpp
    src/windows/slots_window.cpp
    src/windows/text_input_window.cpp
    # widgets/: what draws over the game or the empty screen
    src/widgets/continue_panel.cpp
    src/widgets/button_guide_bar.cpp
    src/widgets/dvr_widget.cpp
    src/widgets/rotate_widget.cpp
    src/widgets/session_widget.cpp
    src/widgets/tour_widget.cpp
    src/widgets/loading_screen.cpp
    src/widgets/fps_meter.cpp
    src/widgets/level_widget.cpp
    src/widgets/pad_squares.cpp
    src/widgets/message_widget.cpp
    src/widgets/onscreen_pad.cpp
    src/widgets/ports_widget.cpp
    src/widgets/qr_view.cpp
    src/widgets/quick_menu.cpp
    src/widgets/quick_menu_pages.cpp
    src/widgets/quick_menu_remote.cpp
    src/widgets/quick_menu_window.cpp
    src/widgets/hud_action.cpp
    src/widgets/remap_widget.cpp
    src/widgets/remapper_widget.cpp
    src/widgets/state_widget.cpp
    # net/: the network's piccolo side (processes without GUI)
    src/net/core_update_all.cpp
    src/net/device_pick.cpp
    src/net/game_rooms.cpp
    src/net/guest_card.cpp
    src/net/guest_session.cpp
    src/net/join_asks.cpp
    src/net/lan_rooms.cpp
    src/net/link_away.cpp
    src/net/link_join.cpp
    src/net/link_console.cpp
    src/net/net_games.cpp
    src/net/net_remote.cpp
    src/net/netplay_link.cpp
    src/net/pairing.cpp
    src/net/public_rooms.cpp
    src/net/cable_console.cpp
    src/net/device_address.cpp
    src/net/device_browse.cpp
    src/net/device_game.cpp
    src/net/device_game_link.cpp
    src/net/device_saves.cpp
    src/net/game_file_list.cpp
    src/net/game_finder.cpp
    src/net/rollback_play.cpp
    src/net/session_switch.cpp
    src/net/share_browser.cpp
    src/net/share_connect.cpp
    src/net/share_local_ops.cpp
    src/net/share_paths.cpp
    src/net/speed_summary.cpp
    # input/: input processes without GUI
    src/input/bind_capture.cpp
    src/input/macro_recorder.cpp
    src/input/map_result.cpp
    src/input/pad_pictures.cpp
    src/input/remap_controls.cpp
    src/input/remap_edit.cpp
    src/input/remap_presets.cpp
    src/input/text_by_language.cpp
    src/input/remap_prompt.cpp
    src/input/remap_wizard.cpp
    src/input/remapper.cpp
    src/input/macro_steps.cpp
    src/input/hold_latch.cpp
    src/input/overlay_run.cpp
    src/input/touch_device.cpp
    # settings/: piccolo's settings and the other small files it keeps
    src/settings/continue_card.cpp
    src/settings/piccolo_settings.cpp
    src/settings/settings_layout.cpp
    src/settings/ui_size_labels.cpp
    src/settings/ui_themes.cpp
    src/settings/recent_games.cpp
    src/settings/rewind_setup.cpp
    src/settings/shader_params.cpp
    src/settings/shader_presets.cpp
    src/settings/state_undo.cpp
    # ui/: the UI's own core (the rest is in piccolo_logic, below)
    src/ui/button_guide.cpp
    src/ui/button_names.cpp
    src/ui/bytes_text.cpp
    src/ui/file_name_filter.cpp
    src/ui/help_sections.cpp
    src/ui/ui.cpp
    src/ui/ui_picture.cpp
    src/ui/ui_toolkit_imgui.cpp
    src/ui/web_page.cpp
    src/ui/web_quick.cpp
    src/ui/web_quick_remote.cpp
    src/ui/web_shell.cpp
    src/ui/web_input.cpp
    src/ui/web_network.cpp
    src/ui/web_question.cpp
    src/ui/web_system.cpp
    # platform/: what differs by platform (the per-platform files are added below)
    src/platform/android_activity.cpp
    src/platform/bundled_core.cpp
    src/platform/headless.cpp
    src/platform/piccolo_window.cpp
    src/platform/platform.cpp
    src/platform/wayland_seats.cpp
)
if(ANDROID)
    # Android (hosts-common's cmake/android-toolchain.cmake, android/build-apk.sh):
    # the same piccolo as libmain.so, which SDL's Java activity loads and whose
    # SDL_main (app/main.cpp's main, renamed by SDL_main.h) it calls.
    add_library(piccolo SHARED ${PICCOLO_SOURCES} src/platform/bundled_files_android.cpp src/platform/web_pad.cpp)
    set_target_properties(piccolo PROPERTIES
        OUTPUT_NAME "main"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")   # where build-apk.sh picks it up
    target_link_libraries(piccolo PRIVATE android log)
    # Test libretro goes into the APK too (build-apk.sh), when its submodule is there.
    if(TARGET test_libretro)
        add_dependencies(piccolo test_libretro)
        set_target_properties(test_libretro PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    endif()
elseif(EMSCRIPTEN)
    # The browser build (web/build.sh): one wasm per core, the core's static
    # archive linked in (web/build-core.sh), registered under its file name.
    set(PICCOLO_LINKED_CORE "" CACHE FILEPATH "The core's static archive linked into the browser build")
    set(PICCOLO_LINKED_CORE_FILE "" CACHE STRING "The file name the linked core answers to (e.g. sameboy_libretro.so)")
    if(NOT EXISTS "${PICCOLO_LINKED_CORE}" OR PICCOLO_LINKED_CORE_FILE STREQUAL "")
        message(FATAL_ERROR "The browser build needs PICCOLO_LINKED_CORE (an archive) and PICCOLO_LINKED_CORE_FILE (see web/build.sh)")
    endif()
    add_executable(piccolo ${PICCOLO_SOURCES} src/platform/bundled_files_web.cpp src/platform/web_pad_web.cpp
                           src/platform/web_shell_web.cpp)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/piccolo_linked_core.h"
         "// Generated by CMake (PICCOLO_LINKED_CORE_FILE). Do not edit.\n#pragma once\n"
         "constexpr const char* PICCOLO_LINKED_CORE_FILE = \"${PICCOLO_LINKED_CORE_FILE}\";\n")
    # The link cable's more consoles, each a copy of the core with its own
    # names (web/build.sh, app_second.h): PICCOLO_LINKED_CORE_COPIES, console 2's first.
    set(PICCOLO_LINKED_CORE_COPIES "" CACHE STRING "The core's copies for link consoles 2, 3 and 4 (objects)")
    list(LENGTH PICCOLO_LINKED_CORE_COPIES PICCOLO_LINKED_CONSOLES)
    math(EXPR PICCOLO_LINKED_CONSOLES "${PICCOLO_LINKED_CONSOLES} + 1")   # and the game's
    host_libretro_add_linked(host_libretro_linked ${PICCOLO_LINKED_CONSOLES})
    target_link_libraries(piccolo PRIVATE host_libretro_linked "${PICCOLO_LINKED_CORE}" ${PICCOLO_LINKED_CORE_COPIES})
else()
    add_executable(piccolo ${PICCOLO_SOURCES} src/platform/bundled_files.cpp src/platform/web_pad.cpp)
endif()

# UI text: src/ui/strings.txt is the one English source. The build turns it into
# the string IDs (enum class Str), the English table and piccolo.pot (the
# translators' template), all in the build folder.
set(PICCOLO_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
    OUTPUT "${PICCOLO_GENERATED}/piccolo_strings.h" "${PICCOLO_GENERATED}/piccolo_strings.cpp"
           "${PICCOLO_GENERATED}/piccolo.pot"
    COMMAND multitap_strings_generator "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/strings.txt" piccolo "${PICCOLO_GENERATED}"
    DEPENDS multitap_strings_generator "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/strings.txt"
    COMMENT "Generating piccolo's string IDs from strings.txt"
    VERBATIM)

# piccolo's logic with no GUI: the settings rows' view state, the UI modes,
# the UI text, the menus as data and the screen effects' rules. Built without ImGui's include path (it links frontend_settings,
# not frontend_common), so a stray #include "imgui.h" here fails to compile:
# the separation doesn't depend on anyone remembering it. The windows' drawing
# stays in the piccolo target.
add_library(piccolo_logic STATIC
    src/settings/settings_view.cpp
    src/settings/touch_scopes.cpp
    src/ui/piccolo_text.cpp
    src/ui/ui_mode.cpp
    src/ui/background_plan.cpp
    src/ui/menus.cpp
    src/ui/tour.cpp
    src/ui/panel_levels.cpp
    src/widgets/screen_effects.cpp
    src/ui/screen_layout.cpp
    "${PICCOLO_GENERATED}/piccolo_strings.cpp"
)
# src/'s folders: files include each other by name alone.
# (src/ itself has app_icon.h and piccolo.rc.in: hosts-common's make_app_icon.py writes them there.)
set(PICCOLO_SOURCE_FOLDERS "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/src/app" "${CMAKE_CURRENT_SOURCE_DIR}/src/windows" "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets" "${CMAKE_CURRENT_SOURCE_DIR}/src/net" "${CMAKE_CURRENT_SOURCE_DIR}/src/input" "${CMAKE_CURRENT_SOURCE_DIR}/src/settings" "${CMAKE_CURRENT_SOURCE_DIR}/src/ui" "${CMAKE_CURRENT_SOURCE_DIR}/src/platform")
target_include_directories(piccolo_logic PUBLIC ${PICCOLO_SOURCE_FOLDERS} "${PICCOLO_GENERATED}")
target_link_libraries(piccolo_logic PUBLIC frontend_settings libretro_api retroui_core)   # retroui_core: the icons' names (panel_levels.h)
multitap_set_project_flags(piccolo_logic)
target_link_libraries(piccolo PRIVATE piccolo_logic)

# Translations (lang/<code>.po) next to the program, in the build folder and
# in piccolo's own folder.
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "$<TARGET_FILE_DIR:piccolo>/lang"
    VERBATIM)
if(_piccolo_install)
    add_custom_target(copy_piccolo_lang ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "${_piccolo_install}/lang"
        DEPENDS piccolo
        COMMENT "Copying piccolo's translations to ${_piccolo_install}/lang"
        VERBATIM)
endif()

# Controller layouts (layouts/<id>.cfg) next to the program and in piccolo's
# folder, like the translations: anyone can add one (see input_layouts.h).
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/layouts" "$<TARGET_FILE_DIR:piccolo>/layouts"
    VERBATIM)
if(_piccolo_install)
    add_custom_target(copy_piccolo_layouts ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/layouts" "${_piccolo_install}/layouts"
        DEPENDS piccolo
        COMMENT "Copying piccolo's controller layouts to ${_piccolo_install}/layouts"
        VERBATIM)
endif()

# Interface themes (themes/<name>.cfg) next to the program and in piccolo's
# folder, like the layouts: anyone can add one (see themes/example.cfg).
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/themes" "$<TARGET_FILE_DIR:piccolo>/themes"
    VERBATIM)
if(_piccolo_install)
    add_custom_target(copy_piccolo_themes ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/themes" "${_piccolo_install}/themes"
        DEPENDS piccolo
        COMMENT "Copying piccolo's interface themes to ${_piccolo_install}/themes"
        VERBATIM)
endif()

# piccolo's own shader presets (pass 0 and the final scale, shared with
# piccoletto: frontends-common's shaders/picture) in shaders/ next to the
# program and in piccolo's folder, like the themes.
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${FRONTENDS_COMMON_PICTURE_SHADERS}" "$<TARGET_FILE_DIR:piccolo>/shaders"
    VERBATIM)
if(_piccolo_install)
    add_custom_target(copy_piccolo_shaders ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${FRONTENDS_COMMON_PICTURE_SHADERS}" "${_piccolo_install}/shaders"
        DEPENDS piccolo
        COMMENT "Copying piccolo's shader presets to ${_piccolo_install}/shaders"
        VERBATIM)
endif()

# The curated presets (deps/piccolo-shaders: a trimmed branch of libretro's
# slang-shaders, each file under its own license) go to shaders/presets/, where
# the shader picker opens. Optional: without the submodule only our own presets
# ship. Its .git file is left out.
set(PICCOLO_PRESETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders")
if(EXISTS "${PICCOLO_PRESETS_DIR}/LICENSES")
    add_custom_command(TARGET piccolo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLO_PRESETS_DIR} -DDESTINATION=$<TARGET_FILE_DIR:piccolo>/shaders/presets
                -P "${MULTITAP_COPY_PRESETS_SCRIPT}"
        VERBATIM)
    if(_piccolo_install)
        add_custom_target(copy_piccolo_presets ALL
            COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLO_PRESETS_DIR} -DDESTINATION=${_piccolo_install}/shaders/presets
                    -P "${MULTITAP_COPY_PRESETS_SCRIPT}"
            DEPENDS piccolo
            COMMENT "Copying the curated shader presets to ${_piccolo_install}/shaders/presets"
            VERBATIM)
    endif()
else()
    message(STATUS "piccolo: deps/piccolo-shaders not checked out, no curated shader presets")
endif()

# The OpenGL ES presets (deps/piccolo-shaders-legacy, MIT: CRT MASK, DOT,
# LCD3X, SCANLINES; the same ones piccoletto uses) go to shaders/gl/presets/,
# where the picker opens on GLES (legacy APK, the browser). pass 0 and the
# scale presets stay in shaders/gl/. Optional like the slang ones.
set(PICCOLO_GL_PRESETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders-legacy")
if(EXISTS "${PICCOLO_GL_PRESETS_DIR}/LICENSE")
    add_custom_command(TARGET piccolo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLO_GL_PRESETS_DIR} -DDESTINATION=$<TARGET_FILE_DIR:piccolo>/shaders/gl/presets
                -P "${MULTITAP_COPY_PRESETS_SCRIPT}"
        VERBATIM)
    if(_piccolo_install)
        add_custom_target(copy_piccolo_gl_presets ALL
            COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLO_GL_PRESETS_DIR} -DDESTINATION=${_piccolo_install}/shaders/gl/presets
                    -P "${MULTITAP_COPY_PRESETS_SCRIPT}"
            DEPENDS piccolo
            COMMENT "Copying the OpenGL ES shader presets to ${_piccolo_install}/shaders/gl/presets"
            VERBATIM)
    endif()
else()
    message(STATUS "piccolo: deps/piccolo-shaders-legacy not checked out, no OpenGL ES shader presets")
endif()

# Nayuki's QR Code generator (deps/qrcodegen, MIT): src/widgets/qr_view.cpp. Not shown
# anywhere since pairing went the other way (2026-11-22); kept for links to
# come (a QR to join a game from the lobby). Its C file only (no demo, no tests).
add_library(multitap_dep_qrcodegen STATIC "${MULTITAP_DEPS_DIR}/qrcodegen/c/qrcodegen.c")
target_include_directories(multitap_dep_qrcodegen SYSTEM PUBLIC "${MULTITAP_DEPS_DIR}/qrcodegen/c")

target_link_libraries(piccolo PRIVATE frontend_libretro frontend_net retroui multitap_dep_qrcodegen multitap_dep_miniz)
# The guest links' card goes up with net_http (where there's a backend).
if(TARGET frontend_download)
    target_link_libraries(piccolo PRIVATE frontend_download)
    target_compile_definitions(piccolo PRIVATE PICCOLO_GUEST_CARD=1)
endif()

# Windows: the .exe's icon, as a resource (assets/windows/piccolo.ico, made by
# hosts-common's tools/make_app_icon.py from the same PNGs as the window icon).
if(WIN32)
    # A GUI program: no console window on a double click. From a terminal,
    # app_console_attach (frontends-common) shows its text there.
    set_target_properties(piccolo PROPERTIES WIN32_EXECUTABLE ON)
    # A debug build is piccolo-debug.exe: copied to piccolo's folder it sits
    # next to the normal one (Andrés, 2026-12-25). It is a console program: it
    # always opens with its log window, and writes piccolo-debug.log (app_log.cpp).
    if(CMAKE_BUILD_TYPE MATCHES "^(Debug|RelWithDebInfo)$")
        set_target_properties(piccolo PROPERTIES OUTPUT_NAME piccolo-debug WIN32_EXECUTABLE OFF)
        target_compile_definitions(piccolo PRIVATE PICCOLO_WINDOWS_DEBUG=1)
    endif()
    enable_language(RC)
    set(PICCOLO_ICO "${CMAKE_CURRENT_SOURCE_DIR}/assets/windows/piccolo.ico")
    configure_file(src/piccolo.rc.in "${PICCOLO_GENERATED}/piccolo.rc" @ONLY)
    target_sources(piccolo PRIVATE "${PICCOLO_GENERATED}/piccolo.rc")
    set_source_files_properties("${PICCOLO_GENERATED}/piccolo.rc" PROPERTIES OBJECT_DEPENDS "${PICCOLO_ICO}")
endif()

# MULTITAP_DRMINGW: Dr. Mingw's two DLLs next to the .exe (frontends-common's app_crash_log.h).
frontends_common_copy_crash_log(piccolo "${_piccolo_install}")

# piccolo's version: piccolo_version.h,
# PICCOLO_VERSION. The branch suffix is piccolo's own branch.
set(PICCOLO_VERSION_BASE 0.3.5)
multitap_version(PICCOLO_VERSION ${PICCOLO_VERSION_BASE} "${CMAKE_CURRENT_SOURCE_DIR}")
multitap_write_version_header("${PICCOLO_GENERATED}" piccolo PICCOLO_VERSION "${PICCOLO_VERSION}")
# piccolo_commit.h, PICCOLO_COMMIT: the commit, for MENU > DEBUG.
multitap_write_commit_header("${PICCOLO_GENERATED}" piccolo PICCOLO_COMMIT "${CMAKE_CURRENT_SOURCE_DIR}")
message(STATUS "piccolo ${PICCOLO_VERSION}")

multitap_set_project_flags(piccolo)
if(EMSCRIPTEN)
    # The browser build (web/build.sh, docs/wasm.md): piccolo.js + piccolo.wasm.
    # WebGL 2 only (the GLES 3 path asks SDL for an ES 3.0 context). With
    # pthreads: every object is built with -pthread (web/build.sh), the link
    # needs it too. Fixed memory, no growth: with threads, growing memory makes
    # every JS access to it slow (Emscripten warns), and iOS browsers refuse a
    # threaded module without a maximum anyway (SDL's README-emscripten.md).
    # 256 MiB is plenty for SameBoy; bigger cores may need more (per core later).
    # A core linked for several consoles gets 512: four Game Boy Advances with
    # a 32 MiB game each keep the file and the core's own copy of it.
    set(PICCOLO_WEB_MEMORY 256mb)
    if(PICCOLO_LINKED_CONSOLES GREATER 1)
        set(PICCOLO_WEB_MEMORY 512mb)
    endif()
    # Threads: 6 for piccolo (two of them come and go: a game of another
    # device, the cache's size), and one for each more console. The main thread
    # waits for a console that takes turns, so its thread must be there already;
    # one more, because a stopped console's comes back only at the next loop.
    set(PICCOLO_WEB_THREADS 6)
    if(PICCOLO_LINKED_CONSOLES GREATER 1)
        math(EXPR PICCOLO_WEB_THREADS "6 + ${PICCOLO_LINKED_CONSOLES}")
    endif()
    target_link_options(piccolo PRIVATE
        -pthread
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        -sINITIAL_MEMORY=${PICCOLO_WEB_MEMORY}
        # Emscripten's default stack is 64 KiB; piccolo and cores expect a
        # desktop-sized one (host-libretro keeps a few KB of paths on it).
        -sSTACK_SIZE=1mb -sDEFAULT_PTHREAD_STACK_SIZE=1mb
        # The page writes the files people open into the virtual filesystem.
        -sEXPORTED_RUNTIME_METHODS=FS,ENV,ccall
        # WasmFS (in memory): files used from threads without going through the
        # main thread. piccolo's folder is kept on OPFS by the page
        # (frontends-common's app_storage, web/multitap-storage.js). Threads come from a pool
        # started with the page: one started later would need the main thread
        # to go back to the browser first.
        -sWASMFS -sPTHREAD_POOL_SIZE=${PICCOLO_WEB_THREADS}
        # The files piccolo ships next to its program (bundled_files_web.cpp:
        # the root of the virtual filesystem), packed into piccolo.data.
        "--preload-file=${FRONTENDS_COMMON_PICTURE_SHADERS}/gl@/shaders/gl"
        # The OpenGL ES presets (deps/piccolo-shaders-legacy) where the
        # desktop build copies them, without the submodule's .git file.
        "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders-legacy@/shaders/gl/presets"
        "--exclude-file=${CMAKE_CURRENT_SOURCE_DIR}/deps/piccolo-shaders-legacy/.git"
        "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/lang@/lang"
        "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/layouts@/layouts"
        "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/themes@/themes"
        # Debug builds: Emscripten's run-time checks and function names in stacks.
        $<$<CONFIG:Debug>:-sASSERTIONS=2>)
    return()   # nothing else (tools, tests) is built for the browser
endif()
if(ANDROID)
    return()   # the APK needs only libmain.so (and Test libretro); no tools or tests
endif()
multitap_copy_after_build(piccolo "${_piccolo_install}")

# Development tool: what remote play's lossless codec (frame_delta.h) sends for a
# real game, and its cost (netcode milestone 6).
add_executable(stream_measure tools/stream_measure.cpp tools/measure_common.cpp)
target_link_libraries(stream_measure PRIVATE host_libretro frontend_common)
multitap_set_project_flags(stream_measure)

# Development tool: which netplay mode (rollback / delay / stream) a core and
# game are good for: determinism, exact states, their cost (instrumented runs).
add_executable(netplay_measure tools/netplay_measure.cpp tools/measure_common.cpp)
target_link_libraries(netplay_measure PRIVATE host_libretro frontend_common)
multitap_set_project_flags(netplay_measure)


# One of piccolo's tests (tests/<name>_test.cpp): the program
# piccolo_<name>_test built from SOURCES (the test's file first, then what it
# checks from src/), with src/'s folders to include from, linked with LIBS,
# with the project's flags; the CTest test piccolo_<name> runs it with ARGS.
# It fails on a FAIL line or a sanitizer's report; PASS (a regular
# expression), when given, is the line it must also print to pass.
#   piccolo_add_test(<name> SOURCES <files>... LIBS <targets>... [ARGS <arguments>...] [PASS <regex>])
function(piccolo_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 TEST "" "PASS" "SOURCES;LIBS;ARGS")
    set(target "piccolo_${name}_test")
    add_executable(${target} ${TEST_SOURCES})
    target_include_directories(${target} PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(${target} PRIVATE host_test ${TEST_LIBS})
    multitap_set_project_flags(${target})
    add_test(NAME "piccolo_${name}" COMMAND ${target} ${TEST_ARGS})
    set_tests_properties("piccolo_${name}" PROPERTIES
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")
    if(DEFINED TEST_PASS)
        set_tests_properties("piccolo_${name}" PROPERTIES PASS_REGULAR_EXPRESSION "${TEST_PASS}")
    endif()
endfunction()

if(MULTITAP_BUILD_TESTS)

    # The UI text against the translations and the font (missing translations,
    # stale keys, characters the font can't draw). Unknown keys in a .po are
    # reported in the log too.
    add_executable(piccolo_strings_check tools/strings_check.cpp "${PICCOLO_GENERATED}/piccolo_strings.cpp")
    target_include_directories(piccolo_strings_check PRIVATE "${PICCOLO_GENERATED}")
    target_link_libraries(piccolo_strings_check PRIVATE frontend_common retroui_font)
    multitap_set_project_flags(piccolo_strings_check)
    add_test(NAME piccolo_strings COMMAND piccolo_strings_check "${CMAKE_CURRENT_SOURCE_DIR}/lang" es)
    set_tests_properties(piccolo_strings PROPERTIES
        FAIL_REGULAR_EXPRESSION "some keys are unknown|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The OpenGL ES presets (frontends-common's shaders/picture/gl: pass 0 and the scale presets, and
    # deps/piccolo-shaders-legacy when checked out) compile and run (needs a
    # display; skipped without).
    add_executable(piccolo_gl_presets_check tools/gl_presets_check.cpp)
    target_link_libraries(piccolo_gl_presets_check PRIVATE frontend_common)
    multitap_set_project_flags(piccolo_gl_presets_check)
    if(EXISTS "${PICCOLO_GL_PRESETS_DIR}/LICENSE")
        add_test(NAME piccolo_gl_presets COMMAND piccolo_gl_presets_check "${FRONTENDS_COMMON_PICTURE_SHADERS}/gl"
                                                 "${PICCOLO_GL_PRESETS_DIR}")
    else()
        add_test(NAME piccolo_gl_presets COMMAND piccolo_gl_presets_check "${FRONTENDS_COMMON_PICTURE_SHADERS}/gl")
    endif()
    set_tests_properties(piccolo_gl_presets PROPERTIES
                         SKIP_RETURN_CODE 77
                         PASS_REGULAR_EXPRESSION "gl presets: all [0-9]+ load, run and come out even"
                         FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The main menu by keys: entering a submenu puts the focus on its first entry.
    piccolo_add_test(menu_focus SOURCES tests/menu_focus_test.cpp src/windows/mobile_home.cpp src/windows/panel_strip.cpp LIBS piccolo_logic retroui
                     SDL3::SDL3 PASS "menu focus: all checks passed")

    # MAP CONTROLLER: no role's, button's or layout's name leaves the window, in English and Spanish.
    piccolo_add_test(map_text SOURCES tests/map_text_test.cpp src/windows/map_window.cpp src/input/map_result.cpp
                     src/ui/ui_toolkit_imgui.cpp LIBS piccolo_logic frontend_common retroui SDL3::SDL3
                     ARGS "${CMAKE_CURRENT_SOURCE_DIR}" PASS "map text: all checks passed")

    # The UI modes' pure core (ui_mode.h): modes, windows and widgets opening and closing, no GUI.
    piccolo_add_test(ui_mode SOURCES tests/ui_mode_test.cpp LIBS piccolo_logic)
    # Android: what goes on behind the other apps, and what the notification says (background_plan.h), no GUI.
    piccolo_add_test(background_plan SOURCES tests/background_plan_test.cpp LIBS piccolo_logic)
    # The first start's tour (tour.h): its texts with their keys, and the card always whole and clear of its target.
    piccolo_add_test(tour SOURCES tests/tour_test.cpp LIBS piccolo_logic ARGS "${CMAKE_CURRENT_SOURCE_DIR}"
                     PASS "tour: all checks passed")
    piccolo_add_test(idle_pace SOURCES tests/idle_pace_test.cpp LIBS frontend_common_core PASS "idle pace: all checks passed")

    # The link cable's console names (link_names.h): GBA 2, GAME BOY ADVANCE 2.
    piccolo_add_test(link_names SOURCES tests/link_names_test.cpp src/ui/link_names.cpp PASS "link names: all checks passed")
    # START on a link console's port (link_start.h): it opens the choice, never the game's START.
    piccolo_add_test(link_start SOURCES tests/link_start_test.cpp src/input/link_start.cpp PASS "link start: all checks passed")
    # A link console played on a device away (link_away.h): CONNECTING first, back at once, called off, a pulse.
    piccolo_add_test(link_away SOURCES tests/link_away_test.cpp src/net/link_away.cpp LIBS frontend_common_core
                     PASS "link away: all checks passed")
    # A link console's save (link_saves.h): own folder for the same game, the game's save for another, the old one brought.
    piccolo_add_test(link_saves SOURCES tests/link_saves_test.cpp src/settings/link_saves.cpp src/net/device_saves.cpp
                     LIBS frontend_libretro frontend_net host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/link_saves_test"
                     PASS "link saves: all checks passed")
    # A game's four saves (save_files.h): where each is, a newer one elsewhere, where a copy goes.
    piccolo_add_test(save_files SOURCES tests/save_files_test.cpp src/settings/save_files.cpp src/settings/link_saves.cpp
                     src/net/device_saves.cpp LIBS frontend_libretro frontend_net host_common
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/save_files_test" PASS "save files: all checks passed")
    # The link request card (link_request.h): 3 s of tries, P1's START held, once a minute, CANCEL silences.
    piccolo_add_test(link_request SOURCES tests/link_request_test.cpp src/input/link_request.cpp LIBS frontend_common_core
                     PASS "link request: all checks passed")

    # The settings rows as plain data (settings_view.h): what a row shows at each scope, how an action lands.
    piccolo_add_test(settings_view SOURCES tests/settings_view_test.cpp LIBS piccolo_logic
                     PASS "settings view: all checks passed")

    # SETTINGS and INPUT draw the rows settings_layout.h lists, in its order (headless ImGui).
    piccolo_add_test(settings_layout
                     SOURCES tests/settings_layout_test.cpp src/windows/settings_window.cpp src/windows/input_window.cpp
                             src/windows/settings_pages.cpp src/windows/panel_strip.cpp src/windows/settings_ui.cpp
                             src/windows/net_window.cpp src/windows/net_caps_ui.cpp src/net/speed_summary.cpp
                             src/input/bind_capture.cpp src/ui/button_names.cpp src/ui/bytes_text.cpp src/ui/ui_toolkit_imgui.cpp
                             src/settings/settings_layout.cpp src/settings/piccolo_settings.cpp src/settings/ui_size_labels.cpp
                             src/settings/ui_themes.cpp src/platform/platform.cpp
                     LIBS piccolo_logic frontend_common_core retroui imgui host_common SDL3::SDL3 frontend_net frontend_libretro
                     PASS "settings layout: all checks passed")

    # SETTINGS in the browser's page (web_shell.h): the documents, their revisions, and the page's commands.
    piccolo_add_test(web_shell
                     SOURCES tests/web_shell_test.cpp src/ui/web_page.cpp src/ui/web_quick.cpp src/ui/web_quick_remote.cpp src/ui/web_shell.cpp
                             src/windows/netplay_room_text.cpp src/net/guest_session.cpp src/net/guest_card.cpp
                             src/net/game_rooms.cpp src/net/link_join.cpp
                             src/ui/web_input.cpp src/ui/web_network.cpp src/ui/web_question.cpp
                             src/ui/web_system.cpp src/ui/help_sections.cpp src/widgets/quick_menu_pages.cpp
                             src/windows/input_window.cpp src/windows/settings_pages.cpp src/windows/panel_strip.cpp src/windows/net_caps_ui.cpp src/windows/net_window.cpp
                             src/windows/pair_window.cpp src/windows/settings_ui.cpp src/net/pairing.cpp src/net/device_pick.cpp src/net/speed_summary.cpp
                             src/input/bind_capture.cpp src/ui/button_names.cpp src/ui/bytes_text.cpp src/widgets/hud_action.cpp src/ui/ui_toolkit_imgui.cpp
                             src/widgets/fps_meter.cpp src/windows/core_options_ui_state.cpp
                             src/settings/settings_layout.cpp
                             src/settings/piccolo_settings.cpp src/settings/ui_size_labels.cpp src/settings/ui_themes.cpp
                             src/platform/platform.cpp
                     LIBS piccolo_logic frontend_common_core retroui imgui host_common SDL3::SDL3 frontend_net frontend_libretro
                     PASS "web shell: all checks passed")

    # How piccolo.cfg keeps the interface theme (ui_theme names it; the colors are never saved).
    piccolo_add_test(theme_settings
                     SOURCES tests/theme_settings_test.cpp src/settings/ui_themes.cpp src/settings/piccolo_settings.cpp
                             src/platform/platform.cpp
                     LIBS piccolo_logic retroui host_common SDL3::SDL3
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/theme_settings_scratch" "${CMAKE_CURRENT_SOURCE_DIR}/themes"
                     PASS "theme settings: all checks passed")

    # What piccolo.cfg keeps and how it is read back (LATENCY's presets, SNOW, NETPLAY's room, STATISTICS' place).
    piccolo_add_test(settings_kept
                     SOURCES tests/settings_kept_test.cpp src/settings/piccolo_settings.cpp src/platform/platform.cpp
                     LIBS piccolo_logic multitap_net retroui host_common SDL3::SDL3
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/settings_kept_scratch"
                     PASS "settings kept: all checks passed")

    # UI SIZE's choices named by the scale each gives, their order and the saved values; HELP TEXT SIZE.
    piccolo_add_test(ui_size_labels
                     SOURCES tests/ui_size_labels_test.cpp src/settings/ui_size_labels.cpp src/settings/piccolo_settings.cpp
                             src/platform/platform.cpp
                     LIBS piccolo_logic retroui host_common SDL3::SDL3
                     PASS "ui size labels: all checks passed")

    # PICTURE SETTINGS: what COLOR and GEOMETRY grey, at the scope being edited.
    piccolo_add_test(image_window SOURCES tests/image_window_test.cpp src/windows/image_window_state.cpp
                     src/settings/piccolo_settings.cpp src/platform/platform.cpp
                     LIBS piccolo_logic retroui host_common SDL3::SDL3
                     PASS "image window: all checks passed")

    # ... and walked whole with the arrows (headless ImGui).
    piccolo_add_test(image_window_nav SOURCES tests/image_window_nav_test.cpp src/windows/image_window.cpp
                     src/windows/adjust_panel.cpp src/windows/params_window.cpp src/settings/shader_params.cpp
                     src/windows/image_window_state.cpp src/windows/settings_ui.cpp src/settings/settings_view.cpp
                     src/settings/piccolo_settings.cpp src/platform/platform.cpp
                     LIBS piccolo_logic retroui host_common SDL3::SDL3 imgui
                     PASS "image window arrows: all checks passed")

    # The screen effects (screen_effects.h): when SNAP and SHUTTER start and end, their curves, EFFECTS. No window.
    piccolo_add_test(screen_effects SOURCES tests/screen_effects_test.cpp LIBS piccolo_logic
                     PASS "screen effects: all checks passed")
    # STATISTICS' numbers and card (fps_meter.h): its levels, what turns amber or red. No window.
    piccolo_add_test(fps_meter SOURCES tests/fps_meter_test.cpp src/widgets/fps_meter.cpp LIBS piccolo_logic retroui imgui
                     PASS "fps meter: all checks passed")
    piccolo_add_test(screen_layout SOURCES tests/screen_layout_test.cpp LIBS piccolo_logic
                     PASS "screen layout: all checks passed")

    # The recent games list (recent_games.h): order, the limit, labels, save and load.
    piccolo_add_test(recent_games SOURCES tests/recent_games_test.cpp src/settings/recent_games.cpp
                     LIBS frontend_libretro ARGS "${CMAKE_CURRENT_BINARY_DIR}/recent_games_test")

    # The CONTINUE card's model: which card for which files, its record, the dates.
    piccolo_add_test(continue_card SOURCES tests/continue_card_test.cpp src/settings/continue_card.cpp
                     LIBS host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/continue_card_test"
                     PASS "continue card: all checks passed")

    # UNDO SAVE STATE's files: the slot and its undo swapped, no core.
    piccolo_add_test(state_undo SOURCES tests/state_undo_test.cpp src/settings/state_undo.cpp
                     LIBS host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/state_undo_test"
                     PASS "state undo: all checks passed")

    # The DVR widget's input on host-libretro's test core, no window: REWIND held and let go, the two holds,
    # Escape at once, the question before a fork that would lose a timeline.
    if(TARGET test_core)
        piccolo_add_test(dvr_widget SOURCES tests/dvr_widget_test.cpp src/widgets/dvr_widget.cpp src/ui/button_names.cpp src/ui/button_guide.cpp
                         LIBS piccolo_logic retroui frontend_libretro SDL3::SDL3 ARGS "$<TARGET_FILE:test_core>"
                         PASS "dvr widget: all checks passed")
        # NETPLAY's ROLLBACK: two devices, each its own copy of the test core, over a made-up network that
        # delays, loses and shuffles packets; no window and no sockets.
        piccolo_add_test(rollback_play SOURCES tests/rollback_play_test.cpp tests/two_devices.cpp src/net/rollback_play.cpp src/net/cable_console.cpp
                         LIBS frontend_common frontend_net frontend_libretro host_libretro
                         ARGS "$<TARGET_FILE:test_core>" "${CMAKE_CURRENT_BINARY_DIR}/rollback_play_test"
                         PASS "rollback play: all checks passed")
        # The same over the real services (UDP on loopback, their threads), a few seconds in real time.
        piccolo_add_test(rollback_net SOURCES tests/rollback_net_test.cpp src/net/rollback_play.cpp src/net/cable_console.cpp
                         LIBS frontend_common frontend_net frontend_libretro host_libretro
                         ARGS "$<TARGET_FILE:test_core>" "${CMAKE_CURRENT_BINARY_DIR}/rollback_net_test"
                         PASS "rollback net: all checks passed")
    endif()
    # NETPLAY's LINK CABLE over that made-up network: both consoles on both devices, whichever cable the core takes.
    foreach(kind bus direct)
        if(TARGET test_link_core_${kind})
            piccolo_add_test(cable_play_${kind} SOURCES tests/cable_play_test.cpp tests/two_devices.cpp src/net/rollback_play.cpp src/net/cable_console.cpp
                             LIBS frontend_common frontend_net frontend_libretro host_libretro
                             ARGS "$<TARGET_FILE:test_link_core_${kind}>" "${CMAKE_CURRENT_BINARY_DIR}/cable_play_${kind}"
                             PASS "cable play: all checks passed")
        endif()
    endforeach()
    # ...and over the real services, as rollback_net.
    if(TARGET test_link_core_bus)
        piccolo_add_test(cable_net SOURCES tests/rollback_net_test.cpp src/net/rollback_play.cpp src/net/cable_console.cpp
                         LIBS frontend_common frontend_net frontend_libretro host_libretro
                         ARGS "$<TARGET_FILE:test_link_core_bus>" "${CMAKE_CURRENT_BINARY_DIR}/cable_net_test" cable
                         PASS "rollback net: all checks passed")
    endif()
    # The other player's game among this device's files: folders, zips, the same size, a search stopped.
    piccolo_add_test(game_finder SOURCES tests/game_finder_test.cpp src/net/game_finder.cpp src/net/netplay_link.cpp
                     LIBS frontend_common frontend_net frontend_libretro host_libretro multitap_dep_miniz
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/game_finder_test"
                     PASS "game finder: all checks passed")

    # A game that lives on another device: its address, the files a disc names, whose saves are whose.
    piccolo_add_test(device_game_rules SOURCES tests/device_game_rules_test.cpp src/net/device_address.cpp
                             src/net/device_saves.cpp src/net/game_file_list.cpp
                     LIBS frontend_net host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/device_game_rules_test"
                     PASS "device game rules: all checks passed")
    # ...and getting it ready to start, from a made-up device: the cache, several files, the saves, CANCEL.
    set(DEVICE_GAME_SOURCES src/net/device_game.cpp src/net/device_browse.cpp src/net/device_address.cpp src/net/device_saves.cpp src/net/game_file_list.cpp)
    piccolo_add_test(device_game SOURCES tests/device_game_test.cpp ${DEVICE_GAME_SOURCES}
                     LIBS frontend_common frontend_net frontend_libretro host_libretro
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/device_game_test"
                     PASS "device game: all checks passed")
    # ...and over the real connection, on loopback.
    piccolo_add_test(device_game_link SOURCES tests/device_game_link_test.cpp src/net/device_game_link.cpp ${DEVICE_GAME_SOURCES}
                     LIBS frontend_common frontend_net frontend_libretro host_libretro
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/device_game_link_test"
                     PASS "device game link: all checks passed")

    # The shaders' own parameters: the values by shader and SCOPE, and their order.
    piccolo_add_test(shader_params SOURCES tests/shader_params_test.cpp src/settings/shader_params.cpp
                     src/settings/piccolo_settings.cpp src/platform/platform.cpp
                     LIBS piccolo_logic frontend_common_core retroui host_common SDL3::SDL3
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/shader_params_scratch")
    # The shader presets' folders and list (shader_presets.h): the user's and the shipped ones together.
    piccolo_add_test(shader_presets SOURCES tests/shader_presets_test.cpp src/settings/shader_presets.cpp
                     LIBS host_common SDL3::SDL3 ARGS "${CMAKE_CURRENT_BINARY_DIR}/shader_presets_test"
                     PASS "shader presets: all checks passed")

    # How controls are named (the DVR's hints, INPUT): layouts, SDL's labels, the font's glyphs. No SDL.
    piccolo_add_test(button_names SOURCES tests/button_names_test.cpp src/ui/button_names.cpp
                     LIBS frontend_common retroui_font ARGS "${CMAKE_CURRENT_SOURCE_DIR}/layouts"
                     PASS "button names: all checks passed")

    # The button guide: who drives the menus, the line's items.
    piccolo_add_test(button_guide SOURCES tests/button_guide_test.cpp src/ui/button_guide.cpp LIBS piccolo_logic
                     PASS "button guide: all checks passed")

    # LOAD GAME with the core asked after: the cores for a file, archives, standalone cores.
    piccolo_add_test(load_game_rules SOURCES tests/load_game_rules_test.cpp src/windows/load_game_rules.cpp LIBS frontend_libretro
                     PASS "load game rules: all checks passed")

    # FILE MANAGER's target paths (MIRROR FOLDER STRUCTURE), no GUI.
    piccolo_add_test(share_paths SOURCES tests/share_paths_test.cpp src/net/share_paths.cpp LIBS frontend_net)

    # FILE MANAGER's layout: two panes on the desktop, one list on a phone, the X1 and small screens.
    piccolo_add_test(file_manager_layout SOURCES tests/file_manager_layout_test.cpp src/windows/file_manager_layout.cpp
                     PASS "file manager layout: all checks passed")

    # FILE MANAGER's browser (panes, a game's saves and states, grey marks, conflicts, copies), no GUI.
    # This side is read from folders made under the scratch folder.
    piccolo_add_test(share_browser
                     SOURCES tests/share_browser_test.cpp src/net/share_browser.cpp src/net/share_paths.cpp
                             src/net/share_local_ops.cpp src/settings/state_undo.cpp
                     LIBS frontend_net host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/share_browser_test"
                     PASS "share browser: all checks passed")

    # A phone's paired link is invisible in piccolo: DEVICES lists only real
    # sessions, nothing is sent to a link (over loopback, files in the scratch folder).
    piccolo_add_test(net_window_links
                     SOURCES tests/net_window_links_test.cpp src/windows/net_window.cpp src/windows/net_caps_ui.cpp src/ui/bytes_text.cpp
                             src/windows/settings_ui.cpp src/net/speed_summary.cpp src/ui/ui_toolkit_imgui.cpp
                             src/settings/settings_view.cpp src/settings/piccolo_settings.cpp src/platform/platform.cpp
                     LIBS piccolo_logic retroui frontend_net host_common SDL3::SDL3 imgui
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/net_window_links_test"
                     PASS "net window links: all checks passed")

    # The pick in FILE MANAGER's and PAIR's device lists, held by address or key while the lists move,
    # and a paired device known not to give us FILE TRANSFER; no GUI, no network.
    piccolo_add_test(device_pick
                     SOURCES tests/device_pick_test.cpp src/net/device_pick.cpp
                     LIBS frontend_net
                     PASS "device pick: all checks passed")

    # FILE MANAGER's connection to another piccolo (the pick, CONNECT, CHECK AGAIN), no GUI and no network.
    piccolo_add_test(share_connect
                     SOURCES tests/share_connect_test.cpp src/net/share_connect.cpp src/net/device_pick.cpp
                             src/net/share_browser.cpp src/net/share_local_ops.cpp src/net/share_paths.cpp
                             src/settings/state_undo.cpp
                     LIBS frontend_net host_common SDL3::SDL3
                     PASS "share connect: all checks passed")

    # LOAD GAME on other devices: what it asks for, lists and picks, archives that come first; no GUI, no network.
    piccolo_add_test(file_picker_devices
                     SOURCES tests/file_picker_devices_test.cpp src/windows/file_picker.cpp src/windows/load_game_page.cpp
                             src/windows/load_game_rules.cpp src/net/device_address.cpp src/ui/bytes_text.cpp
                             src/ui/file_name_filter.cpp src/ui/ui_toolkit_imgui.cpp
                     LIBS piccolo_logic frontend_common frontend_libretro host_libretro retroui frontend_net host_common SDL3::SDL3 imgui
                          multitap_dep_miniz
                     ARGS "${CMAKE_CURRENT_BINARY_DIR}/file_picker_devices_test"
                     PASS "file picker devices: all checks passed")

    # The window of a game on its way from another device: its copy and why it can't start, no GUI.
    piccolo_add_test(device_game_window
                     SOURCES tests/device_game_window_test.cpp src/windows/device_game_window.cpp src/ui/bytes_text.cpp
                             src/ui/ui_toolkit_imgui.cpp
                     LIBS piccolo_logic retroui frontend_net host_common SDL3::SDL3 imgui
                     PASS "device game window: all checks passed")

    # Sizes and speeds as the windows write them, and FILTER's rule, no GUI.
    piccolo_add_test(bytes_text SOURCES tests/bytes_text_test.cpp src/ui/bytes_text.cpp src/ui/file_name_filter.cpp
                     LIBS SDL3::SDL3 PASS "bytes text OK")

    # FILE MANAGER's changes on this piccolo's own folders (copy, rename / move, delete, new folder) on
    # their own thread, the refusals the other device gets too, and the names typed for them; real folders.
    piccolo_add_test(share_local_ops
                     SOURCES tests/share_local_ops_test.cpp src/net/share_local_ops.cpp
                     LIBS frontend_net host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/share_local_ops_test"
                     PASS "share local ops: all checks passed")

    # The speed test's summary of SETTINGS > NETWORK (best clean rate per device, a lower step = a new test), no GUI.
    piccolo_add_test(speed_summary SOURCES tests/speed_summary_test.cpp src/net/speed_summary.cpp LIBS frontend_net
                     PASS "speed summary: all checks passed")

    # CORE MANAGER's UPDATE ALL (the listing filter, the next core, the job's steps) and CAN'T BE USED,
    # no GUI and no network.
    piccolo_add_test(core_update_all SOURCES tests/core_update_all_test.cpp src/net/core_update_all.cpp
                     LIBS piccolo_logic frontend_libretro host_common ARGS "${CMAKE_CURRENT_BINARY_DIR}/core_update_all_test"
                     PASS "core update all: all checks passed")

    # platform.h's functions (the local time), no GUI.
    piccolo_add_test(platform SOURCES tests/platform_test.cpp src/platform/platform.cpp LIBS SDL3::SDL3)

    # The rewind's setup (REWIND settings to the history's configuration, AUTO's verdict), no GUI and no core.
    piccolo_add_test(rewind_setup SOURCES tests/rewind_setup_test.cpp src/settings/rewind_setup.cpp
                     LIBS piccolo_logic frontend_libretro retroui host_common SDL3::SDL3
                     PASS "rewind setup: all checks passed")

    # The pairing process of TOOLS > PAIR (its steps, time-outs and the network's events), no GUI.
    piccolo_add_test(pairing SOURCES tests/pairing_test.cpp src/net/pairing.cpp src/net/device_pick.cpp
                     LIBS piccolo_logic frontend_net)   # piccolo_logic: Str

    # The QUICK MENU's sublists, no GUI.
    piccolo_add_test(quick_menu_pages SOURCES tests/quick_menu_pages_test.cpp src/widgets/quick_menu_pages.cpp
                     LIBS piccolo_logic retroui frontend_net frontend_libretro
                     PASS "quick menu pages: all checks passed")

    # NETPLAY's pages in the one panel: where BACK goes and the page that fits what this device does, no GUI;
    # and drawn, driven by keys, with ImGui but no window or GPU.
    piccolo_add_test(netplay_pages SOURCES tests/netplay_pages_test.cpp src/windows/netplay_pages.cpp
                     LIBS piccolo_logic retroui frontend_net frontend_common
                     PASS "netplay pages: all checks passed")
    piccolo_add_test(netplay_panel
                     SOURCES tests/netplay_panel_test.cpp deps/common/retroui/tests/headless_imgui.cpp
                             src/windows/netplay_panel.cpp src/windows/netplay_pages.cpp src/windows/netplay_text.cpp
                             src/windows/netplay_room_text.cpp src/windows/panel_strip.cpp src/widgets/qr_view.cpp
                             src/net/pairing.cpp src/net/device_pick.cpp src/net/game_rooms.cpp src/net/link_join.cpp
                             src/net/guest_session.cpp src/net/guest_card.cpp
                     LIBS piccolo_logic retroui frontend_net frontend_common multitap_dep_qrcodegen SDL3::SDL3
                     PASS "netplay panel: all checks passed")
    target_include_directories(piccolo_netplay_panel_test PRIVATE deps/common/retroui/tests)

    # SAVE FILE's sheet, drawn and driven by keys, with ImGui but no window or GPU.
    piccolo_add_test(save_file_window
                     SOURCES tests/save_file_window_test.cpp deps/common/retroui/tests/headless_imgui.cpp
                             src/windows/save_file_window.cpp src/ui/ui_toolkit_imgui.cpp
                     LIBS piccolo_logic retroui imgui frontend_common SDL3::SDL3
                     PASS "save file window: all checks passed")
    target_include_directories(piccolo_save_file_window_test PRIVATE deps/common/retroui/tests)

    # ENABLE NETWORK / ENABLE INTERNET DISCOVERY: on for this run only, the setting never written.
    piccolo_add_test(session_switch SOURCES tests/session_switch_test.cpp src/net/session_switch.cpp
                     PASS "session switch: all checks passed")

    # NETPLAY's guest-link session (its preparing time-out, the card's refresh, ending, GUESTS / ROLE), no GUI.
    # The card's upload fails at once without PICCOLO_GUEST_CARD (no HTTP): no beacon is needed.
    piccolo_add_test(guest_session
                     SOURCES tests/guest_session_test.cpp src/net/guest_session.cpp src/net/guest_card.cpp
                             src/net/game_rooms.cpp src/net/link_join.cpp
                     LIBS frontend_net PASS "guest session: all checks passed")

    # Joining a netplay room (the steps, getting ready before asking, the core check, refusals, the host leaving), no GUI.
    piccolo_add_test(link_join SOURCES tests/link_join_test.cpp src/net/link_join.cpp LIBS frontend_net
                     PASS "link join: all checks passed")

    # NETPLAY > GAME ROOMS's rows (both lists, STATUS, FILTER), no GUI.
    piccolo_add_test(game_rooms SOURCES tests/game_rooms_test.cpp src/net/game_rooms.cpp src/net/link_join.cpp LIBS frontend_net
                     PASS "game rooms: all checks passed")

    # The host's card of a device that asks to join, no GUI.
    piccolo_add_test(join_asks SOURCES tests/join_asks_test.cpp src/net/join_asks.cpp src/net/game_rooms.cpp src/net/link_join.cpp
                     LIBS frontend_net PASS "join asks: all checks passed")

    # SET / BIND ALL and the macro recorder (their steps, time-outs and conversion), no GUI and no SDL.
    piccolo_add_test(bind_capture SOURCES tests/bind_capture_test.cpp src/input/bind_capture.cpp LIBS frontend_common
                     PASS "bind capture: all checks passed")

    # HOLD START TO REMAP's decision (its countdown, hold, answers, what keeping the RetroPad writes), no GUI and no SDL.
    # PORT MANAGER's MULTIPORT rules (link, unlink, skip, cycle, ADD MAPPING), no window.
    piccolo_add_test(ports_widget SOURCES tests/ports_widget_test.cpp src/widgets/ports_widget.cpp src/ui/button_names.cpp
                     LIBS piccolo_logic frontend_net retroui PASS "ports widget: all checks passed")

    # Who the session widget shows, and when its names come back, no window.
    piccolo_add_test(session_widget SOURCES tests/session_widget_test.cpp src/widgets/session_widget.cpp
                     LIBS piccolo_logic frontend_net retroui PASS "session widget: all checks passed")

    # Every HUD card with an action: [KEY]o VERB or the finger's words, fitting the card in every language.
    piccolo_add_test(hud_action SOURCES tests/hud_action_test.cpp src/widgets/hud_action.cpp LIBS piccolo_logic retroui
                     ARGS "${CMAKE_CURRENT_SOURCE_DIR}/lang" PASS "hud action: all checks passed")

    piccolo_add_test(remap_prompt SOURCES tests/remap_prompt_test.cpp src/input/remap_prompt.cpp src/input/remap_edit.cpp src/ui/button_names.cpp
                     LIBS frontend_common retroui_font PASS "remap prompt: all checks passed")

    # What a remap lists and REMAP ALL walks per device (descriptors for any device, the fallbacks), no GUI.
    piccolo_add_test(remap_controls SOURCES tests/remap_controls_test.cpp src/input/remap_controls.cpp
                     LIBS piccolo_logic frontend_common host_libretro PASS "remap controls: all checks passed")

    # MACRO CREATOR's step actions (+ STEP, + PAUSE, DELETE, MOVE, FRAMES), no GUI.
    piccolo_add_test(macro_steps SOURCES tests/macro_steps_test.cpp src/input/macro_steps.cpp LIBS frontend_common
                     PASS "macro steps: all checks passed")

    # Which drawing shows a core's emulated controller (the table, the fallback, the lit part).
    piccolo_add_test(pad_pictures SOURCES tests/pad_pictures_test.cpp src/input/pad_pictures.cpp src/input/text_by_language.cpp
                     LIBS frontend_common
                     ARGS "${CMAKE_CURRENT_SOURCE_DIR}/layouts" PASS "pad pictures: all checks passed")

    # The remapper's wizard (its steps, listening, time-out, the UI actions, what it writes and in which scope), no GUI and no SDL.
    piccolo_add_test(remap_wizard
                     SOURCES tests/remap_wizard_test.cpp src/input/remap_wizard.cpp src/input/remapper.cpp src/input/remap_edit.cpp
                             src/input/bind_capture.cpp src/ui/button_names.cpp
                     LIBS frontend_common retroui_font PASS "remap wizard: all checks passed")

    # The remapper's PRESETS: the shipped file, which device each fits, applied over a remap. No GUI.
    piccolo_add_test(remap_presets
                     SOURCES tests/remap_presets_test.cpp src/input/remap_presets.cpp src/input/text_by_language.cpp
                             src/input/remap_edit.cpp
                     LIBS frontend_common ARGS "${CMAKE_CURRENT_SOURCE_DIR}/layouts" PASS "remap presets: all checks passed")

    # The touch pad as a router device (plugging, AUTO hiding, the RetroPad handed over), no GUI and no SDL window.
    piccolo_add_test(touch_device SOURCES tests/touch_device_test.cpp src/input/touch_device.cpp
                     LIBS frontend_common retroui_font PASS "touch device: all checks passed")

    # A hotkey held, or left on by a double tap (FAST FORWARD). No GUI.
    piccolo_add_test(hold_latch SOURCES tests/hold_latch_test.cpp src/input/hold_latch.cpp
                     LIBS frontend_common PASS "hold latch: all checks passed")

    # The overlay's loose buttons and menus played: combos, macros, turbos, hotkeys, keys, the mouse. No GUI.
    piccolo_add_test(overlay_run SOURCES tests/overlay_run_test.cpp src/input/overlay_run.cpp
                     LIBS frontend_common retroui_core PASS "overlay run: all checks passed")

    # The touch pad's STYLEs that ship: their buttons and places, and which one AUTO gives.
    piccolo_add_test(touch_styles SOURCES tests/touch_styles_test.cpp LIBS frontend_common retroui
                     ARGS "${CMAKE_CURRENT_SOURCE_DIR}/layouts" PASS "touch styles: all checks passed")

    # EDIT LAYOUT's SCOPE: each core's, folder's and game's layout in one file, and which one plays. No GUI.
    piccolo_add_test(touch_scopes SOURCES tests/touch_scopes_test.cpp LIBS piccolo_logic PASS "touch scopes: all checks passed")

    # What a finished MAP CONTROLLER writes into the profile (mapping, type, roles, L4 / R4 names), no GUI and no SDL.
    piccolo_add_test(map_result SOURCES tests/map_result_test.cpp src/input/map_result.cpp LIBS frontend_common
                     PASS "map result: all checks passed")

    # The macro recorder (macro_recorder.h): its steps and the recording turned into steps, no GUI and no SDL.
    piccolo_add_test(macro_recorder SOURCES tests/macro_recorder_test.cpp src/input/macro_recorder.cpp
                     LIBS frontend_common PASS "macro recorder: all checks passed")
endif()


# Development tool: what keeping a savestate every frame costs on a core and
# game (rewind): serialize, the delta (state_delta), loading a state, history per MiB.
add_executable(rewind_measure tools/rewind_measure.cpp tools/measure_common.cpp)
target_link_libraries(rewind_measure PRIVATE host_libretro frontend_common)
multitap_set_project_flags(rewind_measure)

# The rewind DVR on a real core, paced like a game (docs/rewind.md): AUTO's
# verdict, then back, WATCH and PLAY FROM HERE.
add_executable(rewind_dvr_check tools/rewind_dvr_check.cpp tools/measure_common.cpp)
target_link_libraries(rewind_dvr_check PRIVATE frontend_libretro)
multitap_set_project_flags(rewind_dvr_check)

# Instrumented runs: a core and game with no window, an input
# script to get somewhere, then frame times, speed and CPU measured; each
# feature's cost (--matrix: run-ahead, rewind), two consoles on the link cable
# (--link), picture hashes for regression tests.
add_executable(piccolo_bench tools/bench.cpp tools/bench_script.cpp tools/measure_common.cpp)
target_link_libraries(piccolo_bench PRIVATE frontend_libretro)
multitap_set_project_flags(piccolo_bench)
if(MULTITAP_BUILD_TESTS)
    # piccolo_bench's script (bench_script.h): commands, repeats, pads by frame, errors. No core.
    piccolo_add_test(bench_script SOURCES tests/bench_script_test.cpp tools/bench_script.cpp
                     PASS "bench script: all checks passed")
    target_include_directories(piccolo_bench_script_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tools")
endif()
