#include "settings_layout.h"

#include <cstring>

#include "piccolo_settings.h"
#include "piccolo_text.h"

// Where the rows being added go.
struct LayoutPlace
{
    std::vector<SettingsLayoutRow>* rows = nullptr;
    SettingsLayoutRow               at;
};

static void begin_page(LayoutPlace* place, const char* page, Str title, uint32_t group_title)
{
    place->at = SettingsLayoutRow{};
    place->at.page = page;
    place->at.page_title = text_id(title);
    place->at.group_title = group_title;
}

static void begin_section(LayoutPlace* place, const char* section, Str title)
{
    place->at.section = section;
    place->at.section_title = text_id(title);
}

static void add_row(LayoutPlace* place, const char* key)
{
    place->at.key = key;
    place->rows->push_back(place->at);
}

static void add_general(LayoutPlace* place, const SettingsLayoutSystem* system)
{
    begin_page(place, "general", Str::tab_general, SETTING_NO_TEXT);
    add_row(place, PICCOLO_LANGUAGE);
    add_row(place, PICCOLO_PAUSE_IN_MENU);
    add_row(place, PICCOLO_PAUSE_ON_FOCUS_LOSS);
    add_row(place, PICCOLO_PAUSE_ON_DISCONNECT);
    add_row(place, PICCOLO_SCREENSAVER_WHEN_PAUSED);
    if (system->game_mode)
    {
        add_row(place, PICCOLO_GAME_MODE);
    }
    add_row(place, PICCOLO_STATISTICS);
    add_row(place, PICCOLO_STATISTICS_POSITION);
    add_row(place, PICCOLO_HUD_SIZE);
    add_row(place, PICCOLO_SCREENSHOT_MODE);
    begin_section(place, "cache", Str::section_cache);
    add_row(place, PICCOLO_CACHE_LIMIT);
    begin_section(place, "rewind", Str::section_rewind);
    add_row(place, PICCOLO_SAVES_SCOPE);
    add_row(place, PICCOLO_SAVESTATE_ON_EXIT);
    add_row(place, PICCOLO_REWIND);
    add_row(place, PICCOLO_REWIND_LENGTH);
    add_row(place, PICCOLO_REWIND_SNAPSHOT_FREQUENCY);
    add_row(place, PICCOLO_REWIND_MEMORY);
    begin_section(place, "logging", Str::section_logging);
    add_row(place, PICCOLO_LOG_LEVEL);
    add_row(place, PICCOLO_CORE_LOG_LEVEL);
    add_row(place, PICCOLO_LOG_TO_FILE);
}

static void add_interface(LayoutPlace* place, const SettingsLayoutSystem* system)
{
    begin_page(place, "interface", Str::tab_interface, SETTING_NO_TEXT);
    add_row(place, PICCOLO_INTERFACE_SIZE);
    add_row(place, PICCOLO_HELP_TEXT_SIZE);
    add_row(place, PICCOLO_UI_MENU_BOXES);
    add_row(place, PICCOLO_UI_SHADOWS);
    add_row(place, PICCOLO_UI_HD_FONT);
    add_row(place, PICCOLO_UI_CORNER_RADIUS);
    add_row(place, PICCOLO_BUTTON_GUIDE);
    if (!system->kms_drm)   // KMS/DRM: always the theme's cursor (main.cpp)
    {
        add_row(place, PICCOLO_UI_THEME_CURSOR);
    }
    add_row(place, PICCOLO_UI_BACKGROUND_TRANSPARENCY);
    begin_section(place, "colors", Str::section_colors);
    for (uint32_t i = 0; i < piccolo_settings_ui_color_count(); i++)
    {
        add_row(place, piccolo_settings_ui_color_key(i));
    }
    add_row(place, PICCOLO_UI_PAD_FILL);
    add_row(place, PICCOLO_UI_PAD_BORDER);
    add_row(place, PICCOLO_UI_PAD_LABELS);
    add_row(place, PICCOLO_UI_PAD_BACKGROUND);
    begin_section(place, "effects", Str::section_effects);
    add_row(place, PICCOLO_SCREEN_EFFECTS);
    add_row(place, PICCOLO_SCREEN_EFFECT_REWIND);
    add_row(place, PICCOLO_SCREEN_EFFECT_FAST_FORWARD);
    add_row(place, PICCOLO_SCREEN_EFFECT_SLOW_MOTION);
    add_row(place, PICCOLO_SCREEN_EFFECT_SCREENSHOT);
}

static void add_video(LayoutPlace* place, const SettingsLayoutSystem* system)
{
    uint32_t video = text_id(Str::tab_video);
    begin_page(place, "picture", Str::tab_picture, video);
    add_row(place, PICCOLO_VIDEO_ASPECT);
    add_row(place, PICCOLO_VIDEO_SCALING);
    add_row(place, PICCOLO_VIDEO_MAX_OFFSCREEN);
    add_row(place, PICCOLO_VIDEO_FILTER);
    add_row(place, PICCOLO_VIDEO_POSITION);
    begin_section(place, "crop", Str::crop_summary);   // PICTURE SETTINGS' crop
    add_row(place, PICCOLO_VIDEO_GEOMETRY);
    add_row(place, PICCOLO_VIDEO_CROP_TOP);
    add_row(place, PICCOLO_VIDEO_CROP_BOTTOM);
    add_row(place, PICCOLO_VIDEO_CROP_LEFT);
    add_row(place, PICCOLO_VIDEO_CROP_RIGHT);

    // DISPLAY: not in the browser, nor on KMS/DRM (always full screen at the
    // display's mode there).
    // SYNC is part of the video mode: its rows in DISPLAY (Andrés, 2026-12-20),
    // after the full screen ones, before WINDOW.
    bool screen = !system->browser && !system->kms_drm;
    begin_page(place, "display", Str::tab_display, video);
    if (screen)
    {
        add_row(place, PICCOLO_DISPLAY_FULLSCREEN);
        add_row(place, PICCOLO_DISPLAY_FULLSCREEN_TYPE);
    }
    add_row(place, PICCOLO_VIDEO_TIMING);
    add_row(place, PICCOLO_VIDEO_CATCH_UP);
    if (screen)
    {
        begin_section(place, "window", Str::section_window);
        add_row(place, PICCOLO_WINDOW_MODE);
        add_row(place, PICCOLO_WINDOW_ASPECT);
        add_row(place, PICCOLO_WINDOW_HEIGHT);
        add_row(place, PICCOLO_WINDOW_SCALE);
        add_row(place, PICCOLO_WINDOW_REMEMBER);
    }
}

static void add_latency(LayoutPlace* place, const SettingsLayoutSystem* system)
{
    begin_page(place, "latency", Str::section_latency, SETTING_NO_TEXT);
    if (!system->browser)   // it paces the presents itself: these mean nothing there
    {
        begin_section(place, "video", Str::tab_video);
        add_row(place, PICCOLO_LATENCY_FRAMES_IN_FLIGHT);
        add_row(place, PICCOLO_LATENCY_WAIT_FOR_PRESENT);
        begin_section(place, "frame_delay", Str::section_frame_delay);
        add_row(place, PICCOLO_LATENCY_FRAME_DELAY_AUTO);
        add_row(place, PICCOLO_LATENCY_FRAME_DELAY_MARGIN);
        add_row(place, PICCOLO_LATENCY_FRAME_DELAY);
    }
    begin_section(place, "audio", Str::section_audio);
    add_row(place, PICCOLO_AUDIO_LATENCY);
    if (system->run_ahead)   // there's no run-ahead yet (Andrés, 2026-12-20)
    {
        begin_section(place, "run_ahead", Str::setting_run_ahead);
        add_row(place, PICCOLO_LATENCY_RUN_AHEAD);
    }
}

static void add_sound(LayoutPlace* place)
{
    begin_page(place, "sound", Str::tab_sound, SETTING_NO_TEXT);
    add_row(place, PICCOLO_AUDIO_DEVICE);
    add_row(place, PICCOLO_AUDIO_VOLUME);
    add_row(place, PICCOLO_AUDIO_MUTE);
    begin_section(place, "advanced", Str::section_advanced);
    add_row(place, PICCOLO_AUDIO_RATE_CONTROL);
    add_row(place, PICCOLO_AUDIO_MAX_DEVIATION);
    add_row(place, PICCOLO_AUDIO_QUALITY);
}

// Its DEVICES stay in the window.
static void add_network(LayoutPlace* place, const SettingsLayoutSystem* system)
{
    begin_page(place, "network", Str::net_title, SETTING_NO_TEXT);
    add_row(place, PICCOLO_NET_ENABLED);
    add_row(place, PICCOLO_NET_NAME);
    add_row(place, PICCOLO_NET_USER_NAME);
    if (!system->browser)   // it has no UDP to listen with
    {
        add_row(place, PICCOLO_NET_PORT);
    }
    begin_section(place, "internet", Str::net_section_internet);
    if (!system->browser)   // always on there: the beacon is its only way
    {
        add_row(place, PICCOLO_NET_INTERNET);
    }
    add_row(place, PICCOLO_NET_BEACON);
    if (!system->browser)   // it has no tray
    {
        begin_page(place, "streaming", Str::tab_streaming, text_id(Str::net_title));
        add_row(place, PICCOLO_MINIMIZE_TO_TRAY);
        add_row(place, PICCOLO_TRAY_MUTE);
        add_row(place, PICCOLO_TRAY_RESTORE);
    }
}

// INPUT's GENERAL and OVERLAY tabs as one page; its devices and bindings stay
// in the window. The touch gamepad is the page's own (web_pad.h): piccolo's
// SHOW, SLIDE GRACE, STYLE and EDIT LAYOUT aren't for it.
static void add_input(LayoutPlace* place)
{
    begin_page(place, "input", Str::input_title, SETTING_NO_TEXT);
    add_row(place, PICCOLO_INPUT_SHARE_PORT1);
    add_row(place, PICCOLO_INPUT_PORTS);
    add_row(place, PICCOLO_INPUT_OSK);
    begin_section(place, "touch_pad", Str::input_section_touch_pad);
    add_row(place, PICCOLO_TOUCH_PAD_OPACITY);
    add_row(place, PICCOLO_TOUCH_PAD_BORDER_OPACITY);
    add_row(place, PICCOLO_TOUCH_PAD_LABEL_OPACITY);
    add_row(place, PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY);
    add_row(place, PICCOLO_TOUCH_PAD_VIBRATE);
    begin_section(place, "timers", Str::input_section_timers);
    add_row(place, PICCOLO_INPUT_HOLD_TIME);
    add_row(place, PICCOLO_INPUT_PRESS_TIME);
    add_row(place, PICCOLO_INPUT_CLOSE_TIME);
}

void settings_layout(const SettingsLayoutSystem* system, std::vector<SettingsLayoutRow>* rows)
{
    rows->clear();
    LayoutPlace place;
    place.rows = rows;
    add_general(&place, system);
    add_interface(&place, system);
    add_video(&place, system);
    add_latency(&place, system);
    add_sound(&place);
    if (system->input)
    {
        add_input(&place);
    }
    if (system->network)
    {
        add_network(&place, system);
    }
}

// PICTURE SETTINGS' rows work under COLOR, its crop under GEOMETRY.
static const char* image_switch(const char* key)
{
    static const char* const CROP_KEYS[] = {PICCOLO_VIDEO_CROP_TOP, PICCOLO_VIDEO_CROP_BOTTOM, PICCOLO_VIDEO_CROP_LEFT,
                                            PICCOLO_VIDEO_CROP_RIGHT};
    for (size_t i = 0; i < sizeof(CROP_KEYS) / sizeof(CROP_KEYS[0]); i++)
    {
        if (std::strcmp(CROP_KEYS[i], key) == 0)
        {
            return PICCOLO_VIDEO_GEOMETRY;
        }
    }
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        if (std::strcmp(PICCOLO_PASS0_CONTROLS[i].key, key) == 0)
        {
            return PICCOLO_IMAGE_COLOR;
        }
    }
    bool profile = std::strcmp(key, PICCOLO_IMAGE_COLOR_PROFILE) == 0 || std::strcmp(key, PICCOLO_IMAGE_PROFILE_STRENGTH) == 0;
    return profile ? PICCOLO_IMAGE_COLOR : nullptr;
}

bool settings_layout_usable(const Settings* settings, SettingLayer layer, const char* key)
{
    const char* needs = image_switch(key);   // the switch it works under
    if (std::strcmp(key, PICCOLO_AUDIO_MAX_DEVIATION) == 0)
    {
        needs = PICCOLO_AUDIO_RATE_CONTROL;
    }
    else if (std::strcmp(key, PICCOLO_SCREEN_EFFECT_REWIND) == 0 || std::strcmp(key, PICCOLO_SCREEN_EFFECT_FAST_FORWARD) == 0 ||
             std::strcmp(key, PICCOLO_SCREEN_EFFECT_SLOW_MOTION) == 0 || std::strcmp(key, PICCOLO_SCREEN_EFFECT_SCREENSHOT) == 0)
    {
        needs = PICCOLO_SCREEN_EFFECTS;
    }
    else if (std::strcmp(key, PICCOLO_TRAY_MUTE) == 0 || std::strcmp(key, PICCOLO_TRAY_RESTORE) == 0)
    {
        needs = PICCOLO_MINIMIZE_TO_TRAY;
    }
    if (needs == nullptr)
    {
        return true;
    }
    const char* value = settings_get_at(settings, layer, needs, nullptr);
    return value != nullptr && std::strcmp(value, "true") == 0;
}

bool settings_layout_shown(const Settings* settings, const char* key)
{
    if (std::strcmp(key, PICCOLO_STATISTICS_POSITION) == 0)
    {
        return piccolo_settings_statistics(settings) != PICCOLO_STATISTICS_OFF;
    }
    return true;
}
