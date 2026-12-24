#include "piccolo_settings.h"
#include "platform.h"

#include "host_fs.h"
#include "host_utf8.h"
#include "device_name.h"   // NET_DEVICE_NAME_TYPED_MAX
#include "picture_settings.h"   // SCALING, FILTER, COLOR PROFILE: shared with piccoletto
#include "piccolo_text.h"
#include "retro_ui_theme.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

// --- Enum values: key in the file, label on screen --------------------------

static const SettingEnumValue ASPECT_VALUES[] = {
    {"core", text_id(Str::value_aspect_core)},
    {"square_pixels", text_id(Str::value_aspect_square_pixels)},
    {"4:3"},
    {"16:9"},
    {"16:10"},
    {"8:7"},
    {"3:2"},
    {"5:4"},
    {"stretch", text_id(Str::value_aspect_stretch)},
};

// The keys are frontends-common's (picture_settings.h), the words piccolo's.
static const SettingEnumValue SCALING_VALUES[] = {
    {PICTURE_SCALING_KEYS[0], text_id(Str::value_scaling_full)},
    {PICTURE_SCALING_KEYS[1], text_id(Str::value_scaling_integer_under)},
    {PICTURE_SCALING_KEYS[2], text_id(Str::value_scaling_integer_over)},
    {PICTURE_SCALING_KEYS[3], text_id(Str::value_scaling_auto)},
};

// In SCREEN MANAGER's order (its tiles: piccolo_settings_screen_layout_at).
static const SettingEnumValue SCREEN_LAYOUT_VALUES[] = {
    {"auto", text_id(Str::value_screen_layout_auto)},
    {"side_by_side", text_id(Str::value_screen_layout_side_by_side)},
    {"stacked", text_id(Str::value_screen_layout_stacked)},
    {"primary_secondary", text_id(Str::value_screen_layout_primary_secondary)},
    {"primary", text_id(Str::value_screen_layout_primary)},
};
constexpr uint32_t SCREEN_LAYOUT_COUNT = sizeof(SCREEN_LAYOUT_VALUES) / sizeof(SCREEN_LAYOUT_VALUES[0]);

static const SettingEnumValue SCREEN_GAP_VALUES[] = {
    {"none", text_id(Str::value_screen_gap_none)},
    {"small", text_id(Str::value_screen_gap_small)},
    {"ds", text_id(Str::value_screen_gap_ds)},
};
constexpr uint32_t SCREEN_GAP_COUNT = sizeof(SCREEN_GAP_VALUES) / sizeof(SCREEN_GAP_VALUES[0]);

static const SettingEnumValue FILTER_VALUES[] = {
    {PICTURE_FILTER_KEYS[0], text_id(Str::value_filter_nearest)},
    {PICTURE_FILTER_KEYS[1], text_id(Str::value_filter_bilinear)},
    {PICTURE_FILTER_KEYS[2], text_id(Str::value_filter_sharp_bilinear)},
};

static const SettingEnumValue COLOR_PROFILE_VALUES[] = {
    {PICTURE_COLOR_PROFILE_KEYS[0], text_id(Str::value_color_profile_none)},
    {PICTURE_COLOR_PROFILE_KEYS[1], text_id(Str::value_color_profile_gba)},
    {PICTURE_COLOR_PROFILE_KEYS[2], text_id(Str::value_color_profile_gba_sp101)},
    {PICTURE_COLOR_PROFILE_KEYS[3], text_id(Str::value_color_profile_gba_nso)},
    {PICTURE_COLOR_PROFILE_KEYS[4], text_id(Str::value_color_profile_gbc)},
    {PICTURE_COLOR_PROFILE_KEYS[5], text_id(Str::value_color_profile_gbc_gambatte)},
    {PICTURE_COLOR_PROFILE_KEYS[6], text_id(Str::value_color_profile_gb_micro)},
    {PICTURE_COLOR_PROFILE_KEYS[7], text_id(Str::value_color_profile_nds)},
    {PICTURE_COLOR_PROFILE_KEYS[8], text_id(Str::value_color_profile_nds_lite)},
    {PICTURE_COLOR_PROFILE_KEYS[9], text_id(Str::value_color_profile_psp)},
    {PICTURE_COLOR_PROFILE_KEYS[10], text_id(Str::value_color_profile_switch_oled)},
    {PICTURE_COLOR_PROFILE_KEYS[11], text_id(Str::value_color_profile_palm)},
    {PICTURE_COLOR_PROFILE_KEYS[12], text_id(Str::value_color_profile_vba)},
    {PICTURE_COLOR_PROFILE_KEYS[13], text_id(Str::value_color_profile_ntsc)},
};
constexpr uint32_t COLOR_PROFILE_COUNT = sizeof(COLOR_PROFILE_VALUES) / sizeof(COLOR_PROFILE_VALUES[0]);
static_assert(COLOR_PROFILE_COUNT == PICTURE_COLOR_PROFILE_COUNT, "a word for every shared color profile");

static const SettingEnumValue POSITION_VALUES[] = {
    {"top_left", text_id(Str::value_position_top_left)},       {"top", text_id(Str::value_position_top)},       {"top_right", text_id(Str::value_position_top_right)},
    {"left", text_id(Str::value_position_left)},               {"center", text_id(Str::value_position_center)}, {"right", text_id(Str::value_position_right)},
    {"bottom_left", text_id(Str::value_position_bottom_left)}, {"bottom", text_id(Str::value_position_bottom)}, {"bottom_right", text_id(Str::value_position_bottom_right)},
};

static const SettingEnumValue TIMING_VALUES[] = {
    {"vsync", text_id(Str::value_timing_vsync)},
    {"exact", text_id(Str::value_timing_exact)},
};

static const SettingEnumValue SCREENSHOT_MODE_VALUES[] = {
    {"raw", text_id(Str::value_screenshot_raw)},
    {"gpu", text_id(Str::value_screenshot_gpu)},
    {"both", text_id(Str::value_screenshot_both)},
};
constexpr uint32_t SCREENSHOT_MODE_COUNT = sizeof(SCREENSHOT_MODE_VALUES) / sizeof(SCREENSHOT_MODE_VALUES[0]);

static const SettingEnumValue STATISTICS_VALUES[] = {
    {"off", text_id(Str::value_statistics_off)},
    {"fps", text_id(Str::value_statistics_fps)},
    {"detailed", text_id(Str::value_statistics_detailed)},
    {"timing", text_id(Str::value_statistics_timing)},
};
constexpr uint32_t STATISTICS_COUNT = sizeof(STATISTICS_VALUES) / sizeof(STATISTICS_VALUES[0]);

// LOGGING: LOG LEVEL from the fewest lines to the most (log_level_at);
// CORE LOG LEVEL the same after OFF.
static const SettingEnumValue LOG_LEVEL_VALUES[] = {
    {"errors", text_id(Str::value_log_errors)},
    {"warnings", text_id(Str::value_log_warnings)},
    {"info", text_id(Str::value_log_info)},
    {"debug", text_id(Str::value_log_debug)},
};
constexpr uint32_t LOG_LEVEL_COUNT = sizeof(LOG_LEVEL_VALUES) / sizeof(LOG_LEVEL_VALUES[0]);

static const SettingEnumValue CORE_LOG_LEVEL_VALUES[] = {
    {"off", text_id(Str::value_log_off)},
    {"errors", text_id(Str::value_log_errors)},
    {"warnings", text_id(Str::value_log_warnings)},
    {"info", text_id(Str::value_log_info)},
    {"debug", text_id(Str::value_log_debug)},
};
constexpr uint32_t CORE_LOG_LEVEL_COUNT = sizeof(CORE_LOG_LEVEL_VALUES) / sizeof(CORE_LOG_LEVEL_VALUES[0]);

// In PICCOLO_STATISTICS_*'s order.
static const SettingEnumValue STATISTICS_POSITION_VALUES[] = {
    {"top_left", text_id(Str::value_position_top_left)},
    {"top_right", text_id(Str::value_position_top_right)},
    {"bottom_left", text_id(Str::value_position_bottom_left)},
    {"bottom_right", text_id(Str::value_position_bottom_right)},
    {"custom", text_id(Str::value_position_custom)},
};
constexpr uint32_t STATISTICS_POSITION_COUNT = sizeof(STATISTICS_POSITION_VALUES) / sizeof(STATISTICS_POSITION_VALUES[0]);

static const SettingEnumValue REWIND_VALUES[] = {
    {"off", text_id(Str::value_rewind_off)},
    {"auto", text_id(Str::value_rewind_auto)},
    {"scrub", text_id(Str::value_rewind_scrub)},
    {"snapshots", text_id(Str::value_rewind_snapshots)},
};
constexpr uint32_t REWIND_COUNT = sizeof(REWIND_VALUES) / sizeof(REWIND_VALUES[0]);

// MB ("auto": 256, 128 on Android).
static const SettingEnumValue REWIND_MEMORY_VALUES[] = {
    {"auto", text_id(Str::value_memory_auto)}, {"128", text_id(Str::value_memory_128)},
    {"256", text_id(Str::value_memory_256)},   {"512", text_id(Str::value_memory_512)},
    {"1024", text_id(Str::value_memory_1024)}, {"2048", text_id(Str::value_memory_2048)},
};
constexpr uint32_t REWIND_MEMORY_COUNT = sizeof(REWIND_MEMORY_VALUES) / sizeof(REWIND_MEMORY_VALUES[0]);

static const SettingEnumValue REWIND_KNOWN_VALUES[] = {
    {"auto", text_id(Str::value_rewind_auto)},
    {"scrub", text_id(Str::value_rewind_scrub)},
    {"snapshots", text_id(Str::value_rewind_snapshots)},
};
constexpr uint32_t REWIND_KNOWN_COUNT = sizeof(REWIND_KNOWN_VALUES) / sizeof(REWIND_KNOWN_VALUES[0]);

static const SettingEnumValue LANGUAGE_VALUES[] = {
    {"auto", text_id(Str::value_language_auto)},
    {"en", text_id(Str::value_language_english)},
    {"es", text_id(Str::value_language_spanish)},
};
constexpr uint32_t LANGUAGE_COUNT = sizeof(LANGUAGE_VALUES) / sizeof(LANGUAGE_VALUES[0]);
// "auto" comes first, then one value per language: piccolo_settings_language() returns choice - 1.
static_assert(LANGUAGE_COUNT == PICCOLO_LANGUAGE_COUNT + 1, "auto, then one value per language");

static const SettingEnumValue OSK_VALUES[] = {
    {"auto", text_id(Str::value_osk_auto)},
    {"on", text_id(Str::value_osk_on)},
    {"off", text_id(Str::value_osk_off)},
};
constexpr uint32_t OSK_COUNT = sizeof(OSK_VALUES) / sizeof(OSK_VALUES[0]);

// UI SIZE: five steps smaller (down to -5 for a 4K screen, Andrés
// 2026-12-05), AUTO, a step and two bigger (Andrés, 2026-12-04: AUTO where
// the 0 goes). Saved by key, so files from
// before the reordering read the same. The labels shown are the scale each
// gives on this screen now (ui_size_labels.h); these are the fallback.
static const SettingEnumValue UI_SIZE_VALUES[] = {
    {"-5"},
    {"-4"},
    {"-3"},
    {"-2"},
    {"-1"},
    {"auto", text_id(Str::value_ui_size_auto)},
    {"+1"},
    {"+2"},
};
constexpr uint32_t UI_SIZE_COUNT = sizeof(UI_SIZE_VALUES) / sizeof(UI_SIZE_VALUES[0]);
static const int32_t UI_SIZE_OFFSETS[] = {-5, -4, -3, -2, -1, 0, 1, 2};
static_assert(sizeof(UI_SIZE_OFFSETS) / sizeof(UI_SIZE_OFFSETS[0]) == UI_SIZE_COUNT, "one offset per UI SIZE value");

// HUD SIZE: whole steps from UI SIZE's scale, AS UI SIZE in the middle
// (Andrés, 2026-12-21). Saved by key.
static const SettingEnumValue HUD_SIZE_VALUES[] = {
    {"-2", text_id(Str::value_hud_size_smaller_2)},
    {"-1", text_id(Str::value_hud_size_smaller_1)},
    {"auto", text_id(Str::value_hud_size_auto)},
    {"+1", text_id(Str::value_hud_size_bigger_1)},
    {"+2", text_id(Str::value_hud_size_bigger_2)},
};
constexpr uint32_t HUD_SIZE_COUNT = sizeof(HUD_SIZE_VALUES) / sizeof(HUD_SIZE_VALUES[0]);
static const int32_t HUD_SIZE_OFFSETS[] = {-2, -1, 0, 1, 2};
static_assert(sizeof(HUD_SIZE_OFFSETS) / sizeof(HUD_SIZE_OFFSETS[0]) == HUD_SIZE_COUNT, "one offset per HUD SIZE value");

// UI HELP SIZE: whole steps from UI SIZE's scale, as HUD SIZE (Andrés,
// 2026-12-21). The keys of the old SMALL and NORMAL kept: -1 and 0.
static const SettingEnumValue HELP_TEXT_SIZE_VALUES[] = {
    {"-2", text_id(Str::value_hud_size_smaller_2)},
    {"small", text_id(Str::value_hud_size_smaller_1)},
    {"normal", text_id(Str::value_hud_size_auto)},
    {"+1", text_id(Str::value_hud_size_bigger_1)},
    {"+2", text_id(Str::value_hud_size_bigger_2)},
};
constexpr uint32_t HELP_TEXT_SIZE_COUNT = sizeof(HELP_TEXT_SIZE_VALUES) / sizeof(HELP_TEXT_SIZE_VALUES[0]);
static_assert(HELP_TEXT_SIZE_COUNT == HUD_SIZE_COUNT, "UI HELP SIZE has HUD SIZE's steps");

constexpr int32_t HELP_DEFAULT_LEAST = 2;   // UI HELP SIZE's default scale at least this (piccolo_settings_help_size_offset)

// HUD SIZE's default: AS UI SIZE, one step smaller on a phone (Andrés, 2026-12-21).
static char g_default_hud_size[8] = "auto";

static const SettingEnumValue TOUCH_PAD_VALUES[] = {
    {"auto", text_id(Str::value_touch_pad_auto)},
    {"on", text_id(Str::value_touch_pad_on)},
    {"off", text_id(Str::value_touch_pad_off)},
};
constexpr uint32_t TOUCH_PAD_COUNT = sizeof(TOUCH_PAD_VALUES) / sizeof(TOUCH_PAD_VALUES[0]);

static const SettingEnumValue FRAMES_IN_FLIGHT_VALUES[] = {
    {"2", text_id(Str::value_frames_2)},
    {"1", text_id(Str::value_frames_1)},
};
constexpr uint32_t FRAMES_IN_FLIGHT_COUNT = sizeof(FRAMES_IN_FLIGHT_VALUES) / sizeof(FRAMES_IN_FLIGHT_VALUES[0]);

// FULLSCREEN TYPE: on Android (always full screen) the size piccolo draws
// at, Android's or the panel's (PiccoloActivity.applyNativePanel; Andrés,
// 2026-12-04: "al final sí es un modo de fullscreen"); the desktop's kinds
// of full screen elsewhere. Indices: PICCOLO_FULLSCREEN_*.
#if defined(SDL_PLATFORM_ANDROID)
static const SettingEnumValue FULLSCREEN_TYPE_VALUES[] = {
    {"standard", text_id(Str::value_fullscreen_standard)},
    {"native_panel", text_id(Str::value_fullscreen_native_panel)},
};
constexpr const char* FULLSCREEN_TYPE_DEFAULT = "standard";
constexpr Str FULLSCREEN_TYPE_HELP = Str::setting_fullscreen_type_help_android;
#else
static const SettingEnumValue FULLSCREEN_TYPE_VALUES[] = {
    {"borderless", text_id(Str::value_fullscreen_borderless)},
    {"exclusive", text_id(Str::value_fullscreen_exclusive)},
};
constexpr const char* FULLSCREEN_TYPE_DEFAULT = "borderless";
constexpr Str FULLSCREEN_TYPE_HELP = Str::setting_fullscreen_type_help;
#endif

static const SettingEnumValue WINDOW_MODE_VALUES[] = {
    {"fixed", text_id(Str::value_window_fixed)},
    {"dynamic", text_id(Str::value_window_dynamic)},
};

static const SettingEnumValue WINDOW_ASPECT_VALUES[] = {
    {"16:9"},
    {"16:10"},
    {"4:3"},
};
static const double WINDOW_ASPECTS[] = {16.0 / 9.0, 16.0 / 10.0, 4.0 / 3.0};
static_assert(sizeof(WINDOW_ASPECTS) / sizeof(WINDOW_ASPECTS[0]) == sizeof(WINDOW_ASPECT_VALUES) / sizeof(WINDOW_ASPECT_VALUES[0]),
              "one ratio per window aspect value");

static const SettingEnumValue WINDOW_HEIGHT_VALUES[] = {
    {"720"},
    {"900"},
    {"1080"},
    {"1200"},
    {"1440"},
    {"2160"},   // a 4K screen at 100% (Andrés, 2026-12-21); 1080 stays the default
};
static const uint32_t WINDOW_HEIGHTS[] = {720, 900, 1080, 1200, 1440, 2160};
static_assert(sizeof(WINDOW_HEIGHTS) / sizeof(WINDOW_HEIGHTS[0]) == sizeof(WINDOW_HEIGHT_VALUES) / sizeof(WINDOW_HEIGHT_VALUES[0]),
              "one height per window height value");

constexpr uint32_t FULLSCREEN_TYPE_COUNT = sizeof(FULLSCREEN_TYPE_VALUES) / sizeof(FULLSCREEN_TYPE_VALUES[0]);
constexpr uint32_t WINDOW_MODE_COUNT = sizeof(WINDOW_MODE_VALUES) / sizeof(WINDOW_MODE_VALUES[0]);
constexpr uint32_t WINDOW_ASPECT_COUNT = sizeof(WINDOW_ASPECT_VALUES) / sizeof(WINDOW_ASPECT_VALUES[0]);
constexpr uint32_t WINDOW_HEIGHT_COUNT = sizeof(WINDOW_HEIGHT_VALUES) / sizeof(WINDOW_HEIGHT_VALUES[0]);

static const SettingEnumValue LATENCY_VALUES[] = {
    {"auto", text_id(Str::value_latency_auto)},
    {"40"},
    {"50"},
    {"60"},
    {"80"},
    {"100"},
    {"120"},
    {"160"},
    {"200"},
};
// The browser: sound is fed from the page's one thread (no AudioWorklet
// yet), where any long frame drains a short buffer; AUTO starts higher.
constexpr uint32_t AUTO_LATENCY_START_MS = PICCOLO_BROWSER ? 100 : RATE_CONTROL_AUTO_START_MS;
static const uint32_t LATENCIES[] = {AUTO_LATENCY_START_MS, 40, 50, 60, 80, 100, 120, 160, 200};
constexpr uint32_t LATENCY_COUNT = sizeof(LATENCY_VALUES) / sizeof(LATENCY_VALUES[0]);
static_assert(sizeof(LATENCIES) / sizeof(LATENCIES[0]) == LATENCY_COUNT, "one latency per value (\"auto\" is entry 0 in both)");

static const SettingEnumValue QUALITY_VALUES[] = {
    {"fastest", text_id(Str::value_quality_fastest)},
    {"medium", text_id(Str::value_quality_medium)},
    {"best", text_id(Str::value_quality_best)},
};
static const AudioQuality QUALITIES[] = {AudioQuality::fastest, AudioQuality::medium, AudioQuality::best};
constexpr uint32_t QUALITY_COUNT = sizeof(QUALITY_VALUES) / sizeof(QUALITY_VALUES[0]);
static_assert(sizeof(QUALITIES) / sizeof(QUALITIES[0]) == QUALITY_COUNT, "one quality per value");

constexpr uint32_t ASPECT_COUNT = sizeof(ASPECT_VALUES) / sizeof(ASPECT_VALUES[0]);
constexpr uint32_t SCALING_COUNT = sizeof(SCALING_VALUES) / sizeof(SCALING_VALUES[0]);
constexpr uint32_t FILTER_COUNT = sizeof(FILTER_VALUES) / sizeof(FILTER_VALUES[0]);
static_assert(SCALING_COUNT == PICTURE_SCALING_COUNT && FILTER_COUNT == PICTURE_FILTER_COUNT,
              "a word for every shared scaling and filter");
constexpr uint32_t POSITION_COUNT = sizeof(POSITION_VALUES) / sizeof(POSITION_VALUES[0]);
constexpr uint32_t TIMING_COUNT = sizeof(TIMING_VALUES) / sizeof(TIMING_VALUES[0]);

// --- The settings table -----------------------------------------------------

constexpr int32_t CROP_MAX = 128;   // core pixels per edge

// The device name's default (NET > NAME). It starts as PICCOLO and app startup
// replaces it with "HOSTNAME" before the settings are created, so the
// table can point at it: settings_get returns this pointer for a name nobody
// saved. Room for the longest device name the network carries.
static char g_default_net_name[PICCOLO_DEVICE_NAME_SIZE] = "PICCOLO";

static const SettingDescriptor SETTINGS[] = {
    // General (global-only)
    {.key = PICCOLO_LANGUAGE, .type = SettingType::enumeration, .default_value = "auto", .values = LANGUAGE_VALUES,
     .value_count = LANGUAGE_COUNT, .label = text_id(Str::setting_language),
     .help = text_id(Str::setting_language_help)},
    {.key = PICCOLO_PAUSE_IN_MENU, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_pause_in_menu), .help = text_id(Str::setting_pause_in_menu_help)},
    {.key = PICCOLO_PAUSE_ON_FOCUS_LOSS, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_pause_on_focus_loss), .help = text_id(Str::setting_pause_on_focus_loss_help)},
    {.key = PICCOLO_PAUSE_ON_DISCONNECT, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_pause_on_disconnect), .help = text_id(Str::setting_pause_on_disconnect_help)},
    {.key = PICCOLO_SCREENSAVER_WHEN_PAUSED, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_screensaver),
     .help = text_id(Str::setting_screensaver_help)},
    {.key = PICCOLO_SAVESTATE_ON_EXIT, .type = SettingType::boolean, .default_value = "true", .overridable = true,
     .label = text_id(Str::setting_savestate_on_exit), .help = text_id(Str::setting_savestate_on_exit_help)},
    // Input (overridable per core / game; the bindings are per controller, in input.cfg)
    {.key = PICCOLO_INPUT_SHARE_PORT1, .type = SettingType::boolean, .default_value = "true", .overridable = true,
     .label = text_id(Str::setting_input_share_port1), .help = text_id(Str::setting_input_share_port1_help)},
    {.key = PICCOLO_INPUT_PRESS_TIME, .type = SettingType::real, .default_value = "5", .min_real = 1.0, .max_real = 15.0,
     .step_real = 0.5, .label = text_id(Str::setting_input_press_time),
     .help = text_id(Str::setting_input_press_time_help), .real_format = "%.1f S"},
    {.key = PICCOLO_INPUT_HOLD_TIME, .type = SettingType::real, .default_value = "1", .min_real = 0.1, .max_real = 5.0,
     .step_real = 0.1, .label = text_id(Str::setting_input_hold_time),
     .help = text_id(Str::setting_input_hold_time_help), .real_format = "%.1f S"},
    {.key = PICCOLO_INPUT_CLOSE_TIME, .type = SettingType::real, .default_value = "1", .min_real = 0.1, .max_real = 5.0,
     .step_real = 0.1, .label = text_id(Str::setting_input_close_time),
     .help = text_id(Str::setting_input_close_time_help), .real_format = "%.1f S"},
    {.key = PICCOLO_INPUT_OSK, .type = SettingType::enumeration, .default_value = "auto", .values = OSK_VALUES,
     .value_count = OSK_COUNT, .label = text_id(Str::setting_input_osk), .help = text_id(Str::setting_input_osk_help)},
    {.key = PICCOLO_TOUCH_PAD, .type = SettingType::enumeration, .default_value = "auto", .overridable = true, .values = TOUCH_PAD_VALUES,
     .value_count = TOUCH_PAD_COUNT, .label = text_id(Str::setting_touch_pad), .help = text_id(Str::setting_touch_pad_help)},
    {.key = PICCOLO_TOUCH_PAD_STYLE, .type = SettingType::text, .default_value = "", .overridable = true,
     .label = text_id(Str::setting_touch_pad_style), .help = text_id(Str::setting_touch_pad_style_help)},
    {.key = PICCOLO_TOUCH_PAD_OPACITY, .type = SettingType::integer, .default_value = "20", .overridable = true, .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_touch_pad_opacity), .help = text_id(Str::setting_touch_pad_opacity_help)},
    {.key = PICCOLO_TOUCH_PAD_BORDER_OPACITY, .type = SettingType::integer, .default_value = "50", .overridable = true, .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_touch_pad_border_opacity), .help = text_id(Str::setting_touch_pad_border_opacity_help)},
    {.key = PICCOLO_TOUCH_PAD_LABEL_OPACITY, .type = SettingType::integer, .default_value = "70", .overridable = true, .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_touch_pad_label_opacity), .help = text_id(Str::setting_touch_pad_label_opacity_help)},
    {.key = PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY, .type = SettingType::integer, .default_value = "100", .overridable = true, .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_touch_pad_background_opacity), .help = text_id(Str::setting_touch_pad_background_opacity_help)},
    {.key = PICCOLO_TOUCH_PAD_LOOK_SET, .type = SettingType::boolean, .default_value = "false"},
    {.key = PICCOLO_TOUCH_PAD_VIBRATE, .type = SettingType::boolean, .default_value = "true", .overridable = true,
     .label = text_id(Str::setting_touch_pad_vibrate), .help = text_id(Str::setting_touch_pad_vibrate_help)},
    // 200 ms (about 12 frames): long enough for a thumb to roll from B onto A
    // or slip out of the d-pad and back, short enough that a button let go on
    // purpose doesn't feel stuck (about a human reaction time).
    {.key = PICCOLO_TOUCH_PAD_SLIDE_GRACE, .type = SettingType::integer, .default_value = "200", .overridable = true, .min = 0, .max = 1000,
     .step = 25, .label = text_id(Str::setting_touch_pad_slide_grace), .help = text_id(Str::setting_touch_pad_slide_grace_help),
     .integer_format = "%d MS"},
    {.key = PICCOLO_INPUT_PORTS, .type = SettingType::integer, .default_value = "4", .overridable = true, .min = 1, .max = 8,
     .label = text_id(Str::setting_input_ports), .help = text_id(Str::setting_input_ports_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[0], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[1], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[2], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[3], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[4], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[5], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[6], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_INPUT_PORT_DEVICES[7], .type = SettingType::integer, .default_value = "1", .overridable = true,
     .min = 0, .max = 0x7fffffff, .label = text_id(Str::setting_input_port_device), .help = text_id(Str::setting_input_port_device_help)},
    {.key = PICCOLO_GAME_MODE, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_game_mode), .help = text_id(Str::setting_game_mode_help)},
    {.key = PICCOLO_STATISTICS, .type = SettingType::enumeration, .default_value = "off", .values = STATISTICS_VALUES,
     .value_count = STATISTICS_COUNT, .label = text_id(Str::setting_statistics), .help = text_id(Str::setting_statistics_help)},
    {.key = PICCOLO_STATISTICS_POSITION, .type = SettingType::enumeration, .default_value = "top_right",
     .values = STATISTICS_POSITION_VALUES, .value_count = STATISTICS_POSITION_COUNT,
     .label = text_id(Str::setting_statistics_position), .help = text_id(Str::setting_statistics_position_help)},
    {.key = PICCOLO_STATISTICS_WIDE_X, .type = SettingType::integer, .default_value = "1000", .min = 0, .max = 1000},
    {.key = PICCOLO_STATISTICS_WIDE_Y, .type = SettingType::integer, .default_value = "0", .min = 0, .max = 1000},
    {.key = PICCOLO_STATISTICS_UPRIGHT_X, .type = SettingType::integer, .default_value = "1000", .min = 0, .max = 1000},
    {.key = PICCOLO_STATISTICS_UPRIGHT_Y, .type = SettingType::integer, .default_value = "0", .min = 0, .max = 1000},
    {.key = PICCOLO_SCREENSHOT_MODE, .type = SettingType::enumeration, .default_value = "gpu",
     .values = SCREENSHOT_MODE_VALUES, .value_count = SCREENSHOT_MODE_COUNT, .label = text_id(Str::setting_screenshot_mode),
     .help = text_id(Str::setting_screenshot_mode_help)},
    // LOGGING (GENERAL > LOGGING), global only.
    {.key = PICCOLO_LOG_LEVEL, .type = SettingType::enumeration, .default_value = "info", .values = LOG_LEVEL_VALUES,
     .value_count = LOG_LEVEL_COUNT, .label = text_id(Str::setting_log_level), .help = text_id(Str::setting_log_level_help)},
    {.key = PICCOLO_CORE_LOG_LEVEL, .type = SettingType::enumeration, .default_value = "warnings",
     .values = CORE_LOG_LEVEL_VALUES, .value_count = CORE_LOG_LEVEL_COUNT, .label = text_id(Str::setting_core_log_level),
     .help = text_id(Str::setting_core_log_level_help)},
    {.key = PICCOLO_LOG_TO_FILE, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_log_to_file), .help = text_id(Str::setting_log_to_file_help)},
    // Rewind (GENERAL > REWIND).
    {.key = PICCOLO_REWIND, .type = SettingType::enumeration, .default_value = "auto", .overridable = true,
     .values = REWIND_VALUES, .value_count = REWIND_COUNT, .label = text_id(Str::setting_rewind),
     .help = text_id(Str::setting_rewind_help)},
    {.key = PICCOLO_REWIND_LENGTH, .type = SettingType::integer, .default_value = "5", .min = 1, .max = 30, .step = 1,
     .label = text_id(Str::setting_rewind_length), .help = text_id(Str::setting_rewind_length_help), .integer_format = "%d MIN"},
    {.key = PICCOLO_REWIND_SNAPSHOT_FREQUENCY, .type = SettingType::integer, .default_value = "10", .min = 1, .max = 60,
     .step = 1, .label = text_id(Str::setting_rewind_snapshot_frequency),
     .help = text_id(Str::setting_rewind_snapshot_frequency_help), .integer_format = "%d S"},
    {.key = PICCOLO_REWIND_MEMORY, .type = SettingType::enumeration, .default_value = "auto",
     .values = REWIND_MEMORY_VALUES, .value_count = REWIND_MEMORY_COUNT, .label = text_id(Str::setting_rewind_memory),
     .help = text_id(Str::setting_rewind_memory_help)},
    {.key = PICCOLO_REWIND_KNOWN, .type = SettingType::enumeration, .default_value = "auto", .overridable = true,
     .values = REWIND_KNOWN_VALUES, .value_count = REWIND_KNOWN_COUNT, .label = text_id(Str::setting_rewind)},
    // Network (SETTINGS > NETWORK); 25601 = NET_DEFAULT_PORT (discovery: NET_DISCOVERY_PORT, not a setting).
    {.key = PICCOLO_NET_ENABLED, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_net_enabled), .help = text_id(Str::setting_net_enabled_help)},
    {.key = PICCOLO_NET_PORT, .type = SettingType::integer, .default_value = "25601", .min = 1024, .max = 65535,
     .label = text_id(Str::setting_net_port), .help = text_id(Str::setting_net_port_help)},
    {.key = PICCOLO_NET_NAME, .type = SettingType::text, .default_value = g_default_net_name,
     .max = static_cast<int32_t>(NET_DEVICE_NAME_TYPED_MAX),   // typed names' limit, as piccoletto's
     .label = text_id(Str::setting_net_name), .help = text_id(Str::setting_net_name_help)},
    // Off by default: on, piccolo tells the beacon server it's here (Andrés
    // decides the default). beacon.get-piccolo.app = NET_BEACON_DEFAULT_SERVER.
    // (The browser: always on, the beacon is its only way; the row shows it checked and greyed.)
    {.key = PICCOLO_NET_INTERNET, .type = SettingType::boolean, .default_value = PICCOLO_BROWSER ? "true" : "false",
     .label = text_id(Str::setting_net_internet), .help = text_id(Str::setting_net_internet_help)},
    {.key = PICCOLO_NET_BEACON, .type = SettingType::text, .default_value = "beacon.get-piccolo.app",
     .label = text_id(Str::setting_net_beacon), .help = text_id(Str::setting_net_beacon_help)},
    // On by default (Andrés, 2026-11-25): otherwise people have to make the
    // folder layout on the other side before copying.
    {.key = PICCOLO_SHARE_MIRROR_FOLDERS, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_share_mirror_folders), .help = text_id(Str::setting_share_mirror_folders_help)},
    {.key = PICCOLO_PATH_CORES, .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_cores),
     .help = text_id(Str::setting_path_cores_help)},
    {.key = PICCOLO_PATH_SYSTEM, .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_system),
     .help = text_id(Str::setting_path_system_help)},
    {.key = PICCOLO_PATH_SAVES, .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_saves),
     .help = text_id(Str::setting_path_saves_help)},
    {.key = PICCOLO_PATH_STATES, .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_states),
     .help = text_id(Str::setting_path_states_help)},
    {.key = PICCOLO_PATH_SCREENSHOTS, .type = SettingType::path, .default_value = "",
     .label = text_id(Str::setting_path_screenshots), .help = text_id(Str::setting_path_screenshots_help)},
    {.key = PICCOLO_CORE_SERVER, .type = SettingType::text, .default_value = "https://cores.get-piccolo.app",
     .label = text_id(Str::setting_core_server), .help = text_id(Str::setting_core_server_help)},
    {.key = PICCOLO_CORE_SERVER_INSECURE, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_core_server_insecure), .help = text_id(Str::setting_core_server_insecure_help)},
    {.key = PICCOLO_CORES_SHOW_NON_FREE, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::cores_show_non_free), .help = text_id(Str::cores_show_non_free_help)},
    {.key = PICCOLO_CORES_SHOW_LEGACY, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::cores_show_legacy_setting), .help = text_id(Str::cores_show_legacy_help)},
    {.key = PICCOLO_CORES_SHOW_EXPERIMENTAL, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::cores_show_experimental_setting), .help = text_id(Str::cores_show_experimental_help)},
    {.key = PICCOLO_EXPERIMENTAL_FEATURES, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::experimental_features_setting), .help = text_id(Str::experimental_features_help)},
    {.key = PICCOLO_PATH_GAMES[0], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[1], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[2], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[3], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[4], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[5], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[6], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},
    {.key = PICCOLO_PATH_GAMES[7], .type = SettingType::path, .default_value = "", .label = text_id(Str::setting_path_games),
     .help = text_id(Str::setting_path_games_help)},

    // Video: Picture (overridable per core / game)
    {.key = PICCOLO_VIDEO_ASPECT, .type = SettingType::enumeration, .default_value = "core", .overridable = true,
     .values = ASPECT_VALUES, .value_count = ASPECT_COUNT, .label = text_id(Str::setting_aspect),
     .help = text_id(Str::setting_aspect_help)},
    // FULL with SHARP BILINEAR (the filter below): the picture fills the screen
    // and stays crisp, by default on every platform (Andrés, 2026-11-25).
    {.key = PICCOLO_VIDEO_SCALING, .type = SettingType::enumeration, .default_value = "full", .overridable = true,
     .values = SCALING_VALUES, .value_count = SCALING_COUNT, .label = text_id(Str::setting_scaling),
     .help = text_id(Str::setting_scaling_help)},
    {.key = PICCOLO_VIDEO_MAX_OFFSCREEN, .type = SettingType::real, .default_value = "5", .overridable = true,
     .min_real = 0.0, .max_real = 50.0, .step_real = 0.5, .label = text_id(Str::setting_max_offscreen),
     .help = text_id(Str::setting_max_offscreen_help)},
    {.key = PICCOLO_SCREEN_LAYOUT, .type = SettingType::enumeration, .default_value = "auto", .overridable = true,
     .values = SCREEN_LAYOUT_VALUES, .value_count = SCREEN_LAYOUT_COUNT, .label = text_id(Str::setting_screen_layout),
     .help = text_id(Str::setting_screen_layout_help)},
    {.key = PICCOLO_SCREEN_GAP, .type = SettingType::enumeration, .default_value = "none", .overridable = true,
     .values = SCREEN_GAP_VALUES, .value_count = SCREEN_GAP_COUNT, .label = text_id(Str::setting_screen_gap),
     .help = text_id(Str::setting_screen_gap_help)},
    // SHARP BILINEAR by default (with FULL, above), on every platform.
    {.key = PICCOLO_VIDEO_FILTER, .type = SettingType::enumeration, .default_value = "sharp_bilinear", .overridable = true,
     .values = FILTER_VALUES, .value_count = FILTER_COUNT, .label = text_id(Str::setting_filter),
     .help = text_id(Str::setting_filter_help)},
    {.key = PICCOLO_VIDEO_SHADER_PRESET, .type = SettingType::path, .default_value = "", .overridable = true,
     .label = text_id(Str::setting_shader_preset), .help = text_id(Str::setting_shader_preset_help)},

    // Image: pass 0's picture controls (overridable per core / game)
    {.key = PICCOLO_IMAGE_COLOR, .type = SettingType::boolean, .default_value = "true", .overridable = true,
     .label = text_id(Str::setting_image_color), .help = text_id(Str::setting_image_color_help)},
    {.key = PICCOLO_IMAGE_COLOR_PROFILE, .type = SettingType::enumeration, .default_value = "none", .overridable = true,
     .values = COLOR_PROFILE_VALUES, .value_count = COLOR_PROFILE_COUNT, .label = text_id(Str::setting_image_color_profile),
     .help = text_id(Str::setting_image_color_profile_help)},
    {.key = PICCOLO_IMAGE_PROFILE_STRENGTH, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.0, .max_real = 1.0, .step_real = 0.05, .label = text_id(Str::setting_image_profile_strength),
     .help = text_id(Str::setting_image_profile_strength_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_BRIGHTNESS, .type = SettingType::real, .default_value = "0", .overridable = true,
     .min_real = -1.0, .max_real = 1.0, .step_real = 0.01, .label = text_id(Str::setting_image_brightness),
     .help = text_id(Str::setting_image_brightness_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_CONTRAST, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.0, .max_real = 2.0, .step_real = 0.01, .label = text_id(Str::setting_image_contrast),
     .help = text_id(Str::setting_image_contrast_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_SATURATION, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.0, .max_real = 2.0, .step_real = 0.01, .label = text_id(Str::setting_image_saturation),
     .help = text_id(Str::setting_image_saturation_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_HUE, .type = SettingType::real, .default_value = "0", .overridable = true,
     .min_real = -180.0, .max_real = 180.0, .step_real = 1.0, .label = text_id(Str::setting_image_hue),
     .help = text_id(Str::setting_image_hue_help), .real_format = "%.0f"},
    {.key = PICCOLO_IMAGE_GAMMA, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.5, .max_real = 2.0, .step_real = 0.01, .label = text_id(Str::setting_image_gamma),
     .help = text_id(Str::setting_image_gamma_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_BLACK_LEVEL, .type = SettingType::real, .default_value = "0", .overridable = true,
     .min_real = -0.5, .max_real = 0.5, .step_real = 0.01, .label = text_id(Str::setting_image_black_level),
     .help = text_id(Str::setting_image_black_level_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_TEMPERATURE, .type = SettingType::real, .default_value = "0", .overridable = true,
     .min_real = -1.0, .max_real = 1.0, .step_real = 0.01, .label = text_id(Str::setting_image_temperature),
     .help = text_id(Str::setting_image_temperature_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_GAIN_RED, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.0, .max_real = 2.0, .step_real = 0.01, .label = text_id(Str::setting_image_gain_red),
     .help = text_id(Str::setting_image_gain_red_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_GAIN_GREEN, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.0, .max_real = 2.0, .step_real = 0.01, .label = text_id(Str::setting_image_gain_green),
     .help = text_id(Str::setting_image_gain_green_help), .real_format = "%.2f"},
    {.key = PICCOLO_IMAGE_GAIN_BLUE, .type = SettingType::real, .default_value = "1", .overridable = true,
     .min_real = 0.0, .max_real = 2.0, .step_real = 0.01, .label = text_id(Str::setting_image_gain_blue),
     .help = text_id(Str::setting_image_gain_blue_help), .real_format = "%.2f"},

    {.key = PICCOLO_VIDEO_POSITION, .type = SettingType::enumeration, .default_value = "center", .overridable = true,
     .values = POSITION_VALUES, .value_count = POSITION_COUNT, .label = text_id(Str::setting_position),
     .help = text_id(Str::setting_position_help)},
    {.key = PICCOLO_VIDEO_GEOMETRY, .type = SettingType::boolean, .default_value = "true", .overridable = true,
     .label = text_id(Str::setting_geometry), .help = text_id(Str::setting_geometry_help)},
    {.key = PICCOLO_VIDEO_CROP_TOP, .type = SettingType::integer, .default_value = "0", .overridable = true,
     .min = 0, .max = CROP_MAX, .label = text_id(Str::setting_crop_top), .help = text_id(Str::setting_crop_top_help)},
    {.key = PICCOLO_VIDEO_CROP_BOTTOM, .type = SettingType::integer, .default_value = "0", .overridable = true,
     .min = 0, .max = CROP_MAX, .label = text_id(Str::setting_crop_bottom), .help = text_id(Str::setting_crop_bottom_help)},
    {.key = PICCOLO_VIDEO_CROP_LEFT, .type = SettingType::integer, .default_value = "0", .overridable = true,
     .min = 0, .max = CROP_MAX, .label = text_id(Str::setting_crop_left), .help = text_id(Str::setting_crop_left_help)},
    {.key = PICCOLO_VIDEO_CROP_RIGHT, .type = SettingType::integer, .default_value = "0", .overridable = true,
     .min = 0, .max = CROP_MAX, .label = text_id(Str::setting_crop_right), .help = text_id(Str::setting_crop_right_help)},

    // Video: Sync
    {.key = PICCOLO_VIDEO_TIMING, .type = SettingType::enumeration, .default_value = "vsync", .overridable = true,
     .values = TIMING_VALUES, .value_count = TIMING_COUNT, .label = text_id(Str::setting_timing),
     .help = text_id(Str::setting_timing_help)},

    // (The browser: off. Extra core frames in one loop make a struggling phone worse.)
    {.key = PICCOLO_VIDEO_CATCH_UP, .type = SettingType::boolean, .default_value = PICCOLO_BROWSER ? "false" : "true",
     .overridable = true,
     .label = text_id(Str::setting_catch_up), .help = text_id(Str::setting_catch_up_help)},

    // Video: Sync, low latency (overridable: a heavy core may not afford it)
    {.key = PICCOLO_LATENCY_FRAMES_IN_FLIGHT, .type = SettingType::enumeration, .default_value = "2",
     .overridable = true, .values = FRAMES_IN_FLIGHT_VALUES, .value_count = FRAMES_IN_FLIGHT_COUNT,
     .label = text_id(Str::setting_frames_in_flight),
     .help = text_id(Str::setting_frames_in_flight_help)},
    // On by default (Andrés, 2026-11-14): AUTO FRAME DELAY, also on, needs it.
    {.key = PICCOLO_LATENCY_WAIT_FOR_PRESENT, .type = SettingType::boolean, .default_value = "true",
     .overridable = true, .label = text_id(Str::setting_wait_for_present),
     .help = text_id(Str::setting_wait_for_present_help)},
    {.key = PICCOLO_LATENCY_FRAME_DELAY, .type = SettingType::integer, .default_value = "0", .overridable = true,
     .min = 0, .max = 12, .label = text_id(Str::setting_frame_delay),
     .help = text_id(Str::setting_frame_delay_help)},
    // (The browser: off. Frame delay never waits there; AUTO would only measure.)
    {.key = PICCOLO_LATENCY_FRAME_DELAY_AUTO, .type = SettingType::boolean, .default_value = PICCOLO_BROWSER ? "false" : "true",
     .overridable = true, .label = text_id(Str::setting_frame_delay_auto),
     .help = text_id(Str::setting_frame_delay_auto_help)},
    {.key = PICCOLO_LATENCY_FRAME_DELAY_MARGIN, .type = SettingType::integer, .default_value = "2", .overridable = true,
     .min = 0, .max = 6, .label = text_id(Str::setting_frame_delay_margin),
     .help = text_id(Str::setting_frame_delay_margin_help)},
    {.key = PICCOLO_LATENCY_RUN_AHEAD, .type = SettingType::integer, .default_value = "0", .overridable = true,
     .min = 0, .max = 4, .label = text_id(Str::setting_run_ahead), .help = text_id(Str::setting_run_ahead_help)},

    // Video: Display (global-only)
    {.key = PICCOLO_DISPLAY_FULLSCREEN, .type = SettingType::boolean, .default_value = "false", .label = text_id(Str::setting_fullscreen),
     .help = text_id(Str::setting_fullscreen_help)},
    {.key = PICCOLO_DISPLAY_FULLSCREEN_TYPE, .type = SettingType::enumeration, .default_value = FULLSCREEN_TYPE_DEFAULT,
     .values = FULLSCREEN_TYPE_VALUES, .value_count = FULLSCREEN_TYPE_COUNT, .label = text_id(Str::setting_fullscreen_type),
     .help = text_id(FULLSCREEN_TYPE_HELP)},
    {.key = PICCOLO_WINDOW_MODE, .type = SettingType::enumeration, .default_value = "fixed",
     .values = WINDOW_MODE_VALUES, .value_count = WINDOW_MODE_COUNT, .label = text_id(Str::setting_window_mode),
     .help = text_id(Str::setting_window_mode_help)},
    {.key = PICCOLO_WINDOW_ASPECT, .type = SettingType::enumeration, .default_value = "16:9",
     .values = WINDOW_ASPECT_VALUES, .value_count = WINDOW_ASPECT_COUNT, .label = text_id(Str::setting_window_aspect),
     .help = text_id(Str::setting_window_aspect_help)},
    {.key = PICCOLO_WINDOW_HEIGHT, .type = SettingType::enumeration, .default_value = "1080",
     .values = WINDOW_HEIGHT_VALUES, .value_count = WINDOW_HEIGHT_COUNT, .label = text_id(Str::setting_window_height),
     .help = text_id(Str::setting_window_height_help)},
    {.key = PICCOLO_WINDOW_SCALE, .type = SettingType::integer, .default_value = "3", .min = 1, .max = 10,
     .label = text_id(Str::setting_window_scale), .help = text_id(Str::setting_window_scale_help)},
    {.key = PICCOLO_WINDOW_REMEMBER, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_window_remember),
     .help = text_id(Str::setting_window_remember_help)},

    // Interface (global-only): MENU TITLE BOXES and the palette; defaults =
    // the BLUE theme (retro_ui_palette.cpp). The THEME presets set them all.
    {.key = PICCOLO_UI_THEME, .type = SettingType::text, .default_value = "blue"},
    {.key = PICCOLO_INTERFACE_SIZE, .type = SettingType::enumeration, .default_value = "auto",
     .values = UI_SIZE_VALUES, .value_count = UI_SIZE_COUNT, .label = text_id(Str::setting_ui_size),
     .help = text_id(Str::setting_ui_size_help)},
    {.key = PICCOLO_HUD_SIZE, .type = SettingType::enumeration, .default_value = g_default_hud_size,
     .values = HUD_SIZE_VALUES, .value_count = HUD_SIZE_COUNT, .label = text_id(Str::setting_hud_size),
     .help = text_id(Str::setting_hud_size_help)},
    {.key = PICCOLO_HELP_TEXT_SIZE, .type = SettingType::enumeration, .default_value = "small",
     .values = HELP_TEXT_SIZE_VALUES, .value_count = HELP_TEXT_SIZE_COUNT, .label = text_id(Str::setting_help_size),
     .help = text_id(Str::setting_help_size_help)},
    {.key = PICCOLO_UI_MENU_BOXES, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_ui_menu_boxes), .help = text_id(Str::setting_ui_menu_boxes_help)},
    {.key = PICCOLO_UI_BACKGROUND_TRANSPARENCY, .type = SettingType::integer, .default_value = "40", .min = 0, .max = 100,
     .step = 10, .label = text_id(Str::setting_ui_background_transparency),
     .help = text_id(Str::setting_ui_background_transparency_help)},
    {.key = PICCOLO_UI_PAD_FILL, .type = SettingType::integer, .default_value = "20", .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_ui_pad_fill), .help = text_id(Str::setting_ui_pad_fill_help)},
    {.key = PICCOLO_UI_PAD_BORDER, .type = SettingType::integer, .default_value = "50", .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_ui_pad_border), .help = text_id(Str::setting_ui_pad_border_help)},
    {.key = PICCOLO_UI_PAD_LABELS, .type = SettingType::integer, .default_value = "70", .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_ui_pad_labels), .help = text_id(Str::setting_ui_pad_labels_help)},
    {.key = PICCOLO_UI_PAD_BACKGROUND, .type = SettingType::integer, .default_value = "100", .min = 0, .max = 100, .step = 5,
     .label = text_id(Str::setting_ui_pad_background), .help = text_id(Str::setting_ui_pad_background_help)},
    {.key = PICCOLO_UI_SHADOWS, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_ui_shadows), .help = text_id(Str::setting_ui_shadows_help)},
    {.key = PICCOLO_UI_HD_FONT, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_ui_hd_font), .help = text_id(Str::setting_ui_hd_font_help)},
    {.key = PICCOLO_UI_CORNER_RADIUS, .type = SettingType::integer, .default_value = "0", .min = 0, .max = 8, .step = 1,
     .label = text_id(Str::setting_ui_corner_radius), .help = text_id(Str::setting_ui_corner_radius_help)},
    {.key = PICCOLO_BUTTON_GUIDE, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_button_guide), .help = text_id(Str::setting_button_guide_help)},
    {.key = PICCOLO_SCREEN_EFFECTS, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_screen_effects), .help = text_id(Str::setting_screen_effects_help)},
    {.key = PICCOLO_SCREEN_EFFECT_REWIND, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_screen_effect_rewind), .help = text_id(Str::setting_screen_effect_rewind_help)},
    {.key = PICCOLO_SCREEN_EFFECT_FAST_FORWARD, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_screen_effect_fast_forward),
     .help = text_id(Str::setting_screen_effect_fast_forward_help)},
    {.key = PICCOLO_SCREEN_EFFECT_SCREENSHOT, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_screen_effect_screenshot),
     .help = text_id(Str::setting_screen_effect_screenshot_help)},
    {.key = PICCOLO_UI_COLOR_BACKGROUND, .type = SettingType::color, .default_value = "#34507C",
     .label = text_id(Str::setting_ui_color_background), .help = text_id(Str::setting_ui_color_background_help)},
    {.key = PICCOLO_UI_COLOR_BAR, .type = SettingType::color, .default_value = "#34507C",
     .label = text_id(Str::setting_ui_color_bar), .help = text_id(Str::setting_ui_color_bar_help)},
    {.key = PICCOLO_UI_COLOR_BAR_CENTER, .type = SettingType::color, .default_value = "#34507C",
     .label = text_id(Str::setting_ui_color_bar_center), .help = text_id(Str::setting_ui_color_bar_center_help)},
    {.key = PICCOLO_UI_COLOR_BAR_LIGHT, .type = SettingType::color, .default_value = "#5878A8",
     .label = text_id(Str::setting_ui_color_bar_light), .help = text_id(Str::setting_ui_color_bar_light_help)},
    {.key = PICCOLO_UI_COLOR_BAR_DARK, .type = SettingType::color, .default_value = "#1A2840",
     .label = text_id(Str::setting_ui_color_bar_dark), .help = text_id(Str::setting_ui_color_bar_dark_help)},
    {.key = PICCOLO_UI_COLOR_MENU_BOX, .type = SettingType::color, .default_value = "#34507C",
     .label = text_id(Str::setting_ui_color_menu_box), .help = text_id(Str::setting_ui_color_menu_box_help)},
    {.key = PICCOLO_UI_COLOR_MENU_BOX_LIGHT, .type = SettingType::color, .default_value = "#5878A8",
     .label = text_id(Str::setting_ui_color_menu_box_light), .help = text_id(Str::setting_ui_color_menu_box_light_help)},
    {.key = PICCOLO_UI_COLOR_MENU_BOX_DARK, .type = SettingType::color, .default_value = "#5878A8",
     .label = text_id(Str::setting_ui_color_menu_box_dark), .help = text_id(Str::setting_ui_color_menu_box_dark_help)},
    {.key = PICCOLO_UI_COLOR_MENU, .type = SettingType::color, .default_value = "#2A4068",
     .label = text_id(Str::setting_ui_color_menu), .help = text_id(Str::setting_ui_color_menu_help)},
    {.key = PICCOLO_UI_COLOR_WINDOW, .type = SettingType::color, .default_value = "#2A4068",
     .label = text_id(Str::setting_ui_color_window), .help = text_id(Str::setting_ui_color_window_help)},
    {.key = PICCOLO_UI_COLOR_WINDOW_LIGHT, .type = SettingType::color, .default_value = "#5878A8",
     .label = text_id(Str::setting_ui_color_window_light), .help = text_id(Str::setting_ui_color_window_light_help)},
    {.key = PICCOLO_UI_COLOR_WINDOW_DARK, .type = SettingType::color, .default_value = "#101828",
     .label = text_id(Str::setting_ui_color_window_dark), .help = text_id(Str::setting_ui_color_window_dark_help)},
    {.key = PICCOLO_UI_COLOR_FIELD, .type = SettingType::color, .default_value = "#1E2E4C",
     .label = text_id(Str::setting_ui_color_field), .help = text_id(Str::setting_ui_color_field_help)},
    {.key = PICCOLO_UI_COLOR_FIELD_HOVER, .type = SettingType::color, .default_value = "#26385C",
     .label = text_id(Str::setting_ui_color_field_hover), .help = text_id(Str::setting_ui_color_field_hover_help)},
    {.key = PICCOLO_UI_COLOR_HIGHLIGHT, .type = SettingType::color, .default_value = "#7090C8",
     .label = text_id(Str::setting_ui_color_highlight), .help = text_id(Str::setting_ui_color_highlight_help)},
    {.key = PICCOLO_UI_COLOR_TEXT, .type = SettingType::color, .default_value = "#E0E6F0",
     .label = text_id(Str::setting_ui_color_text), .help = text_id(Str::setting_ui_color_text_help)},
    {.key = PICCOLO_UI_COLOR_TEXT_HIGHLIGHT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_text_highlight), .help = text_id(Str::setting_ui_color_text_highlight_help)},
    {.key = PICCOLO_UI_COLOR_TEXT_DISABLED, .type = SettingType::color, .default_value = "#8090B0",
     .label = text_id(Str::setting_ui_color_text_disabled), .help = text_id(Str::setting_ui_color_text_disabled_help)},
    {.key = PICCOLO_UI_COLOR_TEXT_SHADOW, .type = SettingType::color, .default_value = "#101828",
     .label = text_id(Str::setting_ui_color_text_shadow), .help = text_id(Str::setting_ui_color_text_shadow_help)},

    {.key = PICCOLO_UI_COLOR_TITLE, .type = SettingType::color, .default_value = "#34507C",
     .label = text_id(Str::setting_ui_color_title), .help = text_id(Str::setting_ui_color_title_help)},
    {.key = PICCOLO_UI_COLOR_TITLE_BOTTOM, .type = SettingType::color, .default_value = "#34507C",
     .label = text_id(Str::setting_ui_color_title_bottom), .help = text_id(Str::setting_ui_color_title_bottom_help)},
    {.key = PICCOLO_UI_COLOR_CHECK, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_check), .help = text_id(Str::setting_ui_color_check_help)},
    {.key = PICCOLO_UI_COLOR_SECTION, .type = SettingType::color, .default_value = "#E0E6F0",
     .label = text_id(Str::setting_ui_color_section), .help = text_id(Str::setting_ui_color_section_help)},
    {.key = PICCOLO_UI_THEME_CURSOR, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_ui_theme_cursor), .help = text_id(Str::setting_ui_theme_cursor_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_button), .help = text_id(Str::setting_ui_color_button_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON_BOTTOM, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_button_bottom), .help = text_id(Str::setting_ui_color_button_bottom_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON_LIGHT, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_button_light), .help = text_id(Str::setting_ui_color_button_light_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON_DARK, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_button_dark), .help = text_id(Str::setting_ui_color_button_dark_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON_TEXT, .type = SettingType::color, .default_value = "#E0E6F0",
     .label = text_id(Str::setting_ui_color_button_text), .help = text_id(Str::setting_ui_color_button_text_help)},
    {.key = PICCOLO_UI_COLOR_FIELD_TEXT, .type = SettingType::color, .default_value = "#E0E6F0",
     .label = text_id(Str::setting_ui_color_field_text), .help = text_id(Str::setting_ui_color_field_text_help)},
    {.key = PICCOLO_UI_COLOR_CURSOR, .type = SettingType::color, .default_value = "#8CB4F0",
     .label = text_id(Str::setting_ui_color_cursor), .help = text_id(Str::setting_ui_color_cursor_help)},
    {.key = PICCOLO_UI_COLOR_CURSOR_EDGE, .type = SettingType::color, .default_value = "#8CB4F0",
     .label = text_id(Str::setting_ui_color_cursor_edge), .help = text_id(Str::setting_ui_color_cursor_edge_help)},
    {.key = PICCOLO_UI_COLOR_PAD_BACKGROUND, .type = SettingType::color, .default_value = "#000000",
     .label = text_id(Str::setting_ui_color_pad_background), .help = text_id(Str::setting_ui_color_pad_background_help)},
    {.key = PICCOLO_UI_COLOR_PAD_DPAD, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_dpad), .help = text_id(Str::setting_ui_color_pad_dpad_help)},
    {.key = PICCOLO_UI_COLOR_PAD_DPAD_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_dpad_held), .help = text_id(Str::setting_ui_color_pad_dpad_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_DPAD_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_dpad_text), .help = text_id(Str::setting_ui_color_pad_dpad_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_A, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_a), .help = text_id(Str::setting_ui_color_pad_a_help)},
    {.key = PICCOLO_UI_COLOR_PAD_A_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_a_held), .help = text_id(Str::setting_ui_color_pad_a_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_A_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_a_text), .help = text_id(Str::setting_ui_color_pad_a_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_B, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_b), .help = text_id(Str::setting_ui_color_pad_b_help)},
    {.key = PICCOLO_UI_COLOR_PAD_B_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_b_held), .help = text_id(Str::setting_ui_color_pad_b_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_B_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_b_text), .help = text_id(Str::setting_ui_color_pad_b_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_X, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_x), .help = text_id(Str::setting_ui_color_pad_x_help)},
    {.key = PICCOLO_UI_COLOR_PAD_X_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_x_held), .help = text_id(Str::setting_ui_color_pad_x_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_X_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_x_text), .help = text_id(Str::setting_ui_color_pad_x_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_Y, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_y), .help = text_id(Str::setting_ui_color_pad_y_help)},
    {.key = PICCOLO_UI_COLOR_PAD_Y_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_y_held), .help = text_id(Str::setting_ui_color_pad_y_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_Y_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_y_text), .help = text_id(Str::setting_ui_color_pad_y_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_SHOULDER, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_shoulder), .help = text_id(Str::setting_ui_color_pad_shoulder_help)},
    {.key = PICCOLO_UI_COLOR_PAD_SHOULDER_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_shoulder_held), .help = text_id(Str::setting_ui_color_pad_shoulder_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_SHOULDER_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_shoulder_text), .help = text_id(Str::setting_ui_color_pad_shoulder_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_STICK, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_stick), .help = text_id(Str::setting_ui_color_pad_stick_help)},
    {.key = PICCOLO_UI_COLOR_PAD_STICK_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_stick_held), .help = text_id(Str::setting_ui_color_pad_stick_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_STICK_NUB, .type = SettingType::color, .default_value = "#8CB4F0",
     .label = text_id(Str::setting_ui_color_pad_stick_nub), .help = text_id(Str::setting_ui_color_pad_stick_nub_help)},
    {.key = PICCOLO_UI_COLOR_PAD_CENTER, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_pad_center), .help = text_id(Str::setting_ui_color_pad_center_help)},
    {.key = PICCOLO_UI_COLOR_PAD_CENTER_HELD, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_pad_center_held), .help = text_id(Str::setting_ui_color_pad_center_held_help)},
    {.key = PICCOLO_UI_COLOR_PAD_CENTER_TEXT, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_pad_center_text), .help = text_id(Str::setting_ui_color_pad_center_text_help)},
    {.key = PICCOLO_UI_COLOR_PAD_BORDER, .type = SettingType::color, .default_value = "#8CB4F0",
     .label = text_id(Str::setting_ui_color_pad_border), .help = text_id(Str::setting_ui_color_pad_border_help)},
    {.key = PICCOLO_UI_COLOR_LIT, .type = SettingType::color, .default_value = "#FFDC50",
     .label = text_id(Str::setting_ui_color_lit), .help = text_id(Str::setting_ui_color_lit_help)},
    {.key = PICCOLO_UI_COLOR_LIT_DONE, .type = SettingType::color, .default_value = "#8CB4F0",
     .label = text_id(Str::setting_ui_color_lit_done), .help = text_id(Str::setting_ui_color_lit_done_help)},
    {.key = PICCOLO_UI_COLOR_EDGE, .type = SettingType::color, .default_value = "#FFFFFF",
     .label = text_id(Str::setting_ui_color_edge), .help = text_id(Str::setting_ui_color_edge_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON_IDLE, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_button_idle), .help = text_id(Str::setting_ui_color_button_idle_help)},
    {.key = PICCOLO_UI_COLOR_BUTTON_IDLE_TEXT, .type = SettingType::color, .default_value = "#E0E6F0",
     .label = text_id(Str::setting_ui_color_button_idle_text), .help = text_id(Str::setting_ui_color_button_idle_text_help)},
    {.key = PICCOLO_UI_COLOR_FACE_A, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_face_a), .help = text_id(Str::setting_ui_color_face_a_help)},
    {.key = PICCOLO_UI_COLOR_FACE_B, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_face_b), .help = text_id(Str::setting_ui_color_face_b_help)},
    {.key = PICCOLO_UI_COLOR_FACE_X, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_face_x), .help = text_id(Str::setting_ui_color_face_x_help)},
    {.key = PICCOLO_UI_COLOR_FACE_Y, .type = SettingType::color, .default_value = "#4A6898",
     .label = text_id(Str::setting_ui_color_face_y), .help = text_id(Str::setting_ui_color_face_y_help)},
    {.key = PICCOLO_UI_COLOR_CONTROL, .type = SettingType::color, .default_value = "#8CB4F0",
     .label = text_id(Str::setting_ui_color_control), .help = text_id(Str::setting_ui_color_control_help)},
    {.key = PICCOLO_UI_COLOR_OVERRIDE_CORE, .type = SettingType::color, .default_value = "#6C9EE8",
     .label = text_id(Str::setting_ui_color_override_core), .help = text_id(Str::setting_ui_color_override_core_help)},
    {.key = PICCOLO_UI_COLOR_OVERRIDE_FOLDER, .type = SettingType::color, .default_value = "#A6C9F8",
     .label = text_id(Str::setting_ui_color_override_folder), .help = text_id(Str::setting_ui_color_override_folder_help)},
    {.key = PICCOLO_UI_COLOR_OVERRIDE_GAME, .type = SettingType::color, .default_value = "#E6F0FF",
     .label = text_id(Str::setting_ui_color_override_game), .help = text_id(Str::setting_ui_color_override_game_help)},

    // Sound. Volume and latency overridable per core / game (plan-milestones,
    // milestone 2); the device and the advanced ones are global.
    {.key = PICCOLO_AUDIO_DEVICE, .type = SettingType::text, .default_value = "",
     .label = text_id(Str::setting_audio_device), .help = text_id(Str::setting_audio_device_help)},
    {.key = PICCOLO_AUDIO_VOLUME, .type = SettingType::integer, .default_value = "100",
     .min = 0, .max = 100, .step = 5, .label = text_id(Str::setting_volume), .help = text_id(Str::setting_volume_help)},
    {.key = PICCOLO_AUDIO_MUTE, .type = SettingType::boolean, .default_value = "false",
     .label = text_id(Str::setting_mute), .help = text_id(Str::setting_mute_help)},
    {.key = PICCOLO_AUDIO_LATENCY, .type = SettingType::enumeration, .default_value = "auto",
     .values = LATENCY_VALUES, .value_count = LATENCY_COUNT, .label = text_id(Str::setting_audio_latency),
     .help = text_id(Str::setting_audio_latency_help)},
    {.key = PICCOLO_AUDIO_RATE_CONTROL, .type = SettingType::boolean, .default_value = "true",
     .label = text_id(Str::setting_rate_control), .help = text_id(Str::setting_rate_control_help)},
    {.key = PICCOLO_AUDIO_MAX_DEVIATION, .type = SettingType::real, .default_value = "0.5", .min_real = 0.1,
     .max_real = 1.0, .step_real = 0.1, .label = text_id(Str::setting_max_deviation),
     .help = text_id(Str::setting_max_deviation_help)},
    // (The browser: FASTEST. The resampler runs on the page's one thread.)
    {.key = PICCOLO_AUDIO_QUALITY, .type = SettingType::enumeration, .default_value = PICCOLO_BROWSER ? "fastest" : "medium",
     .values = QUALITY_VALUES, .value_count = QUALITY_COUNT, .label = text_id(Str::setting_resampler_quality),
     .help = text_id(Str::setting_resampler_quality_help)},
};
static_assert(sizeof(PICCOLO_INPUT_PORT_DEVICES) / sizeof(PICCOLO_INPUT_PORT_DEVICES[0]) == INPUT_PORT_COUNT,
              "one device setting per input port");

void piccolo_settings_set_default_name(const char* name)
{
    if (name[0] == '\0')
    {
        return;
    }
    size_t bytes = host_utf8_cut(name, std::strlen(name), sizeof(g_default_net_name) - 1);
    std::memcpy(g_default_net_name, name, bytes);
    g_default_net_name[bytes] = '\0';
}

const SettingDescriptor* piccolo_settings_table()
{
    return SETTINGS;
}

uint32_t piccolo_settings_count()
{
    return sizeof(SETTINGS) / sizeof(SETTINGS[0]);
}

// --- The screen: viewport, window and colors --------------------------------

// In SCREEN_LAYOUT_VALUES' order, and SCREEN_GAP_VALUES'.
static const ScreenLayoutMode SCREEN_LAYOUT_MODES[] = {
    ScreenLayoutMode::automatic, ScreenLayoutMode::side_by_side, ScreenLayoutMode::stacked,
    ScreenLayoutMode::primary_secondary, ScreenLayoutMode::primary,
};
static_assert(sizeof(SCREEN_LAYOUT_MODES) / sizeof(SCREEN_LAYOUT_MODES[0]) == SCREEN_LAYOUT_COUNT, "one mode per value");
// NONE, SMALL, and DS: about a real DS's hinge, 90 px between two 192 px screens.
static const float SCREEN_GAP_SHARES[] = {0.0f, 0.1f, 90.0f / 192.0f};
static_assert(sizeof(SCREEN_GAP_SHARES) / sizeof(SCREEN_GAP_SHARES[0]) == SCREEN_GAP_COUNT, "one share per value");

static uint32_t screen_layout_index(ScreenLayoutMode mode)
{
    for (uint32_t i = 0; i < SCREEN_LAYOUT_COUNT; i++)
    {
        if (SCREEN_LAYOUT_MODES[i] == mode)
        {
            return i;
        }
    }
    return 0;
}

ScreenLayoutMode piccolo_settings_screen_layout(const Settings* settings)
{
    uint32_t index = settings_get_enum(settings, PICCOLO_SCREEN_LAYOUT);
    return SCREEN_LAYOUT_MODES[index < SCREEN_LAYOUT_COUNT ? index : 0];
}

float piccolo_settings_screen_gap_share(const Settings* settings)
{
    uint32_t index = settings_get_enum(settings, PICCOLO_SCREEN_GAP);
    return SCREEN_GAP_SHARES[index < SCREEN_GAP_COUNT ? index : 0];
}

uint32_t piccolo_settings_screen_layout_count()
{
    return SCREEN_LAYOUT_COUNT;
}

ScreenLayoutMode piccolo_settings_screen_layout_at(uint32_t index)
{
    return SCREEN_LAYOUT_MODES[index < SCREEN_LAYOUT_COUNT ? index : 0];
}

const char* piccolo_settings_screen_layout_value(ScreenLayoutMode mode)
{
    return SCREEN_LAYOUT_VALUES[screen_layout_index(mode)].key;
}

Str piccolo_settings_screen_layout_label(ScreenLayoutMode mode)
{
    return static_cast<Str>(SCREEN_LAYOUT_VALUES[screen_layout_index(mode)].label);
}

void piccolo_settings_viewport(const Settings* settings, ViewportInput* input)
{
    static const ViewportAspect ASPECTS[] = {
        ViewportAspect::core,  ViewportAspect::square_pixels, ViewportAspect::fixed,
        ViewportAspect::fixed, ViewportAspect::fixed,         ViewportAspect::fixed,
        ViewportAspect::fixed, ViewportAspect::fixed,         ViewportAspect::stretch,
    };
    static const double FIXED[] = {0.0, 0.0, 4.0 / 3.0, 16.0 / 9.0, 16.0 / 10.0, 8.0 / 7.0, 3.0 / 2.0, 5.0 / 4.0, 0.0};
    static const ViewportAnchor ANCHORS[] = {
        ViewportAnchor::top_left,    ViewportAnchor::top,    ViewportAnchor::top_right,
        ViewportAnchor::left,        ViewportAnchor::center, ViewportAnchor::right,
        ViewportAnchor::bottom_left, ViewportAnchor::bottom, ViewportAnchor::bottom_right,
    };
    static_assert(sizeof(ASPECTS) / sizeof(ASPECTS[0]) == ASPECT_COUNT && sizeof(FIXED) / sizeof(FIXED[0]) == ASPECT_COUNT,
                  "an aspect mode and a ratio per aspect value");
    static_assert(sizeof(ANCHORS) / sizeof(ANCHORS[0]) == POSITION_COUNT, "one anchor per position value");

    uint32_t aspect = settings_get_enum(settings, PICCOLO_VIDEO_ASPECT);
    input->aspect = ASPECTS[aspect];
    input->fixed_aspect = FIXED[aspect];
    input->scaling = picture_scaling(settings_get_enum(settings, PICCOLO_VIDEO_SCALING));
    // Where AUTO fills the canvas (platform.h).
    if (PICCOLO_SCALING_AUTO_FILLS && input->scaling == ViewportScaling::automatic)
    {
        input->scaling = ViewportScaling::full;
    }
    input->max_offscreen_percent = settings_get_real(settings, PICCOLO_VIDEO_MAX_OFFSCREEN);
    input->filter = picture_filter(settings_get_enum(settings, PICCOLO_VIDEO_FILTER));
    input->anchor = ANCHORS[settings_get_enum(settings, PICCOLO_VIDEO_POSITION)];
    input->crop = {};
    if (!settings_get_bool(settings, PICCOLO_VIDEO_GEOMETRY))
    {
        return;
    }
    input->crop.top = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_VIDEO_CROP_TOP));
    input->crop.bottom = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_VIDEO_CROP_BOTTOM));
    input->crop.left = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_VIDEO_CROP_LEFT));
    input->crop.right = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_VIDEO_CROP_RIGHT));
}

double piccolo_settings_window_aspect(const Settings* settings)
{
    return WINDOW_ASPECTS[settings_get_enum(settings, PICCOLO_WINDOW_ASPECT)];
}

uint32_t piccolo_settings_window_height(const Settings* settings)
{
    return WINDOW_HEIGHTS[settings_get_enum(settings, PICCOLO_WINDOW_HEIGHT)];
}

// The profiles' numbers are frontends-common's (picture_settings.h).
void piccolo_color_profile_params(const Settings* settings, bool original, float values[PICTURE_PROFILE_PARAM_COUNT])
{
    bool color = !original && settings_get_bool(settings, PICCOLO_IMAGE_COLOR);
    uint32_t profile = color ? settings_get_enum(settings, PICCOLO_IMAGE_COLOR_PROFILE) : PICTURE_COLOR_PROFILE_NONE;
    picture_color_profile_params(profile, static_cast<float>(settings_get_real(settings, PICCOLO_IMAGE_PROFILE_STRENGTH)), values);
}

// In the order of frontends-common's PICTURE_PASS0_CONTROLS (the parameters' names).
const PiccoloPass0Control PICCOLO_PASS0_CONTROLS[PICCOLO_PASS0_CONTROL_COUNT] = {
    {PICCOLO_IMAGE_BRIGHTNESS, PICTURE_PASS0_CONTROLS[0].param},
    {PICCOLO_IMAGE_CONTRAST, PICTURE_PASS0_CONTROLS[1].param},
    {PICCOLO_IMAGE_SATURATION, PICTURE_PASS0_CONTROLS[2].param},
    {PICCOLO_IMAGE_HUE, PICTURE_PASS0_CONTROLS[3].param},
    {PICCOLO_IMAGE_GAMMA, PICTURE_PASS0_CONTROLS[4].param},
    {PICCOLO_IMAGE_BLACK_LEVEL, PICTURE_PASS0_CONTROLS[5].param},
    {PICCOLO_IMAGE_TEMPERATURE, PICTURE_PASS0_CONTROLS[6].param},
    {PICCOLO_IMAGE_GAIN_RED, PICTURE_PASS0_CONTROLS[7].param},
    {PICCOLO_IMAGE_GAIN_GREEN, PICTURE_PASS0_CONTROLS[8].param},
    {PICCOLO_IMAGE_GAIN_BLUE, PICTURE_PASS0_CONTROLS[9].param},
};
static_assert(PICCOLO_PASS0_CONTROL_COUNT == PICTURE_PASS0_CONTROL_COUNT, "one setting per pass 0 control");

float piccolo_pass0_value(const Settings* settings, uint32_t index, bool original)
{
    const char* key = PICCOLO_PASS0_CONTROLS[index].key;
    if (original || !settings_get_bool(settings, PICCOLO_IMAGE_COLOR))
    {
        return static_cast<float>(SDL_atof(settings_find(settings, key)->default_value));
    }
    return static_cast<float>(settings_get_real(settings, key));
}

// --- Timing, latency and audio ----------------------------------------------

TimingMode piccolo_settings_timing(const Settings* settings)
{
    return settings_get_enum(settings, PICCOLO_VIDEO_TIMING) == 0 ? TimingMode::vsync : TimingMode::exact;
}

int32_t piccolo_settings_ui_size_offset(const Settings* settings)
{
    uint32_t index = settings_get_enum(settings, PICCOLO_INTERFACE_SIZE);
    return index < UI_SIZE_COUNT ? UI_SIZE_OFFSETS[index] : 0;
}

int32_t piccolo_settings_hud_size_offset(const Settings* settings)
{
    uint32_t index = settings_get_enum(settings, PICCOLO_HUD_SIZE);
    return index < HUD_SIZE_COUNT ? HUD_SIZE_OFFSETS[index] : 0;
}

int32_t piccolo_settings_hud_scale(const Settings* settings, int32_t ui_scale)
{
    int32_t scale = ui_scale + piccolo_settings_hud_size_offset(settings);
    return scale > 1 ? scale : 1;
}

bool piccolo_settings_set_ui_size_offset(Settings* settings, int32_t offset)
{
    offset = offset < -5 ? -5 : (offset > 2 ? 2 : offset);
    if (offset == piccolo_settings_ui_size_offset(settings))
    {
        return false;
    }
    for (uint32_t i = 0; i < UI_SIZE_COUNT; i++)
    {
        if (UI_SIZE_OFFSETS[i] == offset)
        {
            return settings_set_enum(settings, SettingLayer::global, PICCOLO_INTERFACE_SIZE, i);
        }
    }
    return false;
}

int32_t piccolo_settings_help_size_offset(const Settings* settings, int32_t ui_scale)
{
    uint32_t index = settings_get_enum(settings, PICCOLO_HELP_TEXT_SIZE);
    int32_t offset = index < HUD_SIZE_COUNT ? HUD_SIZE_OFFSETS[index] : -1;
    // The default, one step under UI SIZE, never under 2x: 1x is half of 2x
    // and can't be read, 2x of 3x can (Andrés, 2026-12-21). One picked stays.
    SettingLayer source = SettingLayer::defaults;
    settings_get_at(settings, SettingLayer::global, PICCOLO_HELP_TEXT_SIZE, &source);
    int32_t least = ui_scale < HELP_DEFAULT_LEAST ? 0 : HELP_DEFAULT_LEAST - ui_scale;
    if (source == SettingLayer::defaults && offset < least)
    {
        offset = least;
    }
    return offset;
}

void piccolo_settings_set_phone_defaults(bool phone)
{
    std::snprintf(g_default_hud_size, sizeof(g_default_hud_size), "%s", phone ? "-1" : "auto");
}

uint32_t piccolo_settings_frames_in_flight(const Settings* settings)
{
    return settings_get_enum(settings, PICCOLO_LATENCY_FRAMES_IN_FLIGHT) == 1 ? 1u : 2u;
}

// One LATENCY preset (NORMAL, LOW, LOWER): its name and the four settings it
// sets: frames in flight (enum index), wait for present, frame delay (ms), AUTO.
struct LatencyPreset
{
    Str         name;
    uint32_t    frames_in_flight_index;
    bool        wait_for_present;
    int32_t     frame_delay;
    bool        frame_delay_auto;   // (frame_delay isn't used then)
};

static const LatencyPreset LATENCY_PRESETS[PICCOLO_LATENCY_PRESET_COUNT] = {
    {Str::preset_normal, 0, true, 0, true},
    {Str::preset_low, 1, true, 0, false},
    {Str::preset_lower, 1, true, 0, true},
};

Str piccolo_settings_latency_preset_name(uint32_t preset)
{
    return preset < PICCOLO_LATENCY_PRESET_COUNT ? LATENCY_PRESETS[preset].name : Str::preset_custom;
}

uint32_t piccolo_settings_latency_preset(const Settings* settings, SettingLayer layer)
{
    const char* frames = settings_get_at(settings, layer, PICCOLO_LATENCY_FRAMES_IN_FLIGHT, nullptr);
    const char* wait = settings_get_at(settings, layer, PICCOLO_LATENCY_WAIT_FOR_PRESENT, nullptr);
    const char* delay = settings_get_at(settings, layer, PICCOLO_LATENCY_FRAME_DELAY, nullptr);
    const char* automatic = settings_get_at(settings, layer, PICCOLO_LATENCY_FRAME_DELAY_AUTO, nullptr);
    uint32_t frames_index = frames != nullptr && std::strcmp(frames, "1") == 0 ? 1u : 0u;
    bool waits = wait != nullptr && std::strcmp(wait, "true") == 0;
    bool finds = automatic != nullptr && std::strcmp(automatic, "true") == 0;
    int32_t delay_ms = delay != nullptr ? static_cast<int32_t>(std::strtol(delay, nullptr, 10)) : 0;
    for (uint32_t i = 0; i < PICCOLO_LATENCY_PRESET_COUNT; i++)
    {
        const LatencyPreset* preset = &LATENCY_PRESETS[i];
        if (preset->frames_in_flight_index == frames_index && preset->wait_for_present == waits &&
            preset->frame_delay_auto == finds && (finds || preset->frame_delay == delay_ms))
        {
            return i;
        }
    }
    return PICCOLO_LATENCY_PRESET_COUNT;
}

bool piccolo_settings_apply_latency_preset(Settings* settings, SettingLayer layer, uint32_t preset)
{
    if (preset >= PICCOLO_LATENCY_PRESET_COUNT)
    {
        return false;
    }
    const LatencyPreset* values = &LATENCY_PRESETS[preset];
    return settings_set_enum(settings, layer, PICCOLO_LATENCY_FRAMES_IN_FLIGHT, values->frames_in_flight_index) &&
           settings_set_bool(settings, layer, PICCOLO_LATENCY_WAIT_FOR_PRESENT, values->wait_for_present) &&
           settings_set_int(settings, layer, PICCOLO_LATENCY_FRAME_DELAY, values->frame_delay) &&
           settings_set_bool(settings, layer, PICCOLO_LATENCY_FRAME_DELAY_AUTO, values->frame_delay_auto);
}

void piccolo_settings_audio(const Settings* settings, AudioOutputConfig* config)
{
    const char* device = settings_get_text(settings, PICCOLO_AUDIO_DEVICE);
    if (config->device != device)
    {
        config->device = device;   // only when it changed: no copy every loop
    }
    config->volume_percent = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_AUDIO_VOLUME));
    config->muted = settings_get_bool(settings, PICCOLO_AUDIO_MUTE);
    uint32_t latency = settings_get_enum(settings, PICCOLO_AUDIO_LATENCY);
    config->automatic_latency = latency == 0;
    config->latency_ms = LATENCIES[latency];
    config->rate_control = settings_get_bool(settings, PICCOLO_AUDIO_RATE_CONTROL);
    config->max_deviation = settings_get_real(settings, PICCOLO_AUDIO_MAX_DEVIATION) / 100.0;
    config->quality = QUALITIES[settings_get_enum(settings, PICCOLO_AUDIO_QUALITY)];
}

// --- Game folders and language ----------------------------------------------

void piccolo_settings_game_folders(const Settings* settings, std::vector<std::string>* folders)
{
    folders->clear();
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        std::string folder = settings_get_text(settings, PICCOLO_PATH_GAMES[i]);
        if (folder.empty())
        {
            continue;   // a file edited by hand may have gaps: skipped
        }
        host_fs_forward_slashes(&folder[0]);
        folders->push_back(folder);
    }
}

bool piccolo_settings_put_game_folder(Settings* settings, uint32_t wanted, const char* folder)
{
    uint32_t slot = 0;
    while (slot < wanted && slot < PICCOLO_GAME_FOLDER_MAX &&
           settings_get_text(settings, PICCOLO_PATH_GAMES[slot])[0] != '\0')
    {
        slot++;
    }
    if (slot >= PICCOLO_GAME_FOLDER_MAX)
    {
        return false;
    }
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        if (i != slot && std::strcmp(settings_get_text(settings, PICCOLO_PATH_GAMES[i]), folder) == 0)
        {
            return false;
        }
    }
    return settings_set(settings, SettingLayer::global, PICCOLO_PATH_GAMES[slot], folder);
}

bool piccolo_settings_set_folder(Settings* settings, const char* key, const char* folder)
{
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        if (std::strcmp(key, PICCOLO_PATH_GAMES[i]) == 0)
        {
            return piccolo_settings_put_game_folder(settings, i, folder);
        }
    }
    return settings_set(settings, SettingLayer::global, key, folder);
}

bool piccolo_settings_remove_game_folder(Settings* settings, uint32_t index)
{
    if (index >= PICCOLO_GAME_FOLDER_MAX ||
        settings_get_layer(settings, SettingLayer::global, PICCOLO_PATH_GAMES[index]) == nullptr)
    {
        return false;
    }
    for (uint32_t i = index; i + 1 < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        const char* next = settings_get_layer(settings, SettingLayer::global, PICCOLO_PATH_GAMES[i + 1]);
        if (next == nullptr || next[0] == '\0')
        {
            settings_reset(settings, SettingLayer::global, PICCOLO_PATH_GAMES[i]);
        }
        else
        {
            std::string moved = next;   // the next set below may move the text it points into
            settings_set(settings, SettingLayer::global, PICCOLO_PATH_GAMES[i], moved.c_str());
        }
    }
    settings_reset(settings, SettingLayer::global, PICCOLO_PATH_GAMES[PICCOLO_GAME_FOLDER_MAX - 1]);
    return true;
}

// display_native_panel -> FULLSCREEN TYPE (see piccolo_settings_upgrade).
static void upgrade_native_panel(Settings* settings)
{
    constexpr const char* OLD_NATIVE_PANEL = "display_native_panel";
    const char* native_panel = settings_get_layer(settings, SettingLayer::global, OLD_NATIVE_PANEL);
    if (native_panel == nullptr)
    {
        return;
    }
    bool on = std::strcmp(native_panel, "true") == 0;
    if (on && PICCOLO_MOBILE)
    {
        settings_set_enum(settings, SettingLayer::global, PICCOLO_DISPLAY_FULLSCREEN_TYPE, PICCOLO_FULLSCREEN_NATIVE_PANEL);
    }
    settings_reset(settings, SettingLayer::global, OLD_NATIVE_PANEL);
    SDL_Log("Settings: %s = %s moved to FULLSCREEN TYPE", OLD_NATIVE_PANEL, on ? "true" : "false");
}

// show_fps -> STATISTICS: on was the detailed line (see piccolo_settings_upgrade).
static void upgrade_show_fps(Settings* settings)
{
    constexpr const char* OLD_SHOW_FPS = "show_fps";
    const char* show_fps = settings_get_layer(settings, SettingLayer::global, OLD_SHOW_FPS);
    if (show_fps == nullptr)
    {
        return;
    }
    bool on = std::strcmp(show_fps, "true") == 0;
    if (on)
    {
        settings_set_enum(settings, SettingLayer::global, PICCOLO_STATISTICS, PICCOLO_STATISTICS_DETAILED);
    }
    settings_reset(settings, SettingLayer::global, OLD_SHOW_FPS);
    SDL_Log("Settings: %s = %s moved to STATISTICS", OLD_SHOW_FPS, on ? "true" : "false");
}

void piccolo_settings_upgrade(Settings* settings)
{
    upgrade_native_panel(settings);
    upgrade_show_fps(settings);
}

uint32_t piccolo_settings_statistics(const Settings* settings)
{
    uint32_t value = settings_get_enum(settings, PICCOLO_STATISTICS);
    return value < STATISTICS_COUNT ? value : PICCOLO_STATISTICS_OFF;
}

uint32_t piccolo_settings_statistics_position(const Settings* settings)
{
    uint32_t value = settings_get_enum(settings, PICCOLO_STATISTICS_POSITION);
    return value < STATISTICS_POSITION_COUNT ? value : PICCOLO_STATISTICS_TOP_RIGHT;
}

void piccolo_settings_statistics_spot(const Settings* settings, bool upright, float* x, float* y)
{
    uint32_t position = piccolo_settings_statistics_position(settings);
    if (position == PICCOLO_STATISTICS_CUSTOM)
    {
        *x = static_cast<float>(settings_get_int(settings, upright ? PICCOLO_STATISTICS_UPRIGHT_X : PICCOLO_STATISTICS_WIDE_X)) / 1000.0f;
        *y = static_cast<float>(settings_get_int(settings, upright ? PICCOLO_STATISTICS_UPRIGHT_Y : PICCOLO_STATISTICS_WIDE_Y)) / 1000.0f;
        return;
    }
    *x = position == PICCOLO_STATISTICS_TOP_RIGHT || position == PICCOLO_STATISTICS_BOTTOM_RIGHT ? 1.0f : 0.0f;
    *y = position == PICCOLO_STATISTICS_BOTTOM_LEFT || position == PICCOLO_STATISTICS_BOTTOM_RIGHT ? 1.0f : 0.0f;
}

static void set_statistics_place(Settings* settings, bool upright, float x, float y)
{
    settings_set_int(settings, SettingLayer::global, upright ? PICCOLO_STATISTICS_UPRIGHT_X : PICCOLO_STATISTICS_WIDE_X,
                     static_cast<int32_t>(std::lround(x * 1000.0f)));
    settings_set_int(settings, SettingLayer::global, upright ? PICCOLO_STATISTICS_UPRIGHT_Y : PICCOLO_STATISTICS_WIDE_Y,
                     static_cast<int32_t>(std::lround(y * 1000.0f)));
}

void piccolo_settings_set_statistics_spot(Settings* settings, bool upright, float x, float y)
{
    if (piccolo_settings_statistics_position(settings) != PICCOLO_STATISTICS_CUSTOM)
    {
        float corner_x = 0.0f;
        float corner_y = 0.0f;
        piccolo_settings_statistics_spot(settings, !upright, &corner_x, &corner_y);
        set_statistics_place(settings, !upright, corner_x, corner_y);
    }
    set_statistics_place(settings, upright, x, y);
    settings_set_enum(settings, SettingLayer::global, PICCOLO_STATISTICS_POSITION, PICCOLO_STATISTICS_CUSTOM);
}

// LOG_LEVEL_VALUES' order: ERRORS, WARNINGS, INFO, DEBUG.
static LogLevel log_level_at(uint32_t index)
{
    switch (index)
    {
        case 0: return LogLevel::error;
        case 1: return LogLevel::warning;
        case 2: return LogLevel::info;
        default: break;
    }
    return LogLevel::debug;
}

LogLevel piccolo_settings_log_level(const Settings* settings)
{
    uint32_t value = settings_get_enum(settings, PICCOLO_LOG_LEVEL);
    return value < LOG_LEVEL_COUNT ? log_level_at(value) : LogLevel::info;
}

bool piccolo_settings_core_log_level(const Settings* settings, LogLevel* level)
{
    uint32_t value = settings_get_enum(settings, PICCOLO_CORE_LOG_LEVEL);
    if (value >= CORE_LOG_LEVEL_COUNT)
    {
        *level = LogLevel::warning;
        return true;
    }
    *level = value == 0 ? LogLevel::warning : log_level_at(value - 1);
    return value != 0;
}

void piccolo_settings_compact_game_folders(Settings* settings)
{
    uint32_t next = 0;   // the first slot not yet filled
    bool moved = false;
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        const char* text = settings_get_layer(settings, SettingLayer::global, PICCOLO_PATH_GAMES[i]);
        if (text == nullptr || text[0] == '\0')
        {
            continue;
        }
        if (i != next)
        {
            std::string folder = text;   // the set below may move the text it points into
            settings_set(settings, SettingLayer::global, PICCOLO_PATH_GAMES[next], folder.c_str());
            moved = true;
        }
        next++;
    }
    if (!moved)
    {
        return;   // already compact: nothing written, nothing dirty
    }
    for (uint32_t i = next; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        settings_reset(settings, SettingLayer::global, PICCOLO_PATH_GAMES[i]);
    }
}

uint32_t piccolo_settings_language(const Settings* settings)
{
    uint32_t choice = settings_get_enum(settings, PICCOLO_LANGUAGE);   // 0 auto, 1 en, 2 es
    if (choice > 0)
    {
        return choice - 1;
    }
    int count = 0;
    SDL_Locale** locales = SDL_GetPreferredLocales(&count);
    uint32_t language = 0;
    for (int i = 0; locales != nullptr && i < count; i++)
    {
        const char* code = locales[i]->language;   // "es", "en", ...
        bool found = false;
        for (uint32_t j = 0; j < PICCOLO_LANGUAGE_COUNT; j++)
        {
            if (code != nullptr && std::strcmp(code, piccolo_language_code(j)) == 0)
            {
                language = j;
                found = true;
                break;
            }
        }
        if (found)
        {
            break;
        }
    }
    SDL_free(locales);
    return language;
}

// --- Input ------------------------------------------------------------------

void piccolo_settings_input(const Settings* settings, InputSettings* input)
{
    input->keyboard_shares_port1 = settings_get_bool(settings, PICCOLO_INPUT_SHARE_PORT1);
    input->press_ms = static_cast<uint64_t>(settings_get_real(settings, PICCOLO_INPUT_PRESS_TIME) * 1000.0 + 0.5);
    input->hold_ms = static_cast<uint64_t>(settings_get_real(settings, PICCOLO_INPUT_HOLD_TIME) * 1000.0 + 0.5);
}

uint64_t piccolo_settings_close_ms(const Settings* settings)
{
    return static_cast<uint64_t>(settings_get_real(settings, PICCOLO_INPUT_CLOSE_TIME) * 1000.0 + 0.5);
}

uint32_t piccolo_settings_ports(const Settings* settings, uint32_t core_ports)
{
    int32_t wanted = settings_get_int(settings, PICCOLO_INPUT_PORTS);
    uint32_t ports = wanted >= 1 && wanted <= static_cast<int32_t>(INPUT_PORT_COUNT) ? static_cast<uint32_t>(wanted)
                                                                                     : INPUT_PORT_COUNT;
    if (core_ports > 0 && core_ports < ports)
    {
        ports = core_ports;   // (no more than the core has)
    }
    return ports;
}

bool piccolo_settings_touch_pad_look_key(const char* key)
{
    return std::strcmp(key, PICCOLO_TOUCH_PAD_OPACITY) == 0 || std::strcmp(key, PICCOLO_TOUCH_PAD_BORDER_OPACITY) == 0 ||
           std::strcmp(key, PICCOLO_TOUCH_PAD_LABEL_OPACITY) == 0 ||
           std::strcmp(key, PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY) == 0;
}

uint32_t piccolo_settings_touch_pad(const Settings* settings)
{
    uint32_t value = settings_get_enum(settings, PICCOLO_TOUCH_PAD);   // TOUCH_PAD_VALUES: auto, on, off
    return value < TOUCH_PAD_COUNT ? value : 0;
}

bool piccolo_settings_osk(const Settings* settings)
{
    uint32_t value = settings_get_enum(settings, PICCOLO_INPUT_OSK);   // OSK_VALUES: auto, on, off
    if (value == 1)
    {
        return true;
    }
    if (value == 2)
    {
        return false;
    }
    if (PICCOLO_SCREEN_KEYBOARD_ALWAYS)
    {
        return true;
    }
    // Steam sets SteamDeck=1 on the Deck (desktop mode too). Otherwise SDL
    // says it has a screen keyboard only where it's the only way to type
    // (Wayland without a physical keyboard: a tablet).
    const char* steam_deck = SDL_getenv("SteamDeck");
    if (steam_deck != nullptr && std::string_view(steam_deck) == "1")
    {
        return true;
    }
    return SDL_HasScreenKeyboardSupport();
}

// --- The interface palette --------------------------------------------------

uint32_t piccolo_settings_ui_color_count()
{
    return retro_ui_palette_color_count();
}

const char* piccolo_settings_ui_color_key(uint32_t index)
{
    return retro_ui_palette_color_key(index);   // (the PICCOLO_UI_COLOR_* keys: the same strings)
}

void piccolo_settings_palette(const Settings* settings, RetroUiPalette* palette)
{
    *palette = *retro_ui_theme_palette(RetroUiTheme::blue);
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        *retro_ui_palette_flag(palette, i) = settings_get_bool(settings, retro_ui_palette_flag_key(i));
    }
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        *retro_ui_palette_color(palette, i) = settings_get_color(settings, retro_ui_palette_color_key(i));
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        int32_t level = settings_get_int(settings, retro_ui_palette_level_key(i));
        *retro_ui_palette_level(palette, i) = static_cast<uint32_t>(level < 0 ? 0 : (level > 100 ? 100 : level));
    }
}

Str piccolo_settings_ui_theme_name(RetroUiTheme theme)
{
    switch (theme)
    {
    case RetroUiTheme::blue:
        return Str::theme_blue;
    case RetroUiTheme::purple:
        return Str::theme_purple;
    case RetroUiTheme::zsnes:
        return Str::theme_zsnes;
    case RetroUiTheme::black:
        return Str::theme_black;
    case RetroUiTheme::gray8:
        return Str::theme_gray8;
    case RetroUiTheme::red8:
        return Str::theme_red8;
    case RetroUiTheme::gray16a:
        return Str::theme_gray16a;
    case RetroUiTheme::gray16b:
        return Str::theme_gray16b;
    case RetroUiTheme::xenon_white:
        return Str::theme_xenon_white;
    case RetroUiTheme::acid_black:
        return Str::theme_acid_black;
    case RetroUiTheme::dolphin_white:
        return Str::theme_dolphin_white;
    case RetroUiTheme::dolphin_black:
        return Str::theme_dolphin_black;
    case RetroUiTheme::gray32:
        return Str::theme_gray32;
    case RetroUiTheme::monolith_black:
        return Str::theme_monolith_black;
    case RetroUiTheme::black_hd:
        return Str::theme_black_hd;
    case RetroUiTheme::spice:
        return Str::theme_spice;
    case RetroUiTheme::count:
        break;
    }
    return Str::preset_custom;
}

bool piccolo_settings_ui_palette_is(const Settings* settings, const RetroUiPalette* palette)
{
    RetroUiPalette current = {};
    piccolo_settings_palette(settings, &current);
    return retro_ui_palette_equal(palette, &current);
}

RetroUiTheme piccolo_settings_ui_theme(const Settings* settings)
{
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        if (piccolo_settings_ui_palette_is(settings, retro_ui_theme_palette(static_cast<RetroUiTheme>(t))))
        {
            return static_cast<RetroUiTheme>(t);
        }
    }
    return RetroUiTheme::count;
}

bool piccolo_settings_apply_ui_palette(Settings* settings, const RetroUiPalette* palette)
{
    bool ok = true;
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        ok = settings_set_bool(settings, SettingLayer::global, retro_ui_palette_flag_key(i),
                               retro_ui_palette_flag_value(palette, i)) && ok;
    }
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        ok = settings_set_color(settings, SettingLayer::global, retro_ui_palette_color_key(i),
                                retro_ui_palette_color_value(palette, i)) && ok;
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        ok = settings_set_int(settings, SettingLayer::global, retro_ui_palette_level_key(i),
                              static_cast<int32_t>(retro_ui_palette_level_value(palette, i))) && ok;
    }
    return ok;
}

bool piccolo_settings_apply_ui_theme(Settings* settings, RetroUiTheme theme)
{
    if (theme == RetroUiTheme::count)
    {
        return false;
    }
    return piccolo_settings_apply_ui_palette(settings, retro_ui_theme_palette(theme));
}

// The settings keys of the interface palette: its colors, then its switches, then its levels.
static void ui_palette_keys(std::vector<const char*>* keys)
{
    keys->clear();
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        keys->push_back(retro_ui_palette_color_key(i));
    }
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        keys->push_back(retro_ui_palette_flag_key(i));
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        keys->push_back(retro_ui_palette_level_key(i));
    }
}

bool piccolo_settings_check_ui_keys(const Settings* settings)
{
    std::vector<const char*> keys;
    ui_palette_keys(&keys);
    bool ok = true;
    for (size_t i = 0; i < keys.size(); i++)
    {
        if (settings_find(settings, keys[i]) == nullptr)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Settings: no %s (retroui's palette)", keys[i]);
            ok = false;
        }
    }
    return ok;
}

bool piccolo_settings_complete_ui_theme(Settings* settings)
{
    // How many saved values each theme agrees with.
    uint32_t saved = 0;
    uint32_t best_score = 0;
    RetroUiTheme best = RetroUiTheme::blue;
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        const RetroUiPalette* theme = retro_ui_theme_palette(static_cast<RetroUiTheme>(t));
        uint32_t score = 0;
        saved = 0;
        for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
        {
            const char* value = settings_get_layer(settings, SettingLayer::global, retro_ui_palette_color_key(i));
            uint32_t color = 0;
            if (value != nullptr && settings_color_from_text(value, &color))
            {
                saved++;
                score += (color | 0xFF000000u) == (retro_ui_palette_color_value(theme, i) | 0xFF000000u) ? 1u : 0u;
            }
        }
        for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
        {
            const char* key = retro_ui_palette_flag_key(i);
            if (settings_get_layer(settings, SettingLayer::global, key) != nullptr)
            {
                saved++;
                score += settings_get_bool(settings, key) == retro_ui_palette_flag_value(theme, i) ? 1u : 0u;
            }
        }
        if (score > best_score)
        {
            best_score = score;
            best = static_cast<RetroUiTheme>(t);
        }
    }
    if (saved == 0)
    {
        return false;
    }
    const RetroUiPalette* palette = retro_ui_theme_palette(best);
    bool changed = false;
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        const char* key = retro_ui_palette_color_key(i);
        if (settings_get_layer(settings, SettingLayer::global, key) == nullptr)
        {
            changed = settings_set_color(settings, SettingLayer::global, key, retro_ui_palette_color_value(palette, i)) ||
                      changed;
        }
    }
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        const char* key = retro_ui_palette_flag_key(i);
        if (settings_get_layer(settings, SettingLayer::global, key) == nullptr)
        {
            changed = settings_set_bool(settings, SettingLayer::global, key, retro_ui_palette_flag_value(palette, i)) || changed;
        }
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        const char* key = retro_ui_palette_level_key(i);
        if (settings_get_layer(settings, SettingLayer::global, key) == nullptr)
        {
            changed = settings_set_int(settings, SettingLayer::global, key,
                                       static_cast<int32_t>(retro_ui_palette_level_value(palette, i))) || changed;
        }
    }
    return changed;
}

// --- Theme files ------------------------------------------------------------

static bool theme_name_before(const PiccoloThemeFile& a, const PiccoloThemeFile& b)
{
    return a.name < b.name;
}

// Adds `theme` to the list, or replaces the one of its kind with its name.
static void add_theme(std::vector<PiccoloThemeFile>* themes, const PiccoloThemeFile* theme)
{
    for (size_t t = 0; t < themes->size(); t++)
    {
        if ((*themes)[t].name == theme->name && (*themes)[t].custom == theme->custom)
        {
            (*themes)[t] = *theme;
            return;
        }
    }
    themes->push_back(*theme);
}

void piccolo_themes_load_directory(std::vector<PiccoloThemeFile>* themes, const char* directory)
{
    int count = 0;
    char** files = SDL_GlobDirectory(directory, "*.cfg", 0, &count);
    for (int f = 0; files != nullptr && f < count; f++)
    {
        std::string file_name = files[f];
        std::string path = std::string(directory) + "/" + file_name;
        SettingsFile file = {};
        if (!settings_file_load(&file, path.c_str()) || file.sections.empty())
        {
            continue;
        }

        PiccoloThemeFile theme = {};
        theme.path = path;
        theme.file = file_name;
        theme.custom = file_name.size() > 11 && file_name.compare(file_name.size() - 11, 11, "-custom.cfg") == 0;
        theme.palette = *retro_ui_theme_palette(RetroUiTheme::blue);
        const char* name = settings_file_get(&file, "", "name");
        if (name != nullptr && name[0] != '\0')
        {
            theme.name = name;
        }
        else
        {
            theme.name = file_name.substr(0, file_name.size() - 4);   // without ".cfg"
            for (size_t i = 0; i < theme.name.size(); i++)
            {
                theme.name[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(theme.name[i])));
            }
        }
        retro_ui_palette_read(&theme.palette, &file, path.c_str());

        add_theme(themes, &theme);
        SDL_Log("Theme %s from %s", theme.name.c_str(), path.c_str());
    }
    SDL_free(files);
    std::sort(themes->begin(), themes->end(), theme_name_before);
}

bool piccolo_themes_save(const Settings* settings, const char* name, const char* directory,
                         std::vector<PiccoloThemeFile>* themes)
{
    PiccoloThemeFile theme = {};
    theme.name = name;
    theme.custom = true;
    piccolo_settings_palette(settings, &theme.palette);

    // The file: the one a theme with this name came from, if it is in `directory`...
    std::string folder = std::string(directory) + "/";
    for (size_t t = 0; t < themes->size(); t++)
    {
        const std::string* path = &(*themes)[t].path;
        if ((*themes)[t].custom && (*themes)[t].name == theme.name && path->compare(0, folder.size(), folder) == 0)
        {
            theme.path = *path;
        }
    }
    // ...else <name>-custom.cfg: lower case letters and digits, "-" between
    // words, a number after the name if that file is taken.
    if (theme.path.empty())
    {
        std::string stem;
        for (size_t i = 0; i < theme.name.size(); i++)
        {
            unsigned char c = static_cast<unsigned char>(theme.name[i]);
            if (std::isalnum(c))
            {
                stem.push_back(static_cast<char>(std::tolower(c)));
            }
            else if (!stem.empty() && stem.back() != '-')
            {
                stem.push_back('-');
            }
        }
        while (!stem.empty() && stem.back() == '-')
        {
            stem.pop_back();
        }
        if (stem.empty())
        {
            stem = "theme";
        }
        theme.path = folder + stem + "-custom.cfg";
        for (int n = 2; host_fs_exists(theme.path.c_str()); n++)
        {
            theme.path = folder + stem + "-" + std::to_string(n) + "-custom.cfg";
        }
    }

    SettingsFile file = {};
    bool ok = settings_file_set(&file, "", "name", theme.name.c_str());
    ok = retro_ui_palette_write(&theme.palette, &file) && ok;
    if (!ok || !host_fs_make_directories(directory) ||
        !settings_file_save(&file, theme.path.c_str(), "piccolo interface theme, saved from SETTINGS > INTERFACE.\n"
                                                         "The keys are explained in themes/example.cfg next to piccolo."))
    {
        SDL_Log("Couldn't save the theme %s to %s", theme.name.c_str(), theme.path.c_str());
        return false;
    }
    size_t slash = theme.path.find_last_of('/');
    theme.file = slash == std::string::npos ? theme.path : theme.path.substr(slash + 1);
    SDL_Log("Theme %s saved to %s", theme.name.c_str(), theme.path.c_str());
    add_theme(themes, &theme);
    std::sort(themes->begin(), themes->end(), theme_name_before);
    return true;
}

// --- The theme at start -----------------------------------------------------

// ---------------------------------------------------------------------------
// The theme piccolo.cfg names (ui_theme), not its colors

RetroUiTheme piccolo_settings_next_ui_theme(Settings* settings)
{
    std::string current = settings_get_text(settings, PICCOLO_UI_THEME);
    uint32_t count = static_cast<uint32_t>(RetroUiTheme::count);
    uint32_t next = 0;
    for (uint32_t t = 0; t < count; t++)
    {
        next = piccolo_ui_theme_id(static_cast<RetroUiTheme>(t)) == current ? (t + 1) % count : next;
    }
    RetroUiTheme theme = static_cast<RetroUiTheme>(next);
    piccolo_settings_apply_ui_palette(settings, retro_ui_theme_palette(theme));
    settings_set(settings, SettingLayer::global, PICCOLO_UI_THEME, piccolo_ui_theme_id(theme).c_str());
    return theme;
}

std::string piccolo_ui_theme_id(RetroUiTheme theme)
{
    switch (theme)
    {
    case RetroUiTheme::blue:
        return "blue";
    case RetroUiTheme::purple:
        return "purple";
    case RetroUiTheme::zsnes:
        return "zsnes";
    case RetroUiTheme::black:
        return "black";
    case RetroUiTheme::gray8:
        return "gray8";
    case RetroUiTheme::red8:
        return "red8";
    case RetroUiTheme::gray16a:
        return "gray16a";
    case RetroUiTheme::gray16b:
        return "gray16b";
    case RetroUiTheme::xenon_white:
        return "xenon_white";
    case RetroUiTheme::acid_black:
        return "acid_black";
    case RetroUiTheme::dolphin_white:
        return "dolphin_white";
    case RetroUiTheme::dolphin_black:
        return "dolphin_black";
    case RetroUiTheme::gray32:
        return "gray32";
    case RetroUiTheme::monolith_black:
        return "monolith_black";
    case RetroUiTheme::black_hd:
        return "black_hd";
    case RetroUiTheme::spice:
        return "spice";
    case RetroUiTheme::count:
        break;
    }
    return "blue";
}

std::string piccolo_ui_theme_file_id(const PiccoloThemeFile* theme)
{
    return "file:" + theme->file;
}

bool piccolo_ui_theme_palette(const char* id, const std::vector<PiccoloThemeFile>* themes, RetroUiPalette* palette)
{
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        if (piccolo_ui_theme_id(static_cast<RetroUiTheme>(t)) == id)
        {
            *palette = *retro_ui_theme_palette(static_cast<RetroUiTheme>(t));
            return true;
        }
    }
    for (size_t i = 0; themes != nullptr && i < themes->size(); i++)
    {
        if (piccolo_ui_theme_file_id(&(*themes)[i]) == id)
        {
            *palette = (*themes)[i].palette;
            return true;
        }
    }
    *palette = *retro_ui_theme_palette(RetroUiTheme::blue);
    return false;
}

// Whether piccolo.cfg itself sets any of the interface's colors, switches or levels.
static bool ui_keys_saved(const Settings* settings)
{
    std::vector<const char*> keys;
    ui_palette_keys(&keys);
    for (size_t i = 0; i < keys.size(); i++)
    {
        if (settings_get_layer(settings, SettingLayer::global, keys[i]) != nullptr)
        {
            return true;
        }
    }
    return false;
}

// The theme the colors piccolo.cfg kept (before ui_theme) are: a built-in
// one (BLUE and PURPLE also as they were before buttons got a face of
// their own: today's), a theme file's, or "" for none.
static std::string kept_colors_theme(const Settings* settings, const std::vector<PiccoloThemeFile>* themes)
{
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        RetroUiTheme theme = static_cast<RetroUiTheme>(t);
        RetroUiPalette before = *retro_ui_theme_palette(theme);
        before.button_face = before.background;
        before.button_bottom = before.background;
        before.button_light = before.background;
        before.button_dark = before.background;
        bool old = (theme == RetroUiTheme::blue || theme == RetroUiTheme::purple) &&
                   piccolo_settings_ui_palette_is(settings, &before);
        if (old || piccolo_settings_ui_palette_is(settings, retro_ui_theme_palette(theme)))
        {
            return piccolo_ui_theme_id(theme);
        }
    }
    for (size_t i = 0; i < themes->size(); i++)
    {
        if (piccolo_settings_ui_palette_is(settings, &(*themes)[i].palette))
        {
            return piccolo_ui_theme_file_id(&(*themes)[i]);
        }
    }
    return std::string();
}

void piccolo_settings_start_ui_theme(Settings* settings, std::vector<PiccoloThemeFile>* themes,
                                     const char* themes_directory)
{
    if (settings_get_layer(settings, SettingLayer::global, PICCOLO_UI_THEME) == nullptr && ui_keys_saved(settings))
    {
        piccolo_settings_complete_ui_theme(settings);
        std::string id = kept_colors_theme(settings, themes);
        const char* saved_name = "SAVED THEME";
        if (id.empty() && themes_directory != nullptr && themes_directory[0] != '\0' &&
            piccolo_themes_save(settings, saved_name, themes_directory, themes))
        {
            for (size_t i = 0; i < themes->size(); i++)
            {
                if ((*themes)[i].custom && (*themes)[i].name == saved_name)
                {
                    id = piccolo_ui_theme_file_id(&(*themes)[i]);
                }
            }
        }
        if (!id.empty())
        {
            settings_set(settings, SettingLayer::global, PICCOLO_UI_THEME, id.c_str());
            SDL_Log("Interface: piccolo.cfg's colors are the theme %s from now on", id.c_str());
        }
    }
    const char* id = settings_get_text(settings, PICCOLO_UI_THEME);
    RetroUiPalette palette = {};
    if (!piccolo_ui_theme_palette(id, themes, &palette))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Interface: no theme %s, using BLUE", id);
    }
    piccolo_settings_apply_ui_palette(settings, &palette);
}

// --- Saving -----------------------------------------------------------------

bool piccolo_settings_save(Settings* settings, const char* path)
{
    Settings kept = *settings;
    std::vector<const char*> keys;
    ui_palette_keys(&keys);
    for (size_t i = 0; i < keys.size(); i++)
    {
        settings_reset(&kept, SettingLayer::global, keys[i]);
    }
    if (!settings_save(&kept, path, "piccolo settings"))
    {
        return false;
    }
    settings->dirty = false;
    return true;
}
