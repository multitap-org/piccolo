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
# OpenGL ES path (docs/gl.md): the window falls back to GLES when Vulkan isn't usable
# (MULTITAP_GPU=gl forces it). ImGui's GL backend is built either in its desktop mode
# (GLES 3 / desktop GL, functions loaded at run time) or, with this ON, for GLES 2:
# the Android 5 APK (Tegra 4), or a Linux build that tests like it.
option(MULTITAP_GPU_VULKAN         "Vulkan in the build (OFF: OpenGL ES only, the Android 5 APK)" ON)
option(MULTITAP_GL_ES2             "ImGui's GL backend for GLES 2 (and GLES 2.0 contexts)" OFF)

# Where builds are copied so they're easy to find and run: piccolo's own
# folder, the same one it uses for its data (frontends-common's app_paths.h).
# Linux: $XDG_DATA_HOME/piccolo (default ~/.local/share/piccolo). macOS:
# ~/Library/Application Support/piccolo. Windows: portable (its data goes next
# to the .exe), so any folder works; default %USERPROFILE%/piccolo.
# Only from normal builds: sanitizer builds need the ASan runtime (an ASan core
# can't be loaded by a normal frontend), so they keep everything in the build
# folder. Empty = don't copy.
if(MULTITAP_SANITIZE)
    set(_programs_base "")
elseif(WIN32)
    set(_programs_base "$ENV{USERPROFILE}")
elseif(APPLE)
    set(_programs_base "$ENV{HOME}/Library/Application Support")
elseif(DEFINED ENV{XDG_DATA_HOME} AND IS_ABSOLUTE "$ENV{XDG_DATA_HOME}")
    set(_programs_base "$ENV{XDG_DATA_HOME}")
else()
    set(_programs_base "$ENV{HOME}/.local/share")
endif()
set(_piccolo_dir_default "")
if(_programs_base)
    set(_piccolo_dir_default "${_programs_base}/piccolo")
endif()
set(MULTITAP_PICCOLO_DIR "${_piccolo_dir_default}" CACHE PATH "Copy piccolo here after building (empty = don't)")

# A git worktree (its .git is a file, not a folder; so is a submodule
# checkout) doesn't copy there unless asked: parallel work in worktrees would
# otherwise overwrite the piccolo the main checkout installed (the one being
# tried). Run ./build/piccolo from the worktree instead, or turn this on.
option(MULTITAP_COPY_FROM_WORKTREE "Copy to MULTITAP_PICCOLO_DIR from a git worktree too" OFF)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git" AND NOT IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.git" AND
   NOT MULTITAP_COPY_FROM_WORKTREE)
    message(STATUS "piccolo: a git worktree, not copied to ${MULTITAP_PICCOLO_DIR} (MULTITAP_COPY_FROM_WORKTREE=ON to copy)")
    set(MULTITAP_PICCOLO_DIR "")   # hides the cache value for this configure only
endif()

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
# Test libretro (optional submodule, not cloned by default:
#   git submodule update --init --recursive --checkout deps/test-libretro
# ): into piccolo's cores folder, and host-libretro's tests run with it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/test-libretro/CMakeLists.txt")
    add_subdirectory(deps/test-libretro)
    if(MULTITAP_PICCOLO_DIR)
        multitap_copy_after_build(test_libretro "${MULTITAP_PICCOLO_DIR}/cores")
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
    src/app/main.cpp
    src/app/app_continue.cpp
    src/app/app_debug.cpp
    src/app/app_files.cpp
    src/app/app_game.cpp
    src/app/app_guest.cpp
    src/app/app_input.cpp
    src/app/app_menus.cpp
    src/app/app_net.cpp
    src/app/app_net_remote.cpp
    src/app/app_picture.cpp
    src/app/app_screenshots.cpp
    src/app/app_settings.cpp
    src/app/app_shaders.cpp
    src/app/app_share.cpp
    src/app/app_states.cpp
    src/app/app_ui.cpp
    src/app/app_ui_modes.cpp
    src/windows/file_picker.cpp
    src/settings/piccolo_settings.cpp
    src/windows/settings_ui.cpp
    src/windows/settings_window.cpp
    src/ui/button_names.cpp
    src/windows/input_window.cpp
    src/input/bind_capture.cpp
    src/input/map_result.cpp
    src/input/remap_prompt.cpp
    src/input/touch_device.cpp
    src/input/macro_recorder.cpp
    src/windows/net_caps_ui.cpp
    src/windows/net_window.cpp
    src/windows/guest_window.cpp
    src/net/guest_card.cpp
    src/net/guest_session.cpp
    src/widgets/qr_view.cpp
    src/net/headless.cpp
    src/net/net_games.cpp
    src/net/net_remote.cpp
    src/windows/map_window.cpp
    src/windows/image_window.cpp
    src/platform/piccolo_window.cpp
    src/platform/platform.cpp
    src/settings/recent_games.cpp
    src/ui/ui.cpp
    src/ui/ui_toolkit_imgui.cpp
    src/windows/debug_window.cpp
    src/windows/debug_preview.cpp
    src/windows/about_window.cpp
    src/windows/mobile_home.cpp
    src/windows/core_options_ui.cpp
    src/windows/cores_window.cpp
    src/windows/file_manager_window.cpp
    src/net/share_paths.cpp
    src/net/share_browser.cpp
    src/net/device_pick.cpp
    src/net/share_local_ops.cpp
    src/net/pairing.cpp
    src/net/speed_summary.cpp
    src/net/core_update_all.cpp
    src/settings/rewind_setup.cpp
    src/settings/state_undo.cpp
    src/windows/pair_window.cpp
    src/windows/safe_start_window.cpp
    src/windows/settings_error_window.cpp
    src/windows/text_input_window.cpp
    src/widgets/quick_menu.cpp
    src/ui/ui_picture.cpp
    src/settings/continue_card.cpp
    src/widgets/continue_panel.cpp
    src/windows/core_config_window.cpp
    src/windows/core_config_remap.cpp
    src/windows/core_config_editors.cpp
    src/widgets/ports_widget.cpp
    src/widgets/dvr_widget.cpp
    src/widgets/fps_meter.cpp
    src/widgets/remap_widget.cpp
    src/widgets/state_widget.cpp
    src/widgets/message_widget.cpp
    src/widgets/onscreen_pad.cpp
)
if(ANDROID)
    # Android (hosts-common's cmake/android-toolchain.cmake, android/build-apk.sh):
    # the same piccolo as libmain.so, which SDL's Java activity loads and whose
    # SDL_main (app/main.cpp's main, renamed by SDL_main.h) it calls.
    add_library(piccolo SHARED ${PICCOLO_SOURCES} src/platform/bundled_files_android.cpp src/platform/clipboard.cpp src/platform/web_pad.cpp)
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
    add_executable(piccolo ${PICCOLO_SOURCES} src/platform/bundled_files_web.cpp src/platform/clipboard_web.cpp src/platform/web_pad_web.cpp)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/piccolo_linked_core.h"
         "// Generated by CMake (PICCOLO_LINKED_CORE_FILE). Do not edit.\n#pragma once\n"
         "constexpr const char* PICCOLO_LINKED_CORE_FILE = \"${PICCOLO_LINKED_CORE_FILE}\";\n")
    target_link_libraries(piccolo PRIVATE host_libretro_linked "${PICCOLO_LINKED_CORE}")
else()
    add_executable(piccolo ${PICCOLO_SOURCES} src/platform/bundled_files.cpp src/platform/clipboard.cpp src/platform/web_pad.cpp)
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
    src/ui/piccolo_text.cpp
    src/ui/ui_mode.cpp
    src/ui/menus.cpp
    src/widgets/screen_effects.cpp
    "${PICCOLO_GENERATED}/piccolo_strings.cpp"
)
# src/'s folders: files include each other by name alone.
# (src/ itself has app_icon.h and piccolo.rc.in: hosts-common's make_app_icon.py writes them there.)
set(PICCOLO_SOURCE_FOLDERS "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/src/app" "${CMAKE_CURRENT_SOURCE_DIR}/src/windows" "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets" "${CMAKE_CURRENT_SOURCE_DIR}/src/net" "${CMAKE_CURRENT_SOURCE_DIR}/src/input" "${CMAKE_CURRENT_SOURCE_DIR}/src/settings" "${CMAKE_CURRENT_SOURCE_DIR}/src/ui" "${CMAKE_CURRENT_SOURCE_DIR}/src/platform")
target_include_directories(piccolo_logic PUBLIC ${PICCOLO_SOURCE_FOLDERS} "${PICCOLO_GENERATED}")
target_link_libraries(piccolo_logic PUBLIC frontend_settings libretro_api)
multitap_set_project_flags(piccolo_logic)
target_link_libraries(piccolo PRIVATE piccolo_logic)

# Translations (lang/<code>.po) next to the program, in the build folder and
# in piccolo's own folder.
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "$<TARGET_FILE_DIR:piccolo>/lang"
    VERBATIM)
if(MULTITAP_PICCOLO_DIR)
    add_custom_target(copy_piccolo_lang ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "${MULTITAP_PICCOLO_DIR}/lang"
        DEPENDS piccolo
        COMMENT "Copying piccolo's translations to ${MULTITAP_PICCOLO_DIR}/lang"
        VERBATIM)
endif()

# Controller layouts (layouts/<id>.cfg) next to the program and in piccolo's
# folder, like the translations: anyone can add one (see input_layouts.h).
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/layouts" "$<TARGET_FILE_DIR:piccolo>/layouts"
    VERBATIM)
if(MULTITAP_PICCOLO_DIR)
    add_custom_target(copy_piccolo_layouts ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/layouts" "${MULTITAP_PICCOLO_DIR}/layouts"
        DEPENDS piccolo
        COMMENT "Copying piccolo's controller layouts to ${MULTITAP_PICCOLO_DIR}/layouts"
        VERBATIM)
endif()

# Interface themes (themes/<name>.cfg) next to the program and in piccolo's
# folder, like the layouts: anyone can add one (see themes/example.cfg).
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/themes" "$<TARGET_FILE_DIR:piccolo>/themes"
    VERBATIM)
if(MULTITAP_PICCOLO_DIR)
    add_custom_target(copy_piccolo_themes ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/themes" "${MULTITAP_PICCOLO_DIR}/themes"
        DEPENDS piccolo
        COMMENT "Copying piccolo's interface themes to ${MULTITAP_PICCOLO_DIR}/themes"
        VERBATIM)
endif()

# piccolo's own shader presets (shaders/: pass 0 and the final scale) next to
# the program and in piccolo's folder, like the themes.
add_custom_command(TARGET piccolo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "$<TARGET_FILE_DIR:piccolo>/shaders"
    VERBATIM)
if(MULTITAP_PICCOLO_DIR)
    add_custom_target(copy_piccolo_shaders ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${MULTITAP_PICCOLO_DIR}/shaders"
        DEPENDS piccolo
        COMMENT "Copying piccolo's shader presets to ${MULTITAP_PICCOLO_DIR}/shaders"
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
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy_presets.cmake"
        VERBATIM)
    if(MULTITAP_PICCOLO_DIR)
        add_custom_target(copy_piccolo_presets ALL
            COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLO_PRESETS_DIR} -DDESTINATION=${MULTITAP_PICCOLO_DIR}/shaders/presets
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy_presets.cmake"
            DEPENDS piccolo
            COMMENT "Copying the curated shader presets to ${MULTITAP_PICCOLO_DIR}/shaders/presets"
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
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy_presets.cmake"
        VERBATIM)
    if(MULTITAP_PICCOLO_DIR)
        add_custom_target(copy_piccolo_gl_presets ALL
            COMMAND ${CMAKE_COMMAND} -DSOURCE=${PICCOLO_GL_PRESETS_DIR} -DDESTINATION=${MULTITAP_PICCOLO_DIR}/shaders/gl/presets
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy_presets.cmake"
            DEPENDS piccolo
            COMMENT "Copying the OpenGL ES shader presets to ${MULTITAP_PICCOLO_DIR}/shaders/gl/presets"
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

target_link_libraries(piccolo PRIVATE frontend_libretro frontend_net retroui multitap_dep_qrcodegen)
# The guest links' card goes up with net_http (where there's a backend).
if(TARGET frontend_download)
    target_link_libraries(piccolo PRIVATE frontend_download)
    target_compile_definitions(piccolo PRIVATE PICCOLO_GUEST_CARD=1)
endif()

# Windows: the .exe's icon, as a resource (assets/windows/piccolo.ico, made by
# hosts-common's tools/make_app_icon.py from the same PNGs as the window icon).
if(WIN32)
    enable_language(RC)
    set(PICCOLO_ICO "${CMAKE_CURRENT_SOURCE_DIR}/assets/windows/piccolo.ico")
    configure_file(src/piccolo.rc.in "${PICCOLO_GENERATED}/piccolo.rc" @ONLY)
    target_sources(piccolo PRIVATE "${PICCOLO_GENERATED}/piccolo.rc")
    set_source_files_properties("${PICCOLO_GENERATED}/piccolo.rc" PROPERTIES OBJECT_DEPENDS "${PICCOLO_ICO}")
endif()

# piccolo's version: piccolo_version.h,
# PICCOLO_VERSION. The branch suffix is piccolo's own branch.
set(PICCOLO_VERSION_BASE 0.3.1)
multitap_version(PICCOLO_VERSION ${PICCOLO_VERSION_BASE} "${CMAKE_CURRENT_SOURCE_DIR}")
multitap_write_version_header("${PICCOLO_GENERATED}" piccolo PICCOLO_VERSION "${PICCOLO_VERSION}")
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
    target_link_options(piccolo PRIVATE
        -pthread
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        -sINITIAL_MEMORY=256mb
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
        -sWASMFS -sPTHREAD_POOL_SIZE=4
        # The files piccolo ships next to its program (bundled_files_web.cpp:
        # the root of the virtual filesystem), packed into piccolo.data.
        "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl@/shaders/gl"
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
multitap_copy_after_build(piccolo "${MULTITAP_PICCOLO_DIR}")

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

    # The OpenGL ES presets (shaders/gl/: pass 0 and the scale presets, and
    # deps/piccolo-shaders-legacy when checked out) compile and run (needs a
    # display; skipped without).
    add_executable(piccolo_gl_presets_check tools/gl_presets_check.cpp)
    target_link_libraries(piccolo_gl_presets_check PRIVATE frontend_common)
    multitap_set_project_flags(piccolo_gl_presets_check)
    if(EXISTS "${PICCOLO_GL_PRESETS_DIR}/LICENSE")
        add_test(NAME piccolo_gl_presets COMMAND piccolo_gl_presets_check "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl"
                                                 "${PICCOLO_GL_PRESETS_DIR}")
    else()
        add_test(NAME piccolo_gl_presets COMMAND piccolo_gl_presets_check "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl")
    endif()
    set_tests_properties(piccolo_gl_presets PROPERTIES
                         SKIP_RETURN_CODE 77
                         PASS_REGULAR_EXPRESSION "gl presets: all [0-9]+ load, run and come out even"
                         FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    add_executable(piccolo_ui_mode_test tools/ui_mode_test.cpp)
    target_link_libraries(piccolo_ui_mode_test PRIVATE piccolo_logic)
    multitap_set_project_flags(piccolo_ui_mode_test)
    add_test(NAME piccolo_ui_mode COMMAND piccolo_ui_mode_test)
    set_tests_properties(piccolo_ui_mode PROPERTIES
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    add_executable(piccolo_settings_view_test tools/settings_view_test.cpp)
    target_link_libraries(piccolo_settings_view_test PRIVATE piccolo_logic)
    multitap_set_project_flags(piccolo_settings_view_test)
    add_test(NAME piccolo_settings_view COMMAND piccolo_settings_view_test)
    add_executable(piccolo_theme_settings_test tools/theme_settings_test.cpp src/settings/piccolo_settings.cpp src/platform/platform.cpp)
    target_link_libraries(piccolo_theme_settings_test PRIVATE piccolo_logic retroui host_common SDL3::SDL3)
    multitap_set_project_flags(piccolo_theme_settings_test)
    add_test(NAME piccolo_theme_settings COMMAND piccolo_theme_settings_test
             "${CMAKE_CURRENT_BINARY_DIR}/theme_settings_scratch" "${CMAKE_CURRENT_SOURCE_DIR}/themes")
    set_tests_properties(piccolo_theme_settings PROPERTIES
        PASS_REGULAR_EXPRESSION "theme settings: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")
    set_tests_properties(piccolo_settings_view PROPERTIES
        PASS_REGULAR_EXPRESSION "settings view: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    add_executable(piccolo_screen_effects_test tools/screen_effects_test.cpp)
    target_link_libraries(piccolo_screen_effects_test PRIVATE piccolo_logic)
    multitap_set_project_flags(piccolo_screen_effects_test)
    add_test(NAME piccolo_screen_effects COMMAND piccolo_screen_effects_test)
    set_tests_properties(piccolo_screen_effects PROPERTIES
        PASS_REGULAR_EXPRESSION "screen effects: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    add_executable(piccolo_recent_games_test tools/recent_games_test.cpp src/settings/recent_games.cpp)
    target_include_directories(piccolo_recent_games_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_recent_games_test PRIVATE frontend_libretro)
    multitap_set_project_flags(piccolo_recent_games_test)
    add_test(NAME piccolo_recent_games
             COMMAND piccolo_recent_games_test "${CMAKE_CURRENT_BINARY_DIR}/recent_games_test")
    set_tests_properties(piccolo_recent_games PROPERTIES
        FAIL_REGULAR_EXPRESSION "ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The CONTINUE card's model: which card for which files, its record, the dates.
    add_executable(piccolo_continue_card_test tools/continue_card_test.cpp src/settings/continue_card.cpp)
    target_include_directories(piccolo_continue_card_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_continue_card_test PRIVATE host_common)
    multitap_set_project_flags(piccolo_continue_card_test)
    add_test(NAME piccolo_continue_card
             COMMAND piccolo_continue_card_test "${CMAKE_CURRENT_BINARY_DIR}/continue_card_test")
    set_tests_properties(piccolo_continue_card PROPERTIES
        PASS_REGULAR_EXPRESSION "continue card: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # UNDO SAVE STATE's files: the slot and its undo swapped, no core.
    add_executable(piccolo_state_undo_test tools/state_undo_test.cpp src/settings/state_undo.cpp)
    target_include_directories(piccolo_state_undo_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_state_undo_test PRIVATE host_common)
    multitap_set_project_flags(piccolo_state_undo_test)
    add_test(NAME piccolo_state_undo
             COMMAND piccolo_state_undo_test "${CMAKE_CURRENT_BINARY_DIR}/state_undo_test")
    set_tests_properties(piccolo_state_undo PROPERTIES
        PASS_REGULAR_EXPRESSION "state undo: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # How controls are named (the DVR's hints, INPUT): layouts, SDL's labels, the font's glyphs. No SDL.
    add_executable(piccolo_button_names_test tools/button_names_test.cpp src/ui/button_names.cpp)
    target_include_directories(piccolo_button_names_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_button_names_test PRIVATE frontend_common retroui_font)
    multitap_set_project_flags(piccolo_button_names_test)
    add_test(NAME piccolo_button_names
             COMMAND piccolo_button_names_test "${CMAKE_CURRENT_SOURCE_DIR}/layouts")
    set_tests_properties(piccolo_button_names PROPERTIES
        PASS_REGULAR_EXPRESSION "button names: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # FILE TRANSFER's target paths (MIRROR FOLDER STRUCTURE), no GUI.
    add_executable(piccolo_share_paths_test tools/share_paths_test.cpp src/net/share_paths.cpp)
    target_include_directories(piccolo_share_paths_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_share_paths_test PRIVATE frontend_net)
    multitap_set_project_flags(piccolo_share_paths_test)
    add_test(NAME piccolo_share_paths COMMAND piccolo_share_paths_test)
    set_tests_properties(piccolo_share_paths PROPERTIES
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # FILE TRANSFER's browser (panes, a game's saves and states, grey marks, conflicts, copies), no GUI.
    # This side is read from folders made under the scratch folder.
    add_executable(piccolo_share_browser_test tools/share_browser_test.cpp src/net/share_browser.cpp
                   src/net/share_paths.cpp src/net/share_local_ops.cpp src/settings/state_undo.cpp)
    target_include_directories(piccolo_share_browser_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_share_browser_test PRIVATE frontend_net host_common)
    multitap_set_project_flags(piccolo_share_browser_test)
    add_test(NAME piccolo_share_browser
             COMMAND piccolo_share_browser_test "${CMAKE_CURRENT_BINARY_DIR}/share_browser_test")
    set_tests_properties(piccolo_share_browser PROPERTIES
        PASS_REGULAR_EXPRESSION "share browser: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The pick in FILE TRANSFER's and PAIR's device lists, held by address or key while the lists move,
    # and a paired device known not to give us FILE TRANSFER; no GUI, no network.
    add_executable(piccolo_device_pick_test tools/device_pick_test.cpp src/net/device_pick.cpp)
    target_include_directories(piccolo_device_pick_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_device_pick_test PRIVATE frontend_net)
    multitap_set_project_flags(piccolo_device_pick_test)
    add_test(NAME piccolo_device_pick COMMAND piccolo_device_pick_test)
    set_tests_properties(piccolo_device_pick PROPERTIES
        PASS_REGULAR_EXPRESSION "device pick: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # FILE MANAGER's changes on this piccolo's own folders (copy, rename / move, delete, new folder) on
    # their own thread, the refusals the other device gets too, and the names typed for them; real folders.
    add_executable(piccolo_share_local_ops_test tools/share_local_ops_test.cpp src/net/share_local_ops.cpp)
    target_include_directories(piccolo_share_local_ops_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_share_local_ops_test PRIVATE frontend_net host_common)
    multitap_set_project_flags(piccolo_share_local_ops_test)
    add_test(NAME piccolo_share_local_ops
             COMMAND piccolo_share_local_ops_test "${CMAKE_CURRENT_BINARY_DIR}/share_local_ops_test")
    set_tests_properties(piccolo_share_local_ops PROPERTIES
        PASS_REGULAR_EXPRESSION "share local ops: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The speed test's summary of SETTINGS > NETWORK (best clean rate per device, a lower step = a new test), no GUI.
    add_executable(piccolo_speed_summary_test tools/speed_summary_test.cpp src/net/speed_summary.cpp)
    target_include_directories(piccolo_speed_summary_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_speed_summary_test PRIVATE frontend_net)
    multitap_set_project_flags(piccolo_speed_summary_test)
    add_test(NAME piccolo_speed_summary COMMAND piccolo_speed_summary_test)
    set_tests_properties(piccolo_speed_summary PROPERTIES
        PASS_REGULAR_EXPRESSION "speed summary: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # TOOLS > CORES' UPDATE ALL (the listing filter, the next core, the job's steps), no GUI and no network.
    add_executable(piccolo_core_update_all_test tools/core_update_all_test.cpp src/net/core_update_all.cpp)
    target_include_directories(piccolo_core_update_all_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_core_update_all_test PRIVATE frontend_libretro host_common)
    multitap_set_project_flags(piccolo_core_update_all_test)
    add_test(NAME piccolo_core_update_all
             COMMAND piccolo_core_update_all_test "${CMAKE_CURRENT_BINARY_DIR}/core_update_all_test")
    set_tests_properties(piccolo_core_update_all PROPERTIES
        PASS_REGULAR_EXPRESSION "core update all: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # platform.h's functions (the local time), no GUI.
    add_executable(piccolo_platform_test tools/platform_test.cpp src/platform/platform.cpp)
    target_include_directories(piccolo_platform_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_platform_test PRIVATE SDL3::SDL3)
    multitap_set_project_flags(piccolo_platform_test)
    add_test(NAME piccolo_platform COMMAND piccolo_platform_test)

    # The rewind's setup (REWIND settings to the history's configuration, AUTO's verdict), no GUI and no core.
    add_executable(piccolo_rewind_setup_test tools/rewind_setup_test.cpp src/settings/rewind_setup.cpp)
    target_include_directories(piccolo_rewind_setup_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_rewind_setup_test PRIVATE piccolo_logic frontend_libretro retroui host_common SDL3::SDL3)
    multitap_set_project_flags(piccolo_rewind_setup_test)
    add_test(NAME piccolo_rewind_setup COMMAND piccolo_rewind_setup_test)
    set_tests_properties(piccolo_rewind_setup PROPERTIES
        PASS_REGULAR_EXPRESSION "rewind setup: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The pairing process of TOOLS > PAIR (its steps, time-outs and the network's events), no GUI.
    add_executable(piccolo_pairing_test tools/pairing_test.cpp src/net/pairing.cpp)
    target_include_directories(piccolo_pairing_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_pairing_test PRIVATE frontend_net)
    multitap_set_project_flags(piccolo_pairing_test)
    add_test(NAME piccolo_pairing COMMAND piccolo_pairing_test)
    set_tests_properties(piccolo_pairing PROPERTIES
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # REMOTE PLAY's guest-link session (its preparing time-out, the card's refresh, ending, GUESTS / ROLE), no GUI.
    # The card's upload fails at once without PICCOLO_GUEST_CARD (no HTTP): no beacon is needed.
    add_executable(piccolo_guest_session_test tools/guest_session_test.cpp src/net/guest_session.cpp
                   src/net/guest_card.cpp src/platform/clipboard.cpp)
    target_include_directories(piccolo_guest_session_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_guest_session_test PRIVATE frontend_net)
    multitap_set_project_flags(piccolo_guest_session_test)
    add_test(NAME piccolo_guest_session COMMAND piccolo_guest_session_test)
    set_tests_properties(piccolo_guest_session PROPERTIES
        PASS_REGULAR_EXPRESSION "guest session: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # SET / BIND ALL and the macro recorder (their steps, time-outs and conversion), no GUI and no SDL.
    add_executable(piccolo_bind_capture_test tools/bind_capture_test.cpp src/input/bind_capture.cpp)
    target_include_directories(piccolo_bind_capture_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_bind_capture_test PRIVATE frontend_common)
    multitap_set_project_flags(piccolo_bind_capture_test)
    add_test(NAME piccolo_bind_capture COMMAND piccolo_bind_capture_test)
    set_tests_properties(piccolo_bind_capture PROPERTIES
        PASS_REGULAR_EXPRESSION "bind capture: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # HOLD START TO REMAP's decision (its countdown, hold, answers, what keeping the RetroPad writes), no GUI and no SDL.
    add_executable(piccolo_remap_prompt_test tools/remap_prompt_test.cpp src/input/remap_prompt.cpp src/ui/button_names.cpp)
    target_include_directories(piccolo_remap_prompt_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_remap_prompt_test PRIVATE frontend_common retroui_font)
    multitap_set_project_flags(piccolo_remap_prompt_test)
    add_test(NAME piccolo_remap_prompt COMMAND piccolo_remap_prompt_test)
    set_tests_properties(piccolo_remap_prompt PROPERTIES
        PASS_REGULAR_EXPRESSION "remap prompt: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # The touch pad as a router device (plugging, AUTO hiding, the RetroPad handed over), no GUI and no SDL window.
    add_executable(piccolo_touch_device_test tools/touch_device_test.cpp src/input/touch_device.cpp)
    target_include_directories(piccolo_touch_device_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_touch_device_test PRIVATE frontend_common retroui_font)
    multitap_set_project_flags(piccolo_touch_device_test)
    add_test(NAME piccolo_touch_device COMMAND piccolo_touch_device_test)
    set_tests_properties(piccolo_touch_device PROPERTIES
        PASS_REGULAR_EXPRESSION "touch device: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    # What a finished MAP CONTROLLER writes into the profile (mapping, type, roles, L4 / R4 names), no GUI and no SDL.
    add_executable(piccolo_map_result_test tools/map_result_test.cpp src/input/map_result.cpp)
    target_include_directories(piccolo_map_result_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_map_result_test PRIVATE frontend_common)
    multitap_set_project_flags(piccolo_map_result_test)
    add_test(NAME piccolo_map_result COMMAND piccolo_map_result_test)
    set_tests_properties(piccolo_map_result PROPERTIES
        PASS_REGULAR_EXPRESSION "map result: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")

    add_executable(piccolo_macro_recorder_test tools/macro_recorder_test.cpp src/input/macro_recorder.cpp)
    target_include_directories(piccolo_macro_recorder_test PRIVATE ${PICCOLO_SOURCE_FOLDERS})
    target_link_libraries(piccolo_macro_recorder_test PRIVATE frontend_common)
    multitap_set_project_flags(piccolo_macro_recorder_test)
    add_test(NAME piccolo_macro_recorder COMMAND piccolo_macro_recorder_test)
    set_tests_properties(piccolo_macro_recorder PROPERTIES
        PASS_REGULAR_EXPRESSION "macro recorder: all checks passed"
        FAIL_REGULAR_EXPRESSION "FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:")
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
