#pragma once

// piccolo's settings: the descriptor table for Multitap's layered settings
// store (settings.h) and what the rest of piccolo reads from it.
//
// Stored in <settings>/piccolo.cfg (app_paths.h). Labels are English for now;
// they become string IDs with localization (plan-settings step 9).

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "input_bindings.h"
#include "audio_output.h"
#include "frame_timing.h"
#include "host_log.h"
#include "piccolo_text.h"
#include "platform.h"   // PICCOLO_BROWSER, PICCOLO_MOBILE: used all over
#include "retro_ui.h"
#include "settings.h"
#include "screen_layout.h"
#include "picture_settings.h"
#include "viewport.h"

// Keys (file keys: stable, never translated).
constexpr const char* PICCOLO_LANGUAGE = "language";
constexpr const char* PICCOLO_PAUSE_IN_MENU = "pause_in_menu";
constexpr const char* PICCOLO_PAUSE_ON_FOCUS_LOSS = "pause_on_focus_loss";
// Pause when the last gamepad playing goes away (not when the keyboard was
// what played); START (joining a port, or on one) resumes.
constexpr const char* PICCOLO_PAUSE_ON_DISCONNECT = "pause_on_disconnect";
constexpr const char* PICCOLO_SCREENSAVER_WHEN_PAUSED = "screensaver_when_paused";
// SAVE STATE ON EXIT (on by default, Andrés 2026-11-26): closing a game
// saves its AUTO state ("<game>.state.auto"), starting it again loads it.
// May be set per core / game (a core whose states misbehave).
constexpr const char* PICCOLO_SAVESTATE_ON_EXIT = "savestate_on_exit";
constexpr const char* PICCOLO_GAME_MODE = "game_mode";
// STATISTICS (fps_meter.h; Andrés, 2026-12-15, was SHOW FPS, a switch):
// OFF, FPS, or DETAILED (CORE x/y, SCREEN, MS), and the corner it sits in.
// Global only. The old show_fps = true becomes DETAILED (piccolo_settings_upgrade).
constexpr const char* PICCOLO_STATISTICS = "statistics";
constexpr const char* PICCOLO_STATISTICS_POSITION = "statistics_position";
// CUSTOM's place: thousandths of the room the card can move in, from the left
// and the top; one for a wide screen and one for an upright one. No rows.
constexpr const char* PICCOLO_STATISTICS_WIDE_X = "statistics_wide_x";
constexpr const char* PICCOLO_STATISTICS_WIDE_Y = "statistics_wide_y";
constexpr const char* PICCOLO_STATISTICS_UPRIGHT_X = "statistics_upright_x";
constexpr const char* PICCOLO_STATISTICS_UPRIGHT_Y = "statistics_upright_y";
// Rewind (SETTINGS > GENERAL > REWIND; core_rewind.h). REWIND may be set per
// core / game; REWIND KNOWN is AUTO's verdict, kept in the game's layer only
// (not shown).
constexpr const char* PICCOLO_REWIND = "rewind";
// LENGTH (minutes, 1-30, 5 by default) is how far back either mode goes;
// SNAPSHOT FREQUENCY (seconds, 1-60, 10) how often SNAPSHOTS keeps a state,
// so it keeps LENGTH / FREQUENCY of them (Andrés, testing round 3: no
// "all memory holds", which could grow until a crash; no SNAPSHOTS KEPT).
// New keys: the old ones' "0" meant all memory.
constexpr const char* PICCOLO_REWIND_LENGTH = "rewind_length";
constexpr const char* PICCOLO_REWIND_SNAPSHOT_FREQUENCY = "rewind_snapshot_frequency";
constexpr const char* PICCOLO_REWIND_MEMORY = "rewind_memory";
constexpr const char* PICCOLO_REWIND_KNOWN = "rewind_known";
constexpr const char* PICCOLO_INPUT_SHARE_PORT1 = "input_keyboard_shares_port1";
constexpr const char* PICCOLO_INPUT_PRESS_TIME = "input_press_seconds";   // binding: wait for a press this long, then go on
constexpr const char* PICCOLO_INPUT_HOLD_TIME = "input_hold_seconds";     // binding with SET / MAP CONTROLLER: hold this long
constexpr const char* PICCOLO_INPUT_CLOSE_TIME = "input_close_seconds";   // BACK held this long closes a window
// INPUT > ENABLE OSK: the system's on-screen keyboard for text fields and for
// a core that asks for the keyboard. "auto" = on for phones, TVs and handhelds
// (Android, Steam Deck, no physical keyboard), off on a PC. Global only.
constexpr const char* PICCOLO_INPUT_OSK = "input_osk";
// INPUT > OVERLAY > ON-SCREEN GAMEPAD (onscreen_pad.h): SHOW auto / on / off (auto = a
// touch screen, hidden while a real gamepad plays), OPACITY (percent, the
// layouts not changed in EDIT LAYOUT), VIBRATE ON PRESS. Global only.
constexpr const char* PICCOLO_TOUCH_PAD = "touch_pad";
constexpr const char* PICCOLO_TOUCH_PAD_STYLE = "touch_pad_style";   // a layout's name ("" = the RetroPad)
// The touch gamepad's opacities, percent, the same upright and sideways
// (EDIT LAYOUT's FILL / BORDER / LABELS / BACKGROUND): its faces (the key from
// before there were four), outlines, labels, and the theme's pad_background
// over the space the game leaves empty. Colors: the theme's pad_* ones.
// touch_pad_look_set: false = the theme's levels (ui_pad_*) apply and these
// settings only show them; true (the user moved a slider or changed a row)
// = these settings win for every theme.
constexpr const char* PICCOLO_TOUCH_PAD_OPACITY = "touch_pad_opacity";
constexpr const char* PICCOLO_TOUCH_PAD_BORDER_OPACITY = "touch_pad_border_opacity";
constexpr const char* PICCOLO_TOUCH_PAD_LABEL_OPACITY = "touch_pad_label_opacity";
constexpr const char* PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY = "touch_pad_background_opacity";
constexpr const char* PICCOLO_TOUCH_PAD_LOOK_SET = "touch_pad_look_set";
constexpr const char* PICCOLO_TOUCH_PAD_VIBRATE = "touch_pad_vibrate";
// SLIDE GRACE (retroui's pad_grace.h): how long, in ms, a button a finger slid
// off stays pressed; 0 = off.
constexpr const char* PICCOLO_TOUCH_PAD_SLIDE_GRACE = "touch_pad_slide_grace";
constexpr const char* PICCOLO_INPUT_PORTS = "input_ports";                // CONTROLS: how many ports it shows (of the core's)
// The emulated device on each port (the core's own ids; 1 = the joypad),
// picked in the quick menu's CONTROLS; kept per core (or game).
constexpr const char* PICCOLO_INPUT_PORT_DEVICES[8] = {"input_port1_device", "input_port2_device", "input_port3_device",
                                                       "input_port4_device", "input_port5_device", "input_port6_device",
                                                       "input_port7_device", "input_port8_device"};
// Network: listen for piccoletto / other piccolos on one UDP port, answer LAN
// discovery, pair devices (SETTINGS > NETWORK). Off by default.
constexpr const char* PICCOLO_NET_ENABLED = "net_enabled";
constexpr const char* PICCOLO_NET_PORT = "net_port";
constexpr const char* PICCOLO_NET_NAME = "net_name";   // what discovery shows
constexpr const char* PICCOLO_NET_INTERNET = "net_internet";   // paired devices from outside, through the beacon
constexpr const char* PICCOLO_NET_BEACON = "net_beacon";       // the beacon server (net_beacon.h)
// FILE MANAGER: copies land at the same path in the other side's shared
// folder of their kind, not in the folder open there (share_paths.h).
constexpr const char* PICCOLO_SHARE_MIRROR_FOLDERS = "share_mirror_folders";
constexpr const char* PICCOLO_PATH_CORES = "path_cores";
constexpr const char* PICCOLO_PATH_SYSTEM = "path_system";
constexpr const char* PICCOLO_PATH_SAVES = "path_saves";
constexpr const char* PICCOLO_PATH_STATES = "path_states";
// Screenshots (the screenshot hotkey, GAME > SCREENSHOT): where they go, and
// what they are: RAW (the core's frame as it is), GPU (the picture as shown:
// shaders, crop, aspect, scale; no UI) or BOTH. PNG files.
constexpr const char* PICCOLO_PATH_SCREENSHOTS = "path_screenshots";
constexpr const char* PICCOLO_SCREENSHOT_MODE = "screenshot_mode";
// SETTINGS > GENERAL > LOGGING (Andrés, 2026-12-16), global only, applied at
// once (app_log.h): LOG LEVEL, piccolo's own lines (ERRORS / WARNINGS / INFO /
// DEBUG, INFO by default); CORE LOG LEVEL, the lines a core logs ("[core]";
// OFF too, WARNINGS by default: some cores log every frame); LOG TO FILE,
// every line also in piccolo.log in piccolo's folder, emptied at each start.
constexpr const char* PICCOLO_LOG_LEVEL = "log_level";
constexpr const char* PICCOLO_CORE_LOG_LEVEL = "core_log_level";
constexpr const char* PICCOLO_LOG_TO_FILE = "log_to_file";
// TOOLS > CORE MANAGER: the core downloader's server (no row in SETTINGS yet: set in
// piccolo.cfg), and the development switch that lets it be http:// or file://.
constexpr const char* PICCOLO_CORE_SERVER = "core_server";
constexpr const char* PICCOLO_CORE_SERVER_INSECURE = "core_server_insecure";
constexpr const char* PICCOLO_CORES_SHOW_NON_FREE = "cores_show_non_free";   // TOOLS > CORE MANAGER's SHOW row
constexpr const char* PICCOLO_CORES_SHOW_LEGACY = "cores_show_legacy";
constexpr const char* PICCOLO_CORES_SHOW_EXPERIMENTAL = "cores_show_experimental";
// MENU > DEBUG > EXPERIMENTAL FEATURES (Andrés, 2026-12-09): features not ready
// for everyone (the link cable's consoles, app_second.h). Off: none of their
// buttons or rows show. Global only.
constexpr const char* PICCOLO_EXPERIMENTAL_FEATURES = "experimental_features";
// Game folders (SETTINGS > GENERAL, "+" adds one): LOAD GAME offers them as
// places to start, and they're the only folders a network client may browse
// and load games from. Global only; kept in order, no gaps (an emptied slot
// is filled by the ones after it).
constexpr uint32_t PICCOLO_GAME_FOLDER_MAX = 8;
constexpr const char* PICCOLO_PATH_GAMES[PICCOLO_GAME_FOLDER_MAX] = {
    "path_games1", "path_games2", "path_games3", "path_games4",
    "path_games5", "path_games6", "path_games7", "path_games8"};
constexpr const char* PICCOLO_VIDEO_ASPECT = "video_aspect";
constexpr const char* PICCOLO_VIDEO_SCALING = "video_scaling";
constexpr const char* PICCOLO_VIDEO_MAX_OFFSCREEN = "video_max_offscreen";
constexpr const char* PICCOLO_VIDEO_FILTER = "video_filter";
// A game with several views (a DS's two screens, the link cable's consoles):
// how they share the screen (SCREEN MANAGER's tiles) and the space between
// them. SCREEN MANAGER and QUICK MENU > PICTURE write them to the core's layer
// (per core, Andrés 2026-12-13); SCOPE GAME moves them to the game's. The
// PICTURE rows show only while a game has views.
constexpr const char* PICCOLO_SCREEN_LAYOUT = "screen_layout";
constexpr const char* PICCOLO_SCREEN_GAP = "screen_gap";
constexpr const char* PICCOLO_VIDEO_POSITION = "video_position";
constexpr const char* PICCOLO_VIDEO_SHADER_PRESET = "video_shader_preset";   // a .slangp; empty = none
// Pass 0 (shaders/pass0.slang): the picture controls, each one of its parameters.
constexpr const char* PICCOLO_IMAGE_COLOR = "image_color";         // COLOR: off, the profile and the controls do nothing
constexpr const char* PICCOLO_VIDEO_GEOMETRY = "video_geometry";   // GEOMETRY: off, the crop does nothing
constexpr const char* PICCOLO_IMAGE_COLOR_PROFILE = "image_color_profile";       // a screen's colors (piccolo_color_profile_params)
constexpr const char* PICCOLO_IMAGE_PROFILE_STRENGTH = "image_profile_strength";
constexpr const char* PICCOLO_IMAGE_BRIGHTNESS = "image_brightness";
constexpr const char* PICCOLO_IMAGE_CONTRAST = "image_contrast";
constexpr const char* PICCOLO_IMAGE_SATURATION = "image_saturation";
constexpr const char* PICCOLO_IMAGE_HUE = "image_hue";
constexpr const char* PICCOLO_IMAGE_GAMMA = "image_gamma";
constexpr const char* PICCOLO_IMAGE_BLACK_LEVEL = "image_black_level";
constexpr const char* PICCOLO_IMAGE_TEMPERATURE = "image_temperature";
constexpr const char* PICCOLO_IMAGE_GAIN_RED = "image_gain_red";
constexpr const char* PICCOLO_IMAGE_GAIN_GREEN = "image_gain_green";
constexpr const char* PICCOLO_IMAGE_GAIN_BLUE = "image_gain_blue";
constexpr const char* PICCOLO_VIDEO_CROP_TOP = "video_crop_top";
constexpr const char* PICCOLO_VIDEO_CROP_BOTTOM = "video_crop_bottom";
constexpr const char* PICCOLO_VIDEO_CROP_LEFT = "video_crop_left";
constexpr const char* PICCOLO_VIDEO_CROP_RIGHT = "video_crop_right";
constexpr const char* PICCOLO_VIDEO_TIMING = "video_timing";
constexpr const char* PICCOLO_LATENCY_FRAMES_IN_FLIGHT = "latency_frames_in_flight";
constexpr const char* PICCOLO_LATENCY_WAIT_FOR_PRESENT = "latency_wait_for_present";
constexpr const char* PICCOLO_LATENCY_FRAME_DELAY = "latency_frame_delay";
constexpr const char* PICCOLO_LATENCY_FRAME_DELAY_AUTO = "latency_frame_delay_auto";
constexpr const char* PICCOLO_LATENCY_FRAME_DELAY_MARGIN = "latency_frame_delay_margin";   // ms AUTO stays under the longest that works
// Run-ahead frames: for now done by cores with their own run-ahead
// (libretro_extensions.h); piccolo's own (savestates) comes later.
constexpr const char* PICCOLO_LATENCY_RUN_AHEAD = "latency_run_ahead";
constexpr const char* PICCOLO_VIDEO_CATCH_UP = "video_catch_up";
constexpr const char* PICCOLO_DISPLAY_FULLSCREEN = "display_fullscreen";
constexpr const char* PICCOLO_DISPLAY_FULLSCREEN_TYPE = "display_fullscreen_type";
constexpr const char* PICCOLO_WINDOW_MODE = "window_mode";
constexpr const char* PICCOLO_WINDOW_ASPECT = "window_aspect";
constexpr const char* PICCOLO_WINDOW_HEIGHT = "window_height";
constexpr const char* PICCOLO_WINDOW_SCALE = "window_scale";
constexpr const char* PICCOLO_WINDOW_REMEMBER = "window_remember";
// INTERFACE > BACKGROUND TRANSPARENCY: while the menu or a window is up,
// what is behind them (the game too) is covered by the theme's BACKGROUND
// color, and this much of it (percent) still shows through (100 = not
// covered). Part of the theme (the palette's level, retro_ui_theme.h), so
// SAVE THEME keeps it (Andrés, testing round 3; was BACKDROP, black).
constexpr const char* PICCOLO_UI_BACKGROUND_TRANSPARENCY = "ui_background_transparency";
// The theme's starting opacities for the touch gamepad, percent (the theme sets them; INPUT >
// ON-SCREEN GAMEPAD's own win once touch_pad_look_set is true).
constexpr const char* PICCOLO_UI_PAD_FILL = "ui_pad_fill";
constexpr const char* PICCOLO_UI_PAD_BORDER = "ui_pad_border";
constexpr const char* PICCOLO_UI_PAD_LABELS = "ui_pad_labels";
constexpr const char* PICCOLO_UI_PAD_BACKGROUND = "ui_pad_background";
// INTERFACE > EFFECTS: short effects on the game picture (screen_effects.h:
// SNAP on the DVR's PLAY FROM HERE, SHUTTER on a screenshot). On by default;
// global only. Not part of a theme (not ui_*).
constexpr const char* PICCOLO_SCREEN_EFFECTS = "screen_effects";
// INTERFACE > EFFECTS, one by one under SCREEN EFFECTS (Andrés, testing
// round 3): REWIND (SNAP) and SCREENSHOT (SHUTTER). On by default.
constexpr const char* PICCOLO_SCREEN_EFFECT_REWIND = "screen_effect_rewind";
constexpr const char* PICCOLO_SCREEN_EFFECT_SCREENSHOT = "screen_effect_screenshot";
// FAST FORWARD's VHS look (Andrés, 2026-12-18): a switch of its own because it
// can stay on for minutes. REWIND's tape goes with REWIND's switch.
constexpr const char* PICCOLO_SCREEN_EFFECT_FAST_FORWARD = "screen_effect_fast_forward";
// INTERFACE > UI SIZE: AUTO (the scale that fits the window,
// retro_ui_scale_for_window), or a step smaller or bigger (-1, +1, +2; never
// below 1). Global only; the ZOOM IN / OUT / AUTO hotkeys change it too. Not part of
// a theme (not ui_*). The desktop and the TV: a phone keeps its own scale.
constexpr const char* PICCOLO_INTERFACE_SIZE = "interface_size";
// INTERFACE > UI HELP SIZE (Andrés, 2026-12-04; steps 2026-12-21): the help
// bars and the button guide whole steps from UI SIZE's scale (-2 .. +2, never
// below 1x; -1, the default). Global only. (Not a ui_* key: those are a theme's.)
constexpr const char* PICCOLO_HELP_TEXT_SIZE = "help_text_size";
// INTERFACE > HUD SIZE (Andrés, 2026-12-21): the HUD's cards (the frame
// rate and statistics, the messages, the state icons) at UI SIZE's scale
// (AS UI SIZE, the default; one step smaller on a phone) or whole steps smaller or bigger than it (-2 ..
// +2, never below 1). Global only, as UI SIZE.
constexpr const char* PICCOLO_HUD_SIZE = "hud_size";
constexpr const char* PICCOLO_UI_MENU_BOXES = "ui_menu_boxes";
constexpr const char* PICCOLO_UI_SHADOWS = "ui_shadows";
// The HD look (Andrés, 2026-12-05; DOLPHIN WHITE / BLACK): our pixel font
// drawn rounded and smooth on the same grid, and rounded corners (retro
// pixels; 0 = square) on buttons, cards and chips. Part of the theme.
constexpr const char* PICCOLO_UI_HD_FONT = "ui_hd_font";
constexpr const char* PICCOLO_UI_CORNER_RADIUS = "ui_corner_radius";
constexpr const char* PICCOLO_BUTTON_GUIDE = "button_guide";
constexpr const char* PICCOLO_UI_COLOR_BACKGROUND = "ui_color_background";
constexpr const char* PICCOLO_UI_COLOR_TITLE = "ui_color_title";
constexpr const char* PICCOLO_UI_COLOR_TITLE_BOTTOM = "ui_color_title_bottom";
constexpr const char* PICCOLO_UI_COLOR_CHECK = "ui_color_check";
constexpr const char* PICCOLO_UI_COLOR_SECTION = "ui_color_section";
constexpr const char* PICCOLO_UI_THEME_CURSOR = "ui_theme_cursor";
// The interface theme piccolo.cfg keeps (Andrés, 2026-11-26: the theme, not
// its colors): "blue", "purple", "zsnes", "black", "gray8", "red8", "gray16a", "gray16b" (the built-in ones), or
// "file:<name>.cfg" (themes/, shipped or the user's own). The ui_ color,
// switch and level settings are filled from it at start and never saved:
// changed by hand they are CUSTOM (UNSAVED) until SAVE THEME.
constexpr const char* PICCOLO_UI_THEME = "ui_theme";
constexpr const char* PICCOLO_UI_COLOR_BUTTON = "ui_color_button";
constexpr const char* PICCOLO_UI_COLOR_BUTTON_BOTTOM = "ui_color_button_bottom";
constexpr const char* PICCOLO_UI_COLOR_BUTTON_LIGHT = "ui_color_button_light";
constexpr const char* PICCOLO_UI_COLOR_BUTTON_DARK = "ui_color_button_dark";
constexpr const char* PICCOLO_UI_COLOR_BUTTON_TEXT = "ui_color_button_text";
constexpr const char* PICCOLO_UI_COLOR_FIELD_TEXT = "ui_color_field_text";
constexpr const char* PICCOLO_UI_COLOR_CURSOR = "ui_color_cursor";
constexpr const char* PICCOLO_UI_COLOR_CURSOR_EDGE = "ui_color_cursor_edge";
// The touch gamepad's colors (RetroUiPalette pad_*): each kind of part has its face, its face
// while held and its label; PAD_BACKGROUND is the empty space around the game.
constexpr const char* PICCOLO_UI_COLOR_PAD_BACKGROUND = "ui_color_pad_background";
constexpr const char* PICCOLO_UI_COLOR_PAD_DPAD = "ui_color_pad_dpad";
constexpr const char* PICCOLO_UI_COLOR_PAD_DPAD_HELD = "ui_color_pad_dpad_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_DPAD_TEXT = "ui_color_pad_dpad_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_A = "ui_color_pad_a";
constexpr const char* PICCOLO_UI_COLOR_PAD_A_HELD = "ui_color_pad_a_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_A_TEXT = "ui_color_pad_a_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_B = "ui_color_pad_b";
constexpr const char* PICCOLO_UI_COLOR_PAD_B_HELD = "ui_color_pad_b_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_B_TEXT = "ui_color_pad_b_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_X = "ui_color_pad_x";
constexpr const char* PICCOLO_UI_COLOR_PAD_X_HELD = "ui_color_pad_x_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_X_TEXT = "ui_color_pad_x_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_Y = "ui_color_pad_y";
constexpr const char* PICCOLO_UI_COLOR_PAD_Y_HELD = "ui_color_pad_y_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_Y_TEXT = "ui_color_pad_y_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_SHOULDER = "ui_color_pad_shoulder";
constexpr const char* PICCOLO_UI_COLOR_PAD_SHOULDER_HELD = "ui_color_pad_shoulder_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_SHOULDER_TEXT = "ui_color_pad_shoulder_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_STICK = "ui_color_pad_stick";
constexpr const char* PICCOLO_UI_COLOR_PAD_STICK_HELD = "ui_color_pad_stick_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_STICK_NUB = "ui_color_pad_stick_nub";
constexpr const char* PICCOLO_UI_COLOR_PAD_CENTER = "ui_color_pad_center";
constexpr const char* PICCOLO_UI_COLOR_PAD_CENTER_HELD = "ui_color_pad_center_held";
constexpr const char* PICCOLO_UI_COLOR_PAD_CENTER_TEXT = "ui_color_pad_center_text";
constexpr const char* PICCOLO_UI_COLOR_PAD_BORDER = "ui_color_pad_border";
constexpr const char* PICCOLO_UI_COLOR_LIT = "ui_color_lit";
constexpr const char* PICCOLO_UI_COLOR_LIT_DONE = "ui_color_lit_done";
constexpr const char* PICCOLO_UI_COLOR_EDGE = "ui_color_edge";
constexpr const char* PICCOLO_UI_COLOR_BUTTON_IDLE = "ui_color_button_idle";
constexpr const char* PICCOLO_UI_COLOR_BUTTON_IDLE_TEXT = "ui_color_button_idle_text";
constexpr const char* PICCOLO_UI_COLOR_FACE_A = "ui_color_face_a";
constexpr const char* PICCOLO_UI_COLOR_FACE_B = "ui_color_face_b";
constexpr const char* PICCOLO_UI_COLOR_FACE_X = "ui_color_face_x";
constexpr const char* PICCOLO_UI_COLOR_FACE_Y = "ui_color_face_y";
constexpr const char* PICCOLO_UI_COLOR_CONTROL = "ui_color_control";
constexpr const char* PICCOLO_UI_COLOR_OVERRIDE_CORE = "ui_color_override_core";
constexpr const char* PICCOLO_UI_COLOR_OVERRIDE_FOLDER = "ui_color_override_folder";
constexpr const char* PICCOLO_UI_COLOR_OVERRIDE_GAME = "ui_color_override_game";
constexpr const char* PICCOLO_UI_COLOR_BAR = "ui_color_bar";
constexpr const char* PICCOLO_UI_COLOR_BAR_CENTER = "ui_color_bar_center";
constexpr const char* PICCOLO_UI_COLOR_BAR_LIGHT = "ui_color_bar_light";
constexpr const char* PICCOLO_UI_COLOR_BAR_DARK = "ui_color_bar_dark";
constexpr const char* PICCOLO_UI_COLOR_MENU_BOX = "ui_color_menu_box";
constexpr const char* PICCOLO_UI_COLOR_MENU_BOX_LIGHT = "ui_color_menu_box_light";
constexpr const char* PICCOLO_UI_COLOR_MENU_BOX_DARK = "ui_color_menu_box_dark";
constexpr const char* PICCOLO_UI_COLOR_MENU = "ui_color_menu";
constexpr const char* PICCOLO_UI_COLOR_WINDOW = "ui_color_window";
constexpr const char* PICCOLO_UI_COLOR_WINDOW_LIGHT = "ui_color_window_light";
constexpr const char* PICCOLO_UI_COLOR_WINDOW_DARK = "ui_color_window_dark";
constexpr const char* PICCOLO_UI_COLOR_FIELD = "ui_color_field";
constexpr const char* PICCOLO_UI_COLOR_FIELD_HOVER = "ui_color_field_hover";
constexpr const char* PICCOLO_UI_COLOR_HIGHLIGHT = "ui_color_highlight";
constexpr const char* PICCOLO_UI_COLOR_TEXT = "ui_color_text";
constexpr const char* PICCOLO_UI_COLOR_TEXT_HIGHLIGHT = "ui_color_text_highlight";
constexpr const char* PICCOLO_UI_COLOR_TEXT_DISABLED = "ui_color_text_disabled";
constexpr const char* PICCOLO_UI_COLOR_TEXT_SHADOW = "ui_color_text_shadow";
constexpr const char* PICCOLO_AUDIO_DEVICE = "audio_device";
constexpr const char* PICCOLO_AUDIO_VOLUME = "audio_volume";
constexpr const char* PICCOLO_AUDIO_MUTE = "audio_mute";
constexpr const char* PICCOLO_AUDIO_LATENCY = "audio_latency";
constexpr const char* PICCOLO_AUDIO_RATE_CONTROL = "audio_rate_control";
constexpr const char* PICCOLO_AUDIO_MAX_DEVIATION = "audio_max_deviation";
constexpr const char* PICCOLO_AUDIO_QUALITY = "audio_resampler_quality";

// Values of the enumerations above, by index.
constexpr uint32_t PICCOLO_FULLSCREEN_BORDERLESS = 0;     // desktop
constexpr uint32_t PICCOLO_FULLSCREEN_EXCLUSIVE = 1;
constexpr uint32_t PICCOLO_FULLSCREEN_STANDARD = 0;       // Android: at Android's size
constexpr uint32_t PICCOLO_FULLSCREEN_NATIVE_PANEL = 1;   // Android: at the panel's own size
constexpr uint32_t PICCOLO_WINDOW_FIXED = 0;
constexpr uint32_t PICCOLO_WINDOW_DYNAMIC = 1;
constexpr uint32_t PICCOLO_STATISTICS_OFF = 0;
constexpr uint32_t PICCOLO_STATISTICS_FPS = 1;
constexpr uint32_t PICCOLO_STATISTICS_DETAILED = 2;
constexpr uint32_t PICCOLO_STATISTICS_TIMING = 3;
constexpr uint32_t PICCOLO_STATISTICS_TOP_LEFT = 0;   // STATISTICS POSITION: the four corners
constexpr uint32_t PICCOLO_STATISTICS_TOP_RIGHT = 1;
constexpr uint32_t PICCOLO_STATISTICS_BOTTOM_LEFT = 2;
constexpr uint32_t PICCOLO_STATISTICS_BOTTOM_RIGHT = 3;
constexpr uint32_t PICCOLO_STATISTICS_CUSTOM = 4;       // where it was dragged (piccolo_settings_statistics_spot)

// The pass 0 controls: each setting and the pass 0 parameter it sets.
struct PiccoloPass0Control
{
    const char* key;     // a PICCOLO_IMAGE_* setting (real)
    const char* param;   // its #pragma parameter in pass0.slang
};
constexpr uint32_t PICCOLO_PASS0_CONTROL_COUNT = 10;
extern const PiccoloPass0Control PICCOLO_PASS0_CONTROLS[PICCOLO_PASS0_CONTROL_COUNT];

// What control `index` gives pass 0: its setting, or its neutral value (its
// default) with COLOR off or `original` (HOLD: ORIGINAL). The settings keep their values.
float piccolo_pass0_value(const Settings* settings, uint32_t index, bool original);

// The color profile's pass 0 parameters (frontends-common's
// picture_color_profile_params, named by PICTURE_PROFILE_PARAM_NAMES): the
// chosen profile's numbers and the strength. NONE's with COLOR off or `original`.
void piccolo_color_profile_params(const Settings* settings, bool original, float values[PICTURE_PROFILE_PARAM_COUNT]);

// Bytes for a device name, the end included. It is the network's limit
// (NET_DEVICE_NAME_MAX + 1, net_trust.h; main.cpp checks they agree): settings
// do not depend on the net library, so the number is kept here.
constexpr size_t PICCOLO_DEVICE_NAME_SIZE = 64;

// Makes `name` (frontends-common's net_device_default_name_here: "KITCHEN")
// the default of the NAME setting (a non-empty name; "" leaves it
// as it was, PICCOLO at first). Call it before settings_init: nothing is
// written to piccolo.cfg for it, so a saved name always wins.
void piccolo_settings_set_default_name(const char* name);

const SettingDescriptor* piccolo_settings_table();
uint32_t piccolo_settings_count();

// The Picture settings as viewport settings (frame and window sizes not touched).
void piccolo_settings_viewport(const Settings* settings, ViewportInput* input);

// SCREEN LAYOUT's mode, and SCREEN GAP as a share of a view's height (0: NONE).
ScreenLayoutMode piccolo_settings_screen_layout(const Settings* settings);
float piccolo_settings_screen_gap_share(const Settings* settings);
// SCREEN LAYOUT's modes in the setting's order (SCREEN MANAGER's tiles).
uint32_t piccolo_settings_screen_layout_count();
ScreenLayoutMode piccolo_settings_screen_layout_at(uint32_t index);
// The setting's value for a mode (SCREEN MANAGER writes it), and its label.
const char* piccolo_settings_screen_layout_value(ScreenLayoutMode mode);
Str piccolo_settings_screen_layout_label(ScreenLayoutMode mode);

TimingMode piccolo_settings_timing(const Settings* settings);

// The game folders that are set, in order (forward slashes).
void piccolo_settings_game_folders(const Settings* settings, std::vector<std::string>* folders);

// `folder` into game folder `wanted`, or into the first empty one before it
// (the slots have no gaps; PICCOLO_GAME_FOLDER_MAX: the first empty one).
// False when it's in the list already, or there's no empty one.
bool piccolo_settings_put_game_folder(Settings* settings, uint32_t wanted, const char* folder);

// The folder setting `key`, a game folder's (as above) or another.
bool piccolo_settings_set_folder(Settings* settings, const char* key, const char* folder);

// Removes game folder `index`; the ones after it move up one. True if it
// was set.
bool piccolo_settings_remove_game_folder(Settings* settings, uint32_t index);

// Moves the game folders up so no slot is empty before a set one, keeping
// their order (a file edited by hand may have gaps). Writes only when
// something moves: a file that is already compact is not marked dirty.
void piccolo_settings_compact_game_folders(Settings* settings);

// After loading: settings kept under an older key moved to their place.
// display_native_panel (Android, December 2026) became FULLSCREEN TYPE's
// NATIVE PANEL: "true" sets it on Android; the old key goes everywhere.
// show_fps (SHOW FPS, a switch) became STATISTICS: "true" sets DETAILED
// (what it showed). Writes only when there was something to move.
void piccolo_settings_upgrade(Settings* settings);

// STATISTICS (PICCOLO_STATISTICS_OFF / _FPS / _DETAILED) and its corner
// (PICCOLO_STATISTICS_TOP_LEFT...).
uint32_t piccolo_settings_statistics(const Settings* settings);
uint32_t piccolo_settings_statistics_position(const Settings* settings);
// Where POSITION puts the card: shares (0..1) of the room it can move in, 0, 0
// the top left corner.
void piccolo_settings_statistics_spot(const Settings* settings, bool upright, float* x, float* y);
// The card was dragged there: CUSTOM. From a corner, the other way up stays in that corner.
void piccolo_settings_set_statistics_spot(Settings* settings, bool upright, float x, float y);

// LOG LEVEL: the lowest of piccolo's own lines shown.
LogLevel piccolo_settings_log_level(const Settings* settings);

// CORE LOG LEVEL: the lowest of the cores' lines shown, into `level`; false: OFF.
bool piccolo_settings_core_log_level(const Settings* settings, LogLevel* level);

// The language to show: an index for piccolo_language_code() (piccolo_text.h).
// "auto" picks the first of the system's preferred languages piccolo has,
// else English.
uint32_t piccolo_settings_language(const Settings* settings);

// UI SIZE as steps from AUTO: -5 .. -1, 0 (AUTO), +1 or +2.
int32_t piccolo_settings_ui_size_offset(const Settings* settings);
// HUD SIZE's steps from UI SIZE's scale (-2 .. +2; 0: AS UI SIZE).
int32_t piccolo_settings_hud_size_offset(const Settings* settings);
// The HUD's scale for a UI scale `ui_scale` (never below 1).
int32_t piccolo_settings_hud_scale(const Settings* settings, int32_t ui_scale);
// Sets UI SIZE to `offset` steps from AUTO, kept to -5 .. +2 (global).
// False when it was already there.
bool piccolo_settings_set_ui_size_offset(Settings* settings, int32_t offset);
// UI HELP SIZE's steps from UI SIZE's scale `ui_scale` (-2 .. +2). Its default,
// one step under, never makes the help smaller than 2x.
int32_t piccolo_settings_help_size_offset(const Settings* settings, int32_t ui_scale);
// The defaults that differ on a phone (HUD SIZE); before the settings load.
void piccolo_settings_set_phone_defaults(bool phone);

// Low latency: frames in flight (1 or 2).
uint32_t piccolo_settings_frames_in_flight(const Settings* settings);

// The low latency presets: they set the four latency settings at once.
// Index 0..2 = NORMAL (what RESET ALL leaves), LOW, LOWER;
// piccolo_settings_latency_preset() gives the one the current values (at
// `layer`) match, or 3 (CUSTOM).
constexpr uint32_t PICCOLO_LATENCY_PRESET_COUNT = 3;
Str piccolo_settings_latency_preset_name(uint32_t preset);
uint32_t piccolo_settings_latency_preset(const Settings* settings, SettingLayer layer);
bool piccolo_settings_apply_latency_preset(Settings* settings, SettingLayer layer, uint32_t preset);

// The Interface settings as the UI's palette.
void piccolo_settings_palette(const Settings* settings, RetroUiPalette* palette);

// The themes (RetroUiTheme): they set every interface color at once.
// piccolo_settings_ui_theme() gives the one the colors match, or
// RetroUiTheme::count (CUSTOM).
Str piccolo_settings_ui_theme_name(RetroUiTheme theme);
RetroUiTheme piccolo_settings_ui_theme(const Settings* settings);
bool piccolo_settings_apply_ui_theme(Settings* settings, RetroUiTheme theme);

// A theme from a file: themes/<file>.cfg, next to the program or in piccolo's
// folder. The same ui_ keys as piccolo.cfg's interface settings, plus "name"
// (what THEME shows; without it, the file's name in capitals). Keys the file
// doesn't set come from BLUE. See themes/example.cfg.
//
// A file named *-custom.cfg is one of the user's own (SAVE THEME writes them):
// listed in CUSTOM THEME. The others ship with piccolo: listed in THEME.
struct PiccoloThemeFile
{
    std::string    name;
    std::string    path;            // the file it came from
    std::string    file;            // its name, "gray.cfg": ui_theme is "file:" + this
    bool           custom = false;  // a *-custom.cfg file
    RetroUiPalette palette = {};
};

// Adds every *.cfg in `directory` (a missing folder adds nothing). A theme
// with the same name and kind (shipped or custom) as one already in the list
// replaces it, so the folder loaded last wins.
void piccolo_themes_load_directory(std::vector<PiccoloThemeFile>* themes, const char* directory);

// SAVE THEME: the interface settings as they are now, as a custom theme
// named `name` in `directory` (made if missing): the file of a custom theme
// there with that name, else a new <name>-custom.cfg (lower case, letters and
// digits), so a shipped theme is never overwritten. The theme goes in
// `themes` (replacing the custom one with the same name). False (logged) if
// the file can't be written.
bool piccolo_themes_save(const Settings* settings, const char* name, const char* directory,
                         std::vector<PiccoloThemeFile>* themes);

// Whether the interface settings are exactly `palette`, and setting them all to it.
bool piccolo_settings_ui_palette_is(const Settings* settings, const RetroUiPalette* palette);
bool piccolo_settings_apply_ui_palette(Settings* settings, const RetroUiPalette* palette);

// The interface's colors and switches are settings under retroui's keys
// (retro_ui_theme.h); true if this table has every one of them (each
// missing one is logged).
bool piccolo_settings_check_ui_keys(const Settings* settings);

// After loading: when the global settings set some interface colors but not
// others (a settings file from before those were added), the missing ones
// come from the theme the saved ones match best, so a new theme color
// doesn't fall back to PICCOLO's inside another theme. Does nothing when no
// interface setting is saved. True if it set anything.
bool piccolo_settings_complete_ui_theme(Settings* settings);

// TESTING AID (Andrés, 2026-12-05: every theme captured quickly; F12 with
// --testing): the built-in theme after the current one (after the
// last, or a theme file, the first), applied as THEME's preset does (its
// colors and ui_theme). Returns it.
RetroUiTheme piccolo_settings_next_ui_theme(Settings* settings);

// ui_theme's value for a built-in theme and for a theme file.
std::string piccolo_ui_theme_id(RetroUiTheme theme);
std::string piccolo_ui_theme_file_id(const PiccoloThemeFile* theme);

// The palette of theme `id` (ui_theme's value). False, and BLUE, when no
// such theme is there (a file deleted since).
bool piccolo_ui_theme_palette(const char* id, const std::vector<PiccoloThemeFile>* themes, RetroUiPalette* palette);

// At start, after the theme files are read: the interface settings from the
// theme ui_theme names. A piccolo.cfg from before ui_theme kept the colors
// themselves: they name the theme they match (BLUE and PURPLE as they were
// before buttons got a face of their own count as today's), else they are
// saved in `themes_directory` as a custom theme, SAVED THEME, and that is
// the theme from then on.
void piccolo_settings_start_ui_theme(Settings* settings, std::vector<PiccoloThemeFile>* themes,
                                     const char* themes_directory);

// Saves piccolo.cfg without the interface's colors, switches and levels (the
// theme's: ui_theme says which).
bool piccolo_settings_save(Settings* settings, const char* path);

// The interface color settings in table order, for the Interface tab.
uint32_t piccolo_settings_ui_color_count();
const char* piccolo_settings_ui_color_key(uint32_t index);

// One of the touch gamepad's four opacities: who changes it also sets
// touch_pad_look_set, so it wins over the theme's.
bool piccolo_settings_touch_pad_look_key(const char* key);

// The Input settings (SETTINGS > INPUT) as the input layer's.
void piccolo_settings_input(const Settings* settings, InputSettings* input);

// HOLD TO CLOSE WINDOW, in milliseconds.
uint64_t piccolo_settings_close_ms(const Settings* settings);

// The ports piccolo shows (CONTROLS, the ports' tabs, DEVICES, the network's
// lists): as many as INPUT > PORTS says, no more than the core describes
// (`core_ports`; 0 = it says nothing).
uint32_t piccolo_settings_ports(const Settings* settings, uint32_t core_ports);

// INPUT > ENABLE OSK resolved for this machine ("auto" decided here).
bool piccolo_settings_osk(const Settings* settings);

// INPUT > OVERLAY > ON-SCREEN GAMEPAD > SHOW: 0 auto, 1 on, 2 off (OnscreenPadShow's order).
uint32_t piccolo_settings_touch_pad(const Settings* settings);

// The Sound settings as audio_output's config.
void piccolo_settings_audio(const Settings* settings, AudioOutputConfig* config);

// Fixed window mode: the window's aspect and height from the settings.
double piccolo_settings_window_aspect(const Settings* settings);
uint32_t piccolo_settings_window_height(const Settings* settings);
