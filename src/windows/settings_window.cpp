#include "settings_window.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "game_mode.h"
#include "libretro_host.h"   // LIBRETRO_PATH_MAX

#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_window.h"   // piccolo_window_kms_drm
#include "platform.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "input_window.h"   // INPUT_WINDOW_PAGES
#include "settings_layout.h"
#include "settings_rail.h"
#include "settings_ui.h"
#include "settings_view.h"
#include "ui_toolkit.h"

// --- State: opening the window, what it shows -------------------------------

void settings_window_open(SettingsWindow* window, SettingsPage page)
{
    window->open = true;
    window->page = page;
    window->page_requested = true;
}

void settings_window_update(SettingsWindow* window)
{
    if (!window->image_open)
    {
        window->image = AdjustPanel{};
    }
}

// A boolean setting as it resolves at `scope` ("true").
static bool true_at_scope(const Settings* settings, SettingLayer scope, const char* key)
{
    const char* value = settings_get_at(settings, scope, key, nullptr);
    return value != nullptr && std::strcmp(value, "true") == 0;
}

void settings_window_state(SettingsWindowState* state, SettingLayer* scope_now, const Settings* settings,
                           const Localization* strings, const AppPaths* paths, const char* core_name,
                           const char* game_name, const SettingsWindowNotes* notes,
                           const std::vector<PiccoloThemeFile>* themes,
                           const NetWindowState* network)
{
    SettingLayer scope = *scope_now;
    state->scope = scope_now;
    state->settings = settings;
    state->strings = strings;
    state->core_name = core_name;
    state->game_name = game_name;
    state->notes = *notes;
    state->folder_hints[0] = paths->cores.c_str();
    state->folder_hints[1] = paths->system.c_str();
    state->folder_hints[2] = paths->saves.c_str();
    state->folder_hints[3] = paths->states.c_str();
    state->folder_hints[4] = paths->screenshots.c_str();
    state->game_folder_count = 0;
    state->game_folder_free = PICCOLO_GAME_FOLDER_MAX;
    for (uint32_t slot = 0; slot < PICCOLO_GAME_FOLDER_MAX; slot++)
    {
        const char* folder = settings_get_text(settings, PICCOLO_PATH_GAMES[slot]);
        if (folder[0] == '\0')
        {
            if (state->game_folder_free == PICCOLO_GAME_FOLDER_MAX)
            {
                state->game_folder_free = slot;
            }
            continue;   // a gap: skipped, as piccolo_settings_game_folders does
        }
        state->game_folders[state->game_folder_count] = folder;
        state->game_folder_slots[state->game_folder_count] = slot;
        state->game_folder_count++;
    }
    state->game_mode_supported = game_mode_supported();
    state->window_fixed = settings_get_enum(settings, PICCOLO_WINDOW_MODE) == PICCOLO_WINDOW_FIXED;
    state->latency_preset = piccolo_settings_latency_preset(settings, scope);
    state->frame_delay_usable = true_at_scope(settings, scope, PICCOLO_LATENCY_WAIT_FOR_PRESENT);
    state->frame_delay_auto = true_at_scope(settings, scope, PICCOLO_LATENCY_FRAME_DELAY_AUTO);
    state->themes = themes;
    bool has_core = core_name[0] != '\0';
    image_window_state(&state->image, settings, strings, scope, has_core, has_core && game_name[0] != '\0');
    state->image.has_folder = !settings->folder_section.empty();
    state->network = network;
}

// --- Drawing: GENERAL -------------------------------------------------------

// The game folders, inside FOLDERS (Andrés, 2026-12-15: no section of their
// own): one row per folder, GAME FOLDER - FOLDER 1, 2..., then "+". Clicking
// a row's field or "+" asks piccolo for CHOOSE FOLDER (action->choose_folder);
// "-" removes the row (settings_window_apply). Global only, like the other
// folders (greyed out in other scopes).
static void draw_game_folders(const SettingsUiContext* ui, const SettingsWindowState* state, SettingsWindowAction* action)
{
    bool global = ui->scope == SettingLayer::global;
    retro_ui_begin_disabled(!global);
    uint32_t set = state->game_folder_count;
    // The field up to "-" at the right edge, lined up with the setting rows.
    int32_t remove = -1;
    for (uint32_t i = 0; i < set; i++)
    {
        char label[96] = {};
        std::snprintf(label, sizeof(label), piccolo_text(ui->strings, Str::setting_path_games_numbered),
                      static_cast<unsigned>(i + 1));
        RetroUiRow row = {};
        row.id = PICCOLO_PATH_GAMES[state->game_folder_slots[i]];
        row.label = label;
        row.help = piccolo_text(ui->strings, Str::setting_path_games_help);
        row.label_width = settings_ui_value_column(ui);   // (no boxes: their room too)
        row.end_button = "-";
        row.end_button_help = piccolo_text(ui->strings, Str::game_folder_remove_help);
        retro_ui_row_begin(&row);
        if (retro_ui_picker_field("value", nullptr, state->game_folders[i],
                                  piccolo_text(ui->strings, Str::game_folder_choose_help)))
        {
            action->choose_folder = PICCOLO_PATH_GAMES[state->game_folder_slots[i]];
        }
        if (retro_ui_row_end(&row))
        {
            remove = static_cast<int32_t>(state->game_folder_slots[i]);
        }
    }
    if (remove >= 0)
    {
        action->remove_game_folder = true;
        action->game_folder = static_cast<uint32_t>(remove);
    }
    // An empty list says so, and the button says what it adds (Andrés,
    // 2026-12-17: "si game folders esta vacio no puedes ni saber que puedes
    // agregar carpetas").
    if (set == 0)
    {
        retro_ui_dim_text(piccolo_text(ui->strings, Str::game_folders_none), nullptr);
    }
    RetroUiRow add = {};
    add.id = "add_game_folder";
    retro_ui_row_begin(&add);
    settings_ui_to_value_column(ui);
    retro_ui_begin_disabled(set >= PICCOLO_GAME_FOLDER_MAX);
    if (retro_ui_button(piccolo_text(ui->strings, Str::game_folder_add)))
    {
        action->choose_folder = PICCOLO_PATH_GAMES[state->game_folder_free];
    }
    retro_ui_end_disabled();
    retro_ui_item_tooltip(piccolo_text(ui->strings, Str::game_folder_add_help));
    retro_ui_row_end(&add);
    retro_ui_end_disabled();
    if (!global)
    {
        retro_ui_disabled_item_tooltip(piccolo_text(ui->strings, Str::global_only_help));
    }
}

// SAVING, folded at first (was SAVE STATES, and REWIND before): SAVE STATE ON
// EXIT, then REWIND; what's built next for states and rewind goes here too
// (Andrés, 2026-12-17). What runs now is the note after REWIND MODE's label
// (Andrés, 2026-12-20: as GAME MODE · ACTIVE).
static void draw_rewind(const SettingsUiContext* ui, const SettingsWindowState* state, SettingsWindowAction* action)
{
    if (!settings_ui_section("rewind", piccolo_text(ui->strings, Str::section_rewind), nullptr, false))
    {
        return;
    }
    settings_ui_row(ui, PICCOLO_SAVESTATE_ON_EXIT, nullptr);
    settings_ui_row_with_note(ui, PICCOLO_REWIND, state->notes.rewind_note, piccolo_text(ui->strings, Str::rewind_note_help));
    settings_ui_row(ui, PICCOLO_REWIND_LENGTH, nullptr);
    settings_ui_row(ui, PICCOLO_REWIND_SNAPSHOT_FREQUENCY, nullptr);
    settings_ui_row_with_note(ui, PICCOLO_REWIND_MEMORY, state->notes.rewind_memory, nullptr);   // what AUTO is
    if (state->notes.rewind_can_measure && !settings_ui_unseen())
    {
        settings_ui_to_value_column(ui);
        if (retro_ui_button(piccolo_text(ui->strings, Str::rewind_measure_again)))
        {
            action->rewind_measure_again = true;
        }
        retro_ui_item_tooltip(piccolo_text(ui->strings, Str::rewind_measure_again_help));
    }
}

static void draw_general(const SettingsUiContext* ui, const SettingsWindowState* state, SettingsWindowAction* action)
{
    settings_ui_row(ui, PICCOLO_LANGUAGE, nullptr);
    settings_ui_row(ui, PICCOLO_PAUSE_IN_MENU, nullptr);
    settings_ui_row(ui, PICCOLO_PAUSE_ON_FOCUS_LOSS, nullptr);
    settings_ui_row(ui, PICCOLO_PAUSE_ON_DISCONNECT, nullptr);
    settings_ui_row(ui, PICCOLO_SCREENSAVER_WHEN_PAUSED, nullptr);
    if (state->game_mode_supported)   // Linux only: nothing to turn on elsewhere
    {
        settings_ui_row_with_note(ui, PICCOLO_GAME_MODE, state->notes.game_mode, nullptr);
    }
    settings_ui_row(ui, PICCOLO_STATISTICS, nullptr);
    if (piccolo_settings_statistics(ui->settings) != PICCOLO_STATISTICS_OFF)
    {
        settings_ui_row(ui, PICCOLO_STATISTICS_POSITION, nullptr);   // only while there is something to place
    }
    settings_ui_row(ui, PICCOLO_SCREENSHOT_MODE, nullptr);
    // FOLDERS, then SAVING, then LOGGING (Andrés, 2026-12-20).
    // FOLDERS: rarely changed, closed until opened (open while there's no
    // game folder: where to add one shows). A click on a field opens CHOOSE
    // FOLDER (piccolo); RESET goes back to the default shown. GAME FOLDERS
    // inside it, under their own title.
    if (settings_ui_section("folders", piccolo_text(ui->strings, Str::section_folders), nullptr, state->game_folder_count == 0))
    {
        const char* keys[SETTINGS_FOLDER_COUNT] = {PICCOLO_PATH_CORES, PICCOLO_PATH_SYSTEM, PICCOLO_PATH_SAVES,
                                                   PICCOLO_PATH_STATES, PICCOLO_PATH_SCREENSHOTS};
        // No CORES row where cores load only from the app's private storage
        // (app_files.cpp ignores the setting). The browser: no CORES or SYSTEM
        // rows either (the core is linked in).
        uint32_t first = 0;
        if (PICCOLO_BROWSER)
        {
            first = 2;
        }
        else if (PICCOLO_CORES_ONLY_IN_APP_STORAGE)
        {
            first = 1;
        }
        for (uint32_t i = first; i < SETTINGS_FOLDER_COUNT; i++)
        {
            if (settings_ui_folder_row(ui, keys[i], state->folder_hints[i]))
            {
                action->choose_folder = keys[i];
            }
        }
        if (!settings_ui_unseen())   // global only, no RESET: nothing for RESET ALL
        {
            retro_ui_separator_text(piccolo_text(ui->strings, Str::section_game_folders));
            draw_game_folders(ui, state, action);
            retro_ui_dim_text(piccolo_text(ui->strings, Str::folders_next_game), nullptr);
        }
    }
    draw_rewind(ui, state, action);
    // LOGGING (Andrés, 2026-12-16): closed until opened, at the end.
    if (settings_ui_section("logging", piccolo_text(ui->strings, Str::section_logging), nullptr, false))
    {
        settings_ui_row(ui, PICCOLO_LOG_LEVEL, nullptr);
        settings_ui_row(ui, PICCOLO_CORE_LOG_LEVEL, nullptr);
        settings_ui_row(ui, PICCOLO_LOG_TO_FILE, nullptr);
    }
}

// --- Drawing: VIDEO ---------------------------------------------------------

static void draw_picture(const SettingsUiContext* ui)
{
    settings_ui_row(ui, PICCOLO_VIDEO_ASPECT, nullptr);
    settings_ui_row(ui, PICCOLO_VIDEO_SCALING, nullptr);
    settings_ui_row(ui, PICCOLO_VIDEO_MAX_OFFSCREEN, nullptr);
    settings_ui_row(ui, PICCOLO_VIDEO_FILTER, nullptr);
    // The shader preset is in CORE CONFIGURATION (SHADER), next to the game.
    settings_ui_row(ui, PICCOLO_VIDEO_POSITION, nullptr);

    // PICTURE SETTINGS (the crop, the color, the geometry) opens from QUICK MENU >
    // PICTURE only, with the game on screen (Andrés, 2026-12-17).
}

// DISPLAY: full screen, then SYNC's rows (part of the video mode, Andrés,
// 2026-12-20), then WINDOW. The same rows as settings_layout.cpp's.
static void draw_display(const SettingsUiContext* ui, const SettingsWindowState* state)
{
    if (state->screen_rows)
    {
        // A phone is always full screen, no window: only the size it's drawn
        // at (STANDARD or NATIVE PANEL, when the panel's size and Android's
        // differ: display_screen_rows).
        if (!PICCOLO_MOBILE)
        {
            settings_ui_row(ui, PICCOLO_DISPLAY_FULLSCREEN, nullptr);
        }
        settings_ui_row(ui, PICCOLO_DISPLAY_FULLSCREEN_TYPE, nullptr);
    }
    settings_ui_row(ui, PICCOLO_VIDEO_TIMING, nullptr);
    settings_ui_row(ui, PICCOLO_VIDEO_CATCH_UP, nullptr);
    if (PICCOLO_MOBILE || !state->screen_rows)
    {
        return;
    }
    // WINDOW: open at first, else the page looks empty (Andrés, 2026-12-20).
    if (!settings_ui_section("window", piccolo_text(ui->strings, Str::section_window), nullptr, true))
    {
        return;
    }
    settings_ui_row(ui, PICCOLO_WINDOW_MODE, nullptr);
    if (state->window_fixed)
    {
        settings_ui_row(ui, PICCOLO_WINDOW_ASPECT, nullptr);
        settings_ui_row(ui, PICCOLO_WINDOW_HEIGHT, nullptr);
    }
    else
    {
        settings_ui_row(ui, PICCOLO_WINDOW_SCALE, nullptr);
    }
    if (!settings_ui_unseen())
    {
        retro_ui_dim_text(state->notes.window_size, nullptr);
    }
    settings_ui_row(ui, PICCOLO_WINDOW_REMEMBER, nullptr);
}

// PRESET: sets the four latency settings below at the edited scope. Not a
// setting itself: it shows the preset the values match, or CUSTOM.
static void draw_latency_preset(const SettingsUiContext* ui, const SettingsWindowState* state,
                                SettingsWindowAction* action)
{
    uint32_t current = state->latency_preset;
    RetroUiRow row = {};
    row.id = "latency_preset";
    row.label = piccolo_text(ui->strings, Str::latency_preset);
    row.help = piccolo_text(ui->strings, Str::latency_preset_help);
    row.label_width = ui->label_width;
    // Its C F G boxes: a layer's letter when it holds any of the four; a click
    // clears the four there (Andrés, 2026-12-17).
    constexpr int KEY_COUNT = 4;
    static const char* const KEYS[KEY_COUNT] = {PICCOLO_LATENCY_FRAMES_IN_FLIGHT, PICCOLO_LATENCY_WAIT_FOR_PRESENT,
                                                PICCOLO_LATENCY_FRAME_DELAY, PICCOLO_LATENCY_FRAME_DELAY_AUTO};
    static const SettingLayer LAYERS[3] = {SettingLayer::core, SettingLayer::folder, SettingLayer::game};
    SettingRowState layers = {};
    layers.overridable = true;
    for (int l = 0; l < 3; l++)
    {
        for (int k = 0; k < KEY_COUNT; k++)
        {
            layers.layer_set[l] = layers.layer_set[l] || settings_get_layer(ui->settings, LAYERS[l], KEYS[k]) != nullptr;
        }
    }
    settings_ui_marker_boxes(ui->strings, &layers, &row);
    retro_ui_row_begin(&row);
    SettingLayer cleared = SettingLayer::defaults;
    if (settings_ui_box_cleared(&cleared) && ui->edit != nullptr)
    {
        for (int k = 0; k < KEY_COUNT; k++)
        {
            settings_ui_edit_reset(ui->edit, cleared, KEYS[k]);
        }
    }
    if (retro_ui_begin_choice("preset", piccolo_text(ui->strings, piccolo_settings_latency_preset_name(current))))
    {
        for (uint32_t i = 0; i < PICCOLO_LATENCY_PRESET_COUNT; i++)
        {
            // The preset shown, picked again, sets its values again.
            if (retro_ui_choice_item_repick(i, piccolo_text(ui->strings, piccolo_settings_latency_preset_name(i)),
                                            i == current))
            {
                action->set_latency_preset = true;
                action->latency_preset = i;
                action->latency_scope = ui->scope;
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_row_end(&row);
}

// --- Drawing: LATENCY -------------------------------------------------------

static void draw_frame_delay(const SettingsUiContext* ui, const SettingsWindowState* state, SettingsWindowAction* action)
{
    if (!settings_ui_section("frame_delay", piccolo_text(ui->strings, Str::section_frame_delay), nullptr, true))
    {
        return;
    }
    bool seen = !settings_ui_unseen();   // RESET ALL in it folded: its rows only
    // Frame delay only helps after waiting for present (see frame_delay() in
    // app_picture.cpp): greyed out without it, the stored values kept.
    bool usable = state->frame_delay_usable;
    bool is_automatic = state->frame_delay_auto;
    retro_ui_begin_disabled(!usable);
    settings_ui_row(ui, PICCOLO_LATENCY_FRAME_DELAY_AUTO, nullptr);
    if (!usable && seen)
    {
        retro_ui_disabled_item_tooltip(piccolo_text(ui->strings, Str::frame_delay_needs_wait));
    }
    // AUTO's margin, or the delay by hand: the one not in use is greyed out, its value kept.
    retro_ui_begin_disabled(!is_automatic);
    settings_ui_row(ui, PICCOLO_LATENCY_FRAME_DELAY_MARGIN, nullptr);
    retro_ui_end_disabled();
    // With AUTO it shows AUTO's delay now, greyed out (no note: the field says it).
    retro_ui_begin_disabled(is_automatic);
    if (usable && is_automatic && state->notes.frame_delay_auto_ms >= 0)
    {
        settings_ui_row_showing(ui, PICCOLO_LATENCY_FRAME_DELAY, state->notes.frame_delay_auto_ms);
    }
    else
    {
        settings_ui_row(ui, PICCOLO_LATENCY_FRAME_DELAY, nullptr);
    }
    retro_ui_end_disabled();
    retro_ui_end_disabled();
    if (!seen)
    {
        return;
    }
    // Always there, greyed out while AUTO has nothing to search (Andrés,
    // 2026-12-19), in the controls' column (Andrés, 2026-12-20).
    settings_ui_to_value_column(ui);
    retro_ui_begin_disabled(!usable || !is_automatic || !state->notes.frame_delay_can_search);
    if (retro_ui_id_button("search_delay", piccolo_text(ui->strings, Str::frame_delay_optimize)))
    {
        action->search_frame_delay = true;
    }
    retro_ui_item_tooltip(piccolo_text(ui->strings, Str::frame_delay_optimize_help));
    retro_ui_end_disabled();
}

// Everything between a button and what's seen and heard, in one page
// (Andrés, 2026-12-20; it was part of SYNC and of SOUND). The same rows as
// settings_layout.cpp's.
static void draw_latency(const SettingsUiContext* ui, const SettingsWindowState* state, SettingsWindowAction* action)
{
    if (!PICCOLO_BROWSER)
    {
        // The browser paces presents itself and never waits: frames in
        // flight, waiting for present and frame delay mean nothing there.
        draw_latency_preset(ui, state, action);
        if (settings_ui_section("video", piccolo_text(ui->strings, Str::tab_video), nullptr, true))
        {
            settings_ui_row(ui, PICCOLO_LATENCY_FRAMES_IN_FLIGHT, nullptr);
            settings_ui_row(ui, PICCOLO_LATENCY_WAIT_FOR_PRESENT, nullptr);
            if (!settings_ui_unseen() && state->frame_delay_usable)   // (it says how WAIT FOR PRESENT waits)
            {
                retro_ui_dim_text_wrapped_at(state->notes.present_wait, 0.0f);
            }
        }
        draw_frame_delay(ui, state, action);
    }
    if (settings_ui_section("audio", piccolo_text(ui->strings, Str::section_audio), nullptr, true))
    {
        settings_ui_row(ui, PICCOLO_AUDIO_LATENCY, nullptr);
        if (!settings_ui_unseen())
        {
            retro_ui_dim_text(state->notes.audio_latency, nullptr);
        }
    }
    // There's no run-ahead yet: only with MENU > DEBUG > EXPERIMENTAL FEATURES (Andrés, 2026-12-20).
    if (settings_get_bool(ui->settings, PICCOLO_EXPERIMENTAL_FEATURES) &&
        settings_ui_section("run_ahead", piccolo_text(ui->strings, Str::setting_run_ahead), nullptr, true))
    {
        settings_ui_row(ui, PICCOLO_LATENCY_RUN_AHEAD, nullptr);
        if (!settings_ui_unseen())
        {
            retro_ui_dim_text(state->notes.run_ahead, nullptr);
        }
    }
}

// --- Drawing: SOUND ---------------------------------------------------------

static void draw_sound(const SettingsUiContext* ui, const SettingsWindowState* state)
{
    settings_ui_text_choice_row(ui, PICCOLO_AUDIO_DEVICE, state->notes.audio_devices, state->notes.audio_device_count,
                                piccolo_text(ui->strings, Str::audio_device_default),
                                piccolo_text(ui->strings, Str::audio_device_missing));
    settings_ui_row(ui, PICCOLO_AUDIO_VOLUME, nullptr);
    settings_ui_row(ui, PICCOLO_AUDIO_MUTE, nullptr);

    // ADVANCED: open at first (Andrés, 2026-12-20).
    if (!settings_ui_section("advanced", piccolo_text(ui->strings, Str::section_advanced), nullptr, true))
    {
        return;
    }
    settings_ui_row(ui, PICCOLO_AUDIO_RATE_CONTROL, nullptr);
    // The limit only matters with rate control on: greyed out without it, the stored value kept.
    retro_ui_begin_disabled(!settings_layout_usable(ui->settings, ui->scope, PICCOLO_AUDIO_MAX_DEVIATION));
    settings_ui_row(ui, PICCOLO_AUDIO_MAX_DEVIATION, nullptr);
    retro_ui_end_disabled();
    settings_ui_row(ui, PICCOLO_AUDIO_QUALITY, nullptr);
}

// --- Drawing: the themes ----------------------------------------------------

// A theme row: its label lined up with the setting rows, its list after it.
static RetroUiRow theme_row(const SettingsUiContext* ui, const char* id, Str label, Str help)
{
    RetroUiRow row = {};
    row.id = id;
    row.label = piccolo_text(ui->strings, label);
    row.help = piccolo_text(ui->strings, help);
    row.label_width = settings_ui_value_column(ui);   // (no boxes: their room too)
    return row;
}

// The next theme listed shows its key colors before its name (every list of themes).
static void theme_swatches(const RetroUiPalette* palette)
{
    uint32_t colors[RETRO_UI_SWATCHES] = {};
    retro_ui_palette_swatches(palette, colors);
    retro_ui_next_choice_swatches(colors, RETRO_UI_SWATCHES);
}

// THEME and CUSTOM THEME (ui_themes.h). The interface is global only.
static void draw_theme_preset(SettingsWindow* window, const SettingsUiContext* ui,
                              const std::vector<PiccoloThemeFile>* files, SettingsWindowAction* action)
{
    const Localization* strings = ui->strings;
    UiThemeLists lists;
    ui_themes_list(ui->settings, strings, files, &window->theme, &lists);
    const char* custom_label = piccolo_text(strings, Str::preset_custom);
    bool global = ui->scope == SettingLayer::global;
    retro_ui_push_id("ui_theme");
    retro_ui_begin_disabled(!global);

    // A theme picked again applies its colors again (they may have been changed since).
    RetroUiRow row = theme_row(ui, "theme", Str::ui_theme, Str::ui_theme_help);
    retro_ui_row_begin(&row);
    if (retro_ui_begin_choice("theme", lists.theme_shown))
    {
        for (size_t i = 0; i < lists.shipped.size(); i++)
        {
            theme_swatches(lists.shipped[i].palette);
            if (retro_ui_choice_item_repick(static_cast<uint32_t>(i), lists.shipped[i].shown.c_str(),
                                            !lists.on_custom && static_cast<int32_t>(i) == lists.shipped_current))
            {
                action->set_palette = true;
                action->palette = *lists.shipped[i].palette;
                action->theme_id = lists.shipped[i].id;
                window->theme.name = lists.shipped[i].name;
                window->theme.custom = false;
            }
        }
        if (retro_ui_choice_item_repick(static_cast<uint32_t>(lists.shipped.size()), custom_label, lists.on_custom))
        {
            window->theme.custom = true;   // the colors stay; CUSTOM THEME picks one
        }
        retro_ui_end_choice();
    }
    retro_ui_row_end(&row);

    row = theme_row(ui, "custom_theme", Str::ui_custom_theme, Str::ui_custom_theme_help);
    retro_ui_row_begin(&row);
    retro_ui_begin_disabled(!lists.on_custom || lists.custom.empty());
    if (retro_ui_begin_choice("custom_theme", lists.custom_shown))
    {
        for (size_t i = 0; i < lists.custom.size(); i++)
        {
            theme_swatches(lists.custom[i].palette);
            if (retro_ui_choice_item_repick(static_cast<uint32_t>(i), lists.custom[i].shown.c_str(),
                                            static_cast<int32_t>(i) == lists.custom_current))
            {
                action->set_palette = true;
                action->palette = *lists.custom[i].palette;
                action->theme_id = lists.custom[i].id;
                window->theme.name = lists.custom[i].name;
                window->theme.custom = true;
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_end_disabled();
    retro_ui_row_end(&row);

    retro_ui_end_disabled();
    if (!global)
    {
        retro_ui_disabled_item_tooltip(piccolo_text(strings, Str::global_only_help));
    }
    retro_ui_pop_id();
}

// SAVE THEME...: a button under CUSTOM THEME, then a popup: THEME picks
// which of the user's own themes to replace, or NEW, which asks for a NAME.
// SAVE leaves the name in action->save_theme_name for piccolo to write the
// file (a custom theme: it never replaces a shipped one).
static void draw_save_theme(SettingsWindow* window, const SettingsUiContext* ui, const std::vector<PiccoloThemeFile>* files,
                            SettingsWindowAction* action)
{
    const Localization* strings = ui->strings;
    bool global = ui->scope == SettingLayer::global;

    // The user's own themes, sorted by name, and each one's colors.
    std::vector<std::string> custom;
    std::vector<const RetroUiPalette*> custom_palettes;
    for (size_t i = 0; files != nullptr && i < files->size(); i++)
    {
        if ((*files)[i].custom)
        {
            custom.push_back((*files)[i].name);
        }
    }
    std::sort(custom.begin(), custom.end());
    for (size_t c = 0; c < custom.size(); c++)
    {
        const RetroUiPalette* palette = nullptr;
        for (size_t i = 0; palette == nullptr && i < files->size(); i++)
        {
            palette = (*files)[i].custom && (*files)[i].name == custom[c] ? &(*files)[i].palette : nullptr;
        }
        custom_palettes.push_back(palette);
    }

    retro_ui_push_id("ui_theme_save");
    settings_ui_to_value_column(ui);   // under the lists of THEME and CUSTOM THEME
    retro_ui_begin_disabled(!global);
    if (retro_ui_button(piccolo_text(strings, Str::ui_theme_save)))
    {
        window->save_theme_open = true;
        window->save_theme_name[0] = '\0';
        // Start on the custom theme in use, else NEW.
        window->save_theme_target.clear();
        for (size_t i = 0; window->theme.custom && i < custom.size(); i++)
        {
            if (custom[i] == window->theme.name)
            {
                window->save_theme_target = custom[i];
            }
        }
    }
    retro_ui_end_disabled();
    retro_ui_item_tooltip(piccolo_text(strings, Str::ui_theme_save_help));

    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    // One size, tall enough for everything it may show: the title, THEME,
    // NAME, the REPLACES line and the buttons.
    float chrome_width = 0.0f;
    float chrome_height = 0.0f;
    retro_ui_window_chrome(&chrome_width, &chrome_height);
    float height = chrome_height + retro_ui_line_step() * 4.5f;   // half a row to spare for the edges
    RetroUiModal modal = {};
    modal.id = "save_theme";
    modal.title = piccolo_text(strings, Str::ui_theme_save_title);
    modal.width = static_cast<float>(static_cast<int>(screen_width * 0.4f));
    modal.height = static_cast<float>(static_cast<int>(height));
    if (retro_ui_begin_modal(&modal, window->save_theme_open))
    {
        if (retro_ui_modal_escape_pressed())
        {
            window->save_theme_open = false;   // (a pad's CANCEL sends Escape while a popup is up)
        }
        // A target that is gone (deleted from the folder) is NEW again.
        bool target_found = window->save_theme_target.empty();
        for (size_t i = 0; i < custom.size(); i++)
        {
            target_found = target_found || custom[i] == window->save_theme_target;
        }
        if (!target_found)
        {
            window->save_theme_target.clear();
        }
        bool is_new = window->save_theme_target.empty();
        const char* new_label = piccolo_text(strings, Str::ui_theme_save_new);
        const char* theme_label = piccolo_text(strings, Str::ui_theme);
        const char* name_label = piccolo_text(strings, Str::ui_theme_save_name);
        float label_width =
            retro_ui_label_column_width(std::max(retro_ui_text_width(theme_label), retro_ui_text_width(name_label)));

        retro_ui_label(theme_label);
        retro_ui_same_line_at(label_width);
        if (retro_ui_begin_choice("target", is_new ? new_label : window->save_theme_target.c_str()))
        {
            // NEW first (index 0), then the user's themes.
            if (retro_ui_choice_item(0, new_label, is_new))
            {
                window->save_theme_target.clear();
            }
            for (size_t i = 0; i < custom.size(); i++)
            {
                theme_swatches(custom_palettes[i]);
                if (retro_ui_choice_item(static_cast<uint32_t>(i + 1), custom[i].c_str(),
                                         custom[i] == window->save_theme_target))
                {
                    window->save_theme_target = custom[i];
                }
            }
            retro_ui_end_choice();
        }
        is_new = window->save_theme_target.empty();

        std::string name = window->save_theme_target;
        bool enter = false;
        if (is_new)
        {
            retro_ui_label(name_label);
            retro_ui_same_line_at(label_width);
            RetroUiEditField field = {};
            field.uppercase = true;
            field.focus = retro_ui_window_appearing();   // typing starts at once
            enter = retro_ui_edit_field("name", window->save_theme_name, sizeof(window->save_theme_name), &field);
            // The name without spaces around it.
            name = window->save_theme_name;
            size_t first = name.find_first_not_of(' ');
            size_t last = name.find_last_not_of(' ');
            name = first != std::string::npos ? name.substr(first, last - first + 1) : std::string();
        }
        bool replaces = !is_new;
        for (size_t i = 0; i < custom.size(); i++)
        {
            replaces = replaces || name == custom[i];
        }
        if (replaces)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::ui_theme_save_replaces), nullptr);
        }

        bool can_save = !name.empty();
        bool save = false;
        bool cancel = false;
        if (retro_ui_page_mode())
        {
            RetroUiModalButton buttons[2] = {};
            buttons[0].id = "save";
            buttons[0].label = piccolo_text(strings, Str::ui_theme_save_button);
            buttons[0].enabled = can_save;
            buttons[1].id = "cancel";
            buttons[1].label = piccolo_text(strings, Str::map_cancel);
            int32_t pressed = retro_ui_modal_buttons(buttons, 2);
            save = pressed == 0;
            cancel = pressed == 1;
        }
        else
        {
            retro_ui_begin_disabled(!can_save);
            save = retro_ui_button(piccolo_text(strings, Str::ui_theme_save_button));
            retro_ui_end_disabled();
            retro_ui_same_line();
            cancel = retro_ui_button(piccolo_text(strings, Str::map_cancel));
        }
        if ((save || enter) && can_save)
        {
            action->save_theme = true;
            action->save_theme_name = name;
            window->save_theme_open = false;
        }
        if (cancel)
        {
            window->save_theme_open = false;
        }
        if (!window->save_theme_open)
        {
            retro_ui_close_modal();
        }
        retro_ui_end_modal();
    }
    retro_ui_pop_id();
}

// --- Drawing: INTERFACE -----------------------------------------------------

// A row whose choices are named by the scale each step gives.
static void size_steps_row(const SettingsUiContext* global, const SizeStepLabels* labels, const char* key)
{
    SettingsUiContext steps = *global;
    const char* names[SIZE_STEPS] = {};
    if (labels != nullptr)
    {
        for (uint32_t i = 0; i < SIZE_STEPS; i++)
        {
            names[i] = labels->text[i];
        }
        steps.labels = names;
        steps.labels_as = labels->as;
    }
    steps.labels_key = key;
    settings_ui_row(&steps, key, nullptr);
}

// The interface settings are global only, so this tab edits the global
// layer whatever the scope (on a core or game scope everything here would
// be disabled).
static void draw_interface(SettingsWindow* window, const SettingsUiContext* context, const SettingsWindowState* state,
                           SettingsWindowAction* action)
{
    SettingsUiContext global = *context;
    global.scope = SettingLayer::global;
    const char* sizes[UI_SIZE_STEPS] = {};
    if (state->ui_size != nullptr)
    {
        for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
        {
            sizes[i] = state->ui_size->text[i];
        }
        global.labels_key = PICCOLO_INTERFACE_SIZE;
        global.labels = sizes;
        global.labels_as = state->ui_size->as;   // (the clamp's repeats listed once)
    }
    const SettingsUiContext* ui = &global;
    settings_ui_row(ui, PICCOLO_INTERFACE_SIZE, nullptr);
    // HUD SIZE and UI HELP SIZE by the scale each step gives (UI SIZE's metric).
    size_steps_row(&global, state->size_steps, PICCOLO_HUD_SIZE);
    size_steps_row(&global, state->help_steps, PICCOLO_HELP_TEXT_SIZE);
    draw_theme_preset(window, ui, state->themes, action);
    draw_save_theme(window, ui, state->themes, action);
    settings_ui_row(ui, PICCOLO_UI_MENU_BOXES, nullptr);
    settings_ui_row(ui, PICCOLO_UI_SHADOWS, nullptr);
    settings_ui_row(ui, PICCOLO_UI_HD_FONT, nullptr);
    settings_ui_row(ui, PICCOLO_UI_CORNER_RADIUS, nullptr);
    settings_ui_row(ui, PICCOLO_BUTTON_GUIDE, nullptr);
    if (!piccolo_window_kms_drm())   // KMS/DRM: always the theme's cursor (main.cpp)
    {
        settings_ui_row(ui, PICCOLO_UI_THEME_CURSOR, nullptr);
    }
    settings_ui_row(ui, PICCOLO_UI_BACKGROUND_TRANSPARENCY, nullptr);
    // COLORS, then EFFECTS (Andrés, testing round 1). COLORS is a long list
    // THEME already sets: folded at first. EFFECTS is one row: open.
    if (settings_ui_section("colors", piccolo_text(ui->strings, Str::section_colors), nullptr, false))
    {
        for (uint32_t i = 0; i < piccolo_settings_ui_color_count(); i++)
        {
            settings_ui_row(ui, piccolo_settings_ui_color_key(i), nullptr);
        }
        // The touch gamepad's starting opacities (part of the theme).
        settings_ui_row(ui, PICCOLO_UI_PAD_FILL, nullptr);
        settings_ui_row(ui, PICCOLO_UI_PAD_BORDER, nullptr);
        settings_ui_row(ui, PICCOLO_UI_PAD_LABELS, nullptr);
        settings_ui_row(ui, PICCOLO_UI_PAD_BACKGROUND, nullptr);
    }
    if (settings_ui_section("effects", piccolo_text(ui->strings, Str::section_effects), nullptr, false))
    {
        settings_ui_row(ui, PICCOLO_SCREEN_EFFECTS, nullptr);
        // Each effect, under the switch for all of them (greyed out while it's off).
        retro_ui_begin_disabled(!settings_layout_usable(ui->settings, ui->scope, PICCOLO_SCREEN_EFFECT_REWIND));
        settings_ui_row(ui, PICCOLO_SCREEN_EFFECT_REWIND, nullptr);
        settings_ui_row(ui, PICCOLO_SCREEN_EFFECT_FAST_FORWARD, nullptr);
        settings_ui_row(ui, PICCOLO_SCREEN_EFFECT_SCREENSHOT, nullptr);
        retro_ui_end_disabled();
    }
}

// --- Drawing: the window and its pages --------------------------------------


static const char* page_ids(SettingsPage page)
{
    const char* const ids[] = {"settings_general", "settings_interface", "settings_picture", "settings_display",
                               "settings_sync", "settings_latency", "settings_sound", "settings_network"};
    return ids[static_cast<size_t>(page)];
}

// The page goes straight in the window, under the scope, and the window
// scrolls with both (Andrés, 2026-12-04: the scroll area was there to keep the
// scope put under the GLOBAL tabs, which are gone).
static void draw_page(SettingsWindow* window, NetWindow* network_window, const SettingsUiContext* ui,
                      const SettingsWindowState* state, SettingsWindowAction* action)
{
    switch (window->page)
    {
        case SettingsPage::general:
            draw_general(ui, state, action);
            break;
        case SettingsPage::interface:
            draw_interface(window, ui, state, action);
            break;
        case SettingsPage::picture:
            draw_picture(ui);
            break;
        case SettingsPage::display:
            draw_display(ui, state);
            break;
        case SettingsPage::latency:
            draw_latency(ui, state, action);
            break;
        case SettingsPage::sound:
            draw_sound(ui, state);
            break;
        case SettingsPage::network:
            if (state->network != nullptr)
            {
                net_window_draw_tab(network_window, state->network, ui->label_width, &action->network);
            }
            break;
    }
}

// A page of a group with several (VIDEO: PICTURE, DISPLAY) is a tab of
// the group's window (Andrés, 2026-12-15): the same rule as INPUT's tabs.
// Returns the group's pages (`count`); none: the page stands alone.
static uint32_t page_group(SettingsPage page, SettingsPage* pages)
{
    if (settings_ui_pages())
    {
        return 0;   // on a phone or a console every page stands alone
    }
    if (page != SettingsPage::picture && page != SettingsPage::display)
    {
        return 0;
    }
    uint32_t count = 0;
    pages[count++] = SettingsPage::picture;
    pages[count++] = SettingsPage::display;
    return count;
}

// PAGE LEFT / RIGHT on a phone or a console: from page to page in the menu's
// order, INPUT's after the last one (Andrés, 2026-12-07), then round again.
static void walk_pages(SettingsWindow* window, SettingsWindowAction* action)
{
    static const SettingsPage ORDER[] = {SettingsPage::general, SettingsPage::interface, SettingsPage::picture,
                                         SettingsPage::display, SettingsPage::latency,
                                         SettingsPage::sound,   SettingsPage::network};
    constexpr int PAGE_COUNT = static_cast<int>(sizeof(ORDER) / sizeof(ORDER[0]));
    int current = 0;
    for (int i = 0; i < PAGE_COUNT; i++)
    {
        current = ORDER[i] == window->page ? i : current;
    }
    int target = retro_ui_tab_switch(current, PAGE_COUNT + INPUT_WINDOW_PAGES);
    if (target >= PAGE_COUNT)
    {
        action->input_page = target - PAGE_COUNT;
    }
    else if (target >= 0)
    {
        window->page = ORDER[target];   // drawn from the next frame, as a window that opens
    }
}

static void draw_page_with_scope(SettingsWindow* window, NetWindow* network_window, const SettingsWindowState* state,
                                 SettingsWindowAction* action);

// A phone's page (settings_rail.h, version 3): the strip, a PAGE combo when
// the page has pages of its own (VIDEO), its rows; L / R walk those pages.
// `hosted`: drawn inside the one panel, whose strip it is (no rail here).
static void draw_phone_page(SettingsWindow* window, NetWindow* network_window, const SettingsWindowState* state,
                            bool hosted, SettingsWindowAction* action)
{
    SettingsPage group[SETTINGS_RAIL_PAGES_MAX] = {};
    uint32_t count = settings_rail_group(window->page, group);
    int32_t current = 0;
    const char* names[SETTINGS_RAIL_PAGES_MAX] = {};
    for (uint32_t i = 0; i < count; i++)
    {
        current = group[i] == window->page ? static_cast<int32_t>(i) : current;
        names[i] = piccolo_text(state->strings, settings_page_title(group[i]));
    }
    bool rail = !hosted && settings_rail_shown(&state->strip);   // (a console's: only over the QUICK MENU's tabs)
    if (rail)
    {
        action->level_tab = settings_rail_begin(&state->strip, &action->foot);
    }
    int32_t picked = -1;
    if (count > 1)
    {
        picked = settings_rail_sub_page_row(state->strings, names, count, current);
        int target = retro_ui_tab_switch(current, static_cast<int>(count));
        picked = target >= 0 ? target : picked;
    }
    draw_page_with_scope(window, network_window, state, action);
    if (rail)
    {
        settings_rail_end();
    }
    if (picked >= 0 && static_cast<uint32_t>(picked) < count)
    {
        window->page = group[picked];   // drawn from the next frame, as a window that opens
    }
}

// The scope and the rows of one page (the rows hand their edit out:
// settings_window_apply).
static void draw_page_with_scope(SettingsWindow* window, NetWindow* network_window, const SettingsWindowState* state,
                                 SettingsWindowAction* action)
{
    SettingLayer scope = settings_ui_scope(state->settings, state->strings, state->scope, false);
    SettingsUiContext ui = {};
    ui.settings = state->settings;
    ui.strings = state->strings;
    ui.scope = scope;
    ui.label_width = settings_ui_label_width(state->settings, state->strings);
    ui.real_fields = true;
    ui.edit = &action->setting;
    draw_page(window, network_window, &ui, state, action);
}

// The group's tabs, each page in its own scroll area under the bar.
// PAGE LEFT / RIGHT switch them; a page asked for (the menu) comes up.
static void draw_page_tabs(SettingsWindow* window, NetWindow* network_window, const SettingsWindowState* state,
                           const SettingsPage* pages, uint32_t count, SettingsWindowAction* action)
{
    if (!retro_ui_begin_tabs("settings_tabs"))
    {
        return;
    }
    int current = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        current = pages[i] == window->page ? static_cast<int>(i) : current;
    }
    int target = retro_ui_tab_switch(current, static_cast<int>(count));
    if (window->page_requested)
    {
        target = current;
    }
    // The page shown this frame (a tab just asked for may come up only on the next).
    for (uint32_t i = 0; i < count; i++)
    {
        SettingsPage page = pages[i];
        if (!retro_ui_begin_tab(page_ids(page), piccolo_text(state->strings, settings_page_title(page)),
                                target == static_cast<int>(i)))
        {
            continue;
        }
        if (target < 0 || target == static_cast<int>(i))
        {
            window->page = page;
            window->page_requested = false;
            retro_ui_begin_scroll_area("content", 0.0f, 0.0f);
            draw_page_with_scope(window, network_window, state, action);
            retro_ui_end_scroll_area();
        }
        retro_ui_end_tab();
    }
    retro_ui_end_tabs();
}

void settings_window_draw(SettingsWindow* window, NetWindow* network_window, const SettingsWindowState* state,
                          RetroUiFont* pixel_font, int32_t scale, RetroUiHost* host, SettingsWindowAction* action)
{
    if (!window->open && !window->image_open)
    {
        return;
    }

    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    // (IMAGE SETTINGS leaves the game seen: not SETTINGS under it.)
    bool under_image = window->image_open && state->image.game_width > 0.0f;
    if (window->open && !under_image)
    {
        bool was_pages = settings_ui_begin_pages();
        retro_ui_push_theme(pixel_font, scale);
        // 360 x 240 retro pixels, never bigger than the window.
        float width = 360.0f * block;
        float height = 240.0f * block;
        width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
        height = height < screen_height - 24.0f * block ? height : screen_height - 24.0f * block;
        // One window per page or group of pages (the same place and size):
        // each keeps its own scroll, and a page that comes up takes the focus
        // as a window opening. A group's pages are its tabs (VIDEO).
        SettingsPage pages[3] = {};
        uint32_t page_count = page_group(window->page, pages);
        RetroUiWindow frame = {};
        frame.id = page_count > 0 ? "settings_video" : page_ids(window->page);
        frame.title = piccolo_text(state->strings, page_count > 0 ? Str::menu_video : settings_page_title(window->page));
        frame.width = width;
        frame.height = height;
        frame.centered_on_open = true;
        frame.scrolls = page_count == 0;   // the tabs' contents scroll under the bar
        bool pages_shown = settings_ui_pages();
        // On the panel (settings_rail.h, version 3): a phone's, a console's, a TV's.
        bool phone = pages_shown && (state->strip.foot || retro_ui_console());
        if (pages_shown)
        {
            // The page opened from SETTINGS' list (a phone's panel, a console's MAIN MENU), by its name.
            frame.title = piccolo_text(state->strings, phone ? settings_rail_group_title(window->page) : Str::settings_title);
            frame.page_width = settings_rail_page_width(screen_width, screen_height, block, phone, state->strip.foot);
            frame.page_backdrop = true;
        }
        // In the one panel's place on a phone (its header names the page).
        bool hosted = phone && host != nullptr && host->on;
        frame.host = hosted ? host : nullptr;
        bool closed = false;
        if (retro_ui_window_begin(&frame, scale, &closed))
        {
            if (closed)
            {
                window->open = false;
            }
            action->close_all = retro_ui_window_closed_all();
            if (page_count > 0)
            {
                draw_page_tabs(window, network_window, state, pages, page_count, action);
            }
            else
            {
                window->page_requested = false;
                if (phone)
                {
                    draw_phone_page(window, network_window, state, hosted, action);
                }
                else if (pages_shown)
                {
                    SettingsPage listed[SETTINGS_RAIL_PAGES_MAX] = {};
                    uint32_t listed_count = settings_rail_pages(listed);
                    int32_t open = 0;
                    for (uint32_t i = 0; i < listed_count; i++)
                    {
                        open = listed[i] == window->page ? static_cast<int32_t>(i) : open;
                    }
                    bool rail = settings_rail_shown(&state->strip);
                    if (rail)
                    {
                        action->level_tab = settings_rail_begin(&state->strip, &action->foot);
                    }
                    int32_t picked = settings_rail_page_row(state->strings, open);
                    draw_page_with_scope(window, network_window, state, action);
                    walk_pages(window, action);
                    if (rail)
                    {
                        settings_rail_end();
                    }
                    if (picked >= static_cast<int32_t>(listed_count))
                    {
                        action->input_page = picked - static_cast<int32_t>(listed_count);
                    }
                    else if (picked >= 0)
                    {
                        window->page = listed[picked];   // drawn from the next frame, as a window that opens
                    }
                }
                else
                {
                    draw_page_with_scope(window, network_window, state, action);
                }
            }
        }
        retro_ui_window_end();
        retro_ui_pop_theme();
        settings_ui_end_pages(was_pages);
    }

    if (window->image_open)
    {
        image_window_draw(&window->image_open, &window->image, &state->image, pixel_font, scale, &action->image);
        if (action->image.panel.set_scope)
        {
            *state->scope = action->image.panel.scope;   // the app's one SCOPE
        }
    }
}

// --- Apply ------------------------------------------------------------------

bool settings_window_apply(const SettingsWindowAction* action, Settings* settings)
{
    SettingsUiEdit edit = action->setting;
    bool changed = settings_ui_apply_edit(settings, &edit);
    changed = image_window_apply(&action->image, settings) || changed;
    if (action->remove_game_folder)
    {
        changed = piccolo_settings_remove_game_folder(settings, action->game_folder) || changed;
    }
    // The preset shown, picked again, sets its values again.
    if (action->set_latency_preset)
    {
        changed = piccolo_settings_apply_latency_preset(settings, action->latency_scope, action->latency_preset) ||
                  changed;
    }
    if (action->set_palette)
    {
        changed = ui_themes_apply(settings, &action->palette, action->theme_id.c_str()) || changed;
    }
    return changed;
}
