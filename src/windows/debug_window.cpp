// The debug window drawn with retroui (debug_window.h). No toolkit calls.

#include "debug_window.h"

#include "retro_ui.h"
#include "retro_ui_controls.h"

static void draw_about(const DebugWindowState* state)
{
    retro_ui_text_format("piccolo %s, host-libretro %s", state->piccolo_version, state->host_version);
    retro_ui_text_format("GPU: %s", state->gpu_device);
    retro_ui_text(state->gpu_api);
    retro_ui_text_format("Swapchain: %s", state->gpu_swapchain);
    retro_ui_text(state->gpu_validation);
    retro_ui_text_format("Retro UI scale: %dx", static_cast<int>(state->ui_scale));
    retro_ui_separator();
    double frame_ms = state->screen_hz > 0.0 ? 1000.0 / state->screen_hz : 0.0;
    retro_ui_text_format("%.3f ms/frame (%.1f FPS), %.1f ms of work", frame_ms, state->screen_hz, state->work_ms);
    if (!state->game_running)
    {
        return;
    }
    retro_ui_text_format("Core: %s, %.3f fps, timing %s", state->core_name, state->core_fps, state->timing_mode);
    retro_ui_text_format("Audio: x%.5f, %u ms queued (target %.0f ms%s), %llu underruns", state->audio_ratio,
                         static_cast<unsigned>(state->audio_queued_ms), state->audio_target_ms,
                         state->audio_automatic ? ", auto" : "",
                         static_cast<unsigned long long>(state->audio_underruns));
    retro_ui_text_format("Frames: %llu missed refreshes, %llu caught up; frame delay %u ms",
                         static_cast<unsigned long long>(state->missed_refreshes),
                         static_cast<unsigned long long>(state->caught_up_frames),
                         static_cast<unsigned>(state->frame_delay_ms));
}

static void press(DebugWindowAction* action, bool pressed, DebugWindowPress what)
{
    if (pressed)
    {
        action->press = what;
    }
}

static void draw_hud_widgets(DebugWindowAction* action)
{
    static const char* const ICON_NAMES[DEBUG_WINDOW_ICON_COUNT] = {"PAUSED icon", "REWINDING icon", "PLAY icon",
                                                                    "FAST FORWARD icon", "NO INPUT icon", "TEST icon"};
    static const char* const ICON_IDS[DEBUG_WINDOW_ICON_COUNT] = {"pause", "rewind", "play", "fast_forward", "no_input", "test"};

    press(action, retro_ui_button("Remap card: port 1's first controller"), DebugWindowPress::remap_card);
    press(action, retro_ui_button("Remap card: a long name (the title wraps)"), DebugWindowPress::remap_card_long);
    press(action, retro_ui_button("Link cable card: [START] ACCEPT"), DebugWindowPress::link_card);
    for (uint32_t i = 0; i < DEBUG_WINDOW_ICON_COUNT; i++)
    {
        if (i % 2 == 1)
        {
            retro_ui_same_line();
        }
        retro_ui_check(ICON_IDS[i], ICON_NAMES[i], &action->icons_forced[i]);
    }
    press(action, retro_ui_button("PLAY icon as after FORK FROM HERE (2.5 s)"), DebugWindowPress::play_from_here);
    press(action, retro_ui_button("DVR card: OFF"), DebugWindowPress::dvr_card_off);
    retro_ui_same_line();
    press(action, retro_ui_button("DVR card: NO SAVESTATES"), DebugWindowPress::dvr_card_unsupported);
    retro_ui_same_line();
    press(action, retro_ui_button("DVR card: NOTHING YET"), DebugWindowPress::dvr_card_nothing);
    press(action, retro_ui_button("Ports' tabs rise"), DebugWindowPress::ports_rise);
    press(action, retro_ui_button("VOLUME widget"), DebugWindowPress::level_volume);
    retro_ui_same_line();
    press(action, retro_ui_button("ZOOM widget"), DebugWindowPress::level_zoom);
    press(action, retro_ui_button("BUTTON GUIDE: the next controller's"), DebugWindowPress::guide_next);
    // The cards REMOTE PLAY and PAIR leave (debug_preview.h: fake ones, the
    // real windows don't know).
    press(action, retro_ui_button("LINK COPIED card"), DebugWindowPress::card_link_copied);
    retro_ui_same_line();
    press(action, retro_ui_button("PAIRING TIMED OUT card"), DebugWindowPress::card_pair_timed_out);
    retro_ui_same_line();
    press(action, retro_ui_button("PAIRING FAILED card"), DebugWindowPress::card_pair_failed);
    retro_ui_same_line();
    press(action, retro_ui_button("REFUSED card (next reason)"), DebugWindowPress::card_pair_refused);
    press(action, retro_ui_button("TOO MANY WRONG ATTEMPTS card"), DebugWindowPress::card_pair_too_many);
    retro_ui_same_line();
    press(action, retro_ui_button("FORGET HERE ONLY card"), DebugWindowPress::card_forget_here_only);
    // The undos' cards (a hotkey's or a device's), with a fake slot.
    press(action, retro_ui_button("UNDO SAVE card"), DebugWindowPress::card_undo_save);
    retro_ui_same_line();
    press(action, retro_ui_button("UNDO LOAD card"), DebugWindowPress::card_undo_load);
    retro_ui_same_line();
    press(action, retro_ui_button("NOTHING TO UNDO card"), DebugWindowPress::card_undo_nothing);
    // F7 SCREEN MANAGER's card, as for two DS screens.
    press(action, retro_ui_button("SCREEN LAYOUT card"), DebugWindowPress::card_screen_layout);
    // SAVE STATE ON EXIT's cards, as a game starts.
    press(action, retro_ui_button("RESUMED card"), DebugWindowPress::card_resumed);
    retro_ui_same_line();
    press(action, retro_ui_button("COULD NOT RESUME card"), DebugWindowPress::card_resume_failed);
    // A save file or a state there but unreadable (permissions).
    press(action, retro_ui_button("SAVE UNREADABLE card"), DebugWindowPress::card_save_unreadable);
    retro_ui_same_line();
    press(action, retro_ui_button("STATE UNREADABLE card"), DebugWindowPress::card_state_unreadable);
    retro_ui_check("pair_request_card", "Pairing request card (a fake device)", &action->pair_request_card);
    retro_ui_dim_text("In the game, START held fills its key and the card goes; nothing opens.", nullptr);
}

static void draw_window_widgets(const DebugWindowState* state, DebugWindowAction* action)
{
    retro_ui_begin_disabled(!state->game_running);
    // Asked for by the user: they replace what's up, this window included.
    press(action, retro_ui_button("DEVICES") && state->devices_available, DebugWindowPress::open_devices);
    retro_ui_same_line();
    press(action, retro_ui_button("DVR"), DebugWindowPress::open_dvr);
    retro_ui_same_line();
    press(action, retro_ui_button("REMAPPER"), DebugWindowPress::open_remapper);
    retro_ui_same_line();
    retro_ui_begin_disabled(!state->measure_possible);
    press(action, retro_ui_button("MEASURE AGAIN (10 s)"), DebugWindowPress::measure_again);
    retro_ui_end_disabled();
    // Asked for by the game: they wait until the menu is closed.
    retro_ui_same_line();
    press(action, retro_ui_button("Text box") && state->text_box_allowed, DebugWindowPress::text_box);
    retro_ui_same_line();
    press(action, retro_ui_button("KEEP / REVERT") && state->keep_revert_allowed, DebugWindowPress::keep_revert);
    retro_ui_end_disabled();
    retro_ui_dim_text("Text box and KEEP / REVERT show once the menu is closed.", nullptr);
}

// The screen effects on the game picture, played now (SCREEN EFFECTS off:
// nothing plays; each effect's own switch is ignored here).
static void draw_screen_effects(const DebugWindowState* state, DebugWindowAction* action)
{
    retro_ui_begin_disabled(!state->game_running);
    press(action, retro_ui_button("REWIND (SNAP)"), DebugWindowPress::effect_snap);
    retro_ui_same_line();
    press(action, retro_ui_button("SCREENSHOT (SHUTTER)"), DebugWindowPress::effect_shutter);
    press(action, retro_ui_button("CONNECTING"), DebugWindowPress::vhs_connecting);
    retro_ui_same_line();
    press(action, retro_ui_button("SIGNAL BACK"), DebugWindowPress::vhs_signal_back);
    retro_ui_same_line();
    press(action, retro_ui_button("RECONNECTING"), DebugWindowPress::vhs_reconnecting);
    press(action, retro_ui_button("REWIND"), DebugWindowPress::vhs_rewind);
    retro_ui_same_line();
    press(action, retro_ui_button("FAST FORWARD"), DebugWindowPress::vhs_fast_forward);
    retro_ui_end_disabled();
    retro_ui_dim_text("CONNECTING and SIGNAL BACK play on console 2 when it runs, else on the game picture. The numbers are made up.", nullptr);
}

// The CONTINUE card (continue_panel.h), fake, on the empty screen behind
// this window (close it to see the first button highlighted); the phone's
// card over everything. A fake card's button ends it.
static void draw_continue_card(DebugWindowAction* action)
{
    press(action, retro_ui_button("RESUME"), DebugWindowPress::continue_resume);
    retro_ui_same_line();
    press(action, retro_ui_button("NO SAVESTATES"), DebugWindowPress::continue_no_states);
    retro_ui_same_line();
    press(action, retro_ui_button("NEWER SAVE"), DebugWindowPress::continue_newer_save);
    press(action, retro_ui_button("VERTICAL GAME"), DebugWindowPress::continue_vertical);
    retro_ui_same_line();
    press(action, retro_ui_button("PHONE (HOME card)"), DebugWindowPress::continue_phone);
    retro_ui_same_line();
    press(action, retro_ui_button("REAL CARD"), DebugWindowPress::continue_real);
    press(action, retro_ui_button("RECENT GAMES WINDOW"), DebugWindowPress::continue_window);
    retro_ui_dim_text("Drawn behind the windows: close this one to see it active; its shelf has fake games (tiles swap into the card).", nullptr);
}

static void preview_button(DebugWindowAction* action, const char* label, DebugPreview what, bool same_line)
{
    if (same_line)
    {
        retro_ui_same_line();
    }
    if (retro_ui_button(label))
    {
        action->preview = what;
    }
}

// Every new or rebuilt window, with fake state (debug_preview.h).
static void draw_previews(const DebugWindowState* state, DebugWindowAction* action)
{
    retro_ui_dim_text("Fake state: presses do nothing; X, CLOSE or Escape ends a preview.", nullptr);
    retro_ui_begin_disabled(state->pair_open);
    retro_ui_text("ENTER A CODE");
    preview_button(action, "Devices", DebugPreview::pair_device_list, false);
    preview_button(action, "Paired one picked", DebugPreview::pair_device_paired, true);
    preview_button(action, "None found", DebugPreview::pair_device_empty, true);
    preview_button(action, "Network error", DebugPreview::pair_device_no_network, true);
    preview_button(action, "Refused", DebugPreview::pair_device_refused, true);
    preview_button(action, "Code: this network", DebugPreview::pair_device_type, true);
    preview_button(action, "Enter a code", DebugPreview::pair_device_internet, true);
    preview_button(action, "Paired", DebugPreview::pair_device_done, true);
    retro_ui_text("GENERATE A CODE");
    preview_button(action, "Our code", DebugPreview::pair_code_shown, false);
    preview_button(action, "Timed out", DebugPreview::pair_code_timed_out, true);
    preview_button(action, "Network off", DebugPreview::pair_code_network_off, true);
    preview_button(action, "No internet", DebugPreview::pair_code_no_internet, true);
    preview_button(action, "A request", DebugPreview::pair_code_request, true);
    preview_button(action, "Unsigned build", DebugPreview::pair_code_unsigned, true);
    preview_button(action, "Paired", DebugPreview::pair_code_done, true);
    preview_button(action, "Paired: piccoletto", DebugPreview::pair_code_done_piccoletto, true);
    retro_ui_end_disabled();
    if (state->pair_open)
    {
        retro_ui_dim_text("PAIR is open: close it to preview it.", nullptr);
    }
    // Shown in the real windows too (PAIR, SETTINGS > NETWORK > DEVICES).
    retro_ui_check("devices_unreadable", "Paired devices list unreadable (fake)", &action->devices_unreadable);
    // Its line in the real SETTINGS > NETWORK > DEVICES.
    retro_ui_check("identity_unreadable", "Network identity unreadable (fake)", &action->identity_unreadable);
    // A card with the link glyph (its beacon in the tooltip), in the real SETTINGS > NETWORK > DEVICES.
    retro_ui_check("device_beacon", "Paired device with its own beacon in TOOLS > DEVICES (fake)", &action->device_beacon);
    retro_ui_begin_disabled(state->guest_open);
    retro_ui_text("REMOTE PLAY");
    preview_button(action, "Network off", DebugPreview::remote_network_off, false);
    preview_button(action, "No internet", DebugPreview::remote_no_internet, true);
    preview_button(action, "No link", DebugPreview::remote_no_link, true);
    preview_button(action, "Link, no guests", DebugPreview::remote_no_guests, true);
    preview_button(action, "Link, no clipboard", DebugPreview::remote_no_clipboard, true);
    preview_button(action, "Link and guests", DebugPreview::remote_guests, true);
    retro_ui_end_disabled();
    if (state->guest_open)
    {
        retro_ui_dim_text("REMOTE PLAY is open: close it to preview it.", nullptr);
    }
    retro_ui_text("OTHERS");
    retro_ui_begin_disabled(state->about_open);
    preview_button(action, "ABOUT", DebugPreview::about, false);
    retro_ui_end_disabled();
    // The link cable's UI (EXPERIMENTAL FEATURES), with fake consoles.
    retro_ui_text("LINK CABLE");
    preview_button(action, "PORT MANAGER: GBA 2 START", DebugPreview::devices_link_start, false);
    preview_button(action, "PORT MANAGER: GBA 2 RUNS", DebugPreview::devices_link_running, true);
    retro_ui_begin_disabled(state->link_cable_open);
    preview_button(action, "LINK CABLE", DebugPreview::link_cable, true);
    retro_ui_end_disabled();
    preview_button(action, "LOAD GAME \xC2\xB7 GAME BOY ADVANCE 2", DebugPreview::load_game_locked, true);
    // A game's views (a DS's two screens), with fake screens.
    retro_ui_text("SCREENS");
    retro_ui_begin_disabled(state->screen_manager_open);
    press(action, retro_ui_button("STATISTICS"), DebugWindowPress::statistics_well);
    retro_ui_same_line();
    press(action, retro_ui_button("...LATE FRAMES"), DebugWindowPress::statistics_late);
    preview_button(action, "SCREEN MANAGER", DebugPreview::screen_manager, false);
    retro_ui_end_disabled();
    preview_button(action, "TOP / BOTTOM / TOUCH", DebugPreview::screen_labels, true);
    // QUICK MENU STYLE: the desktop's window or the panel (quick_menu.h),
    // for the real one and these previews. Memory only.
    static const char* const STYLES[2] = {"WINDOW", "PANEL"};
    uint32_t style = action->quick_menu_panel ? 1u : 0u;
    retro_ui_label("QUICK MENU STYLE");
    retro_ui_same_line();
    retro_ui_begin_disabled(!state->desktop);
    if (retro_ui_begin_choice("quick_menu_style", state->desktop ? STYLES[style] : STYLES[1]))
    {
        for (uint32_t i = 0; i < 2; i++)
        {
            if (retro_ui_choice_item(i, STYLES[i], i == style))
            {
                action->quick_menu_panel = i == 1;
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_end_disabled();
    if (!state->desktop)
    {
        retro_ui_dim_text("The phone UI and consoles always have the panel.", nullptr);
    }
    // The real QUICK MENU needs a game; this one is a fake game's, its
    // slots without pictures.
    preview_button(action, "QUICK MENU", DebugPreview::quick_menu, false);
    preview_button(action, "...SAVE STATES", DebugPreview::quick_menu_states, true);
    preview_button(action, "...UNREADABLE SLOT", DebugPreview::quick_menu_unreadable, true);
    preview_button(action, "...REMOTE PLAY", DebugPreview::quick_menu_remote, false);
    preview_button(action, "...INVITE", DebugPreview::quick_menu_invite, true);
    preview_button(action, "...PICTURE", DebugPreview::quick_menu_picture, true);
    preview_button(action, "...FOCUS ON THE TABS", DebugPreview::quick_menu_tabs, true);
    preview_button(action, "...TOUCH, FIRST TAP", DebugPreview::quick_menu_touch, true);
    retro_ui_begin_disabled(state->settings_error_open);
    preview_button(action, "SETTINGS COULD NOT BE READ", DebugPreview::settings_error, false);
    retro_ui_end_disabled();
    retro_ui_text("FULL SCREEN MODALS (on the phone UI)");
    preview_button(action, "SAFE START", DebugPreview::safe_start, false);
    preview_button(action, "SHADER TOO SLOW", DebugPreview::shader_check, true);
    preview_button(action, "MAP CONTROLLER, waiting", DebugPreview::map_waiting, false);
    preview_button(action, "... STEP 3, a long role", DebugPreview::map_role, true);
    preview_button(action, "... already bound", DebugPreview::map_taken, true);
    preview_button(action, "... a question", DebugPreview::map_question, true);
    preview_button(action, "LOAD GAME", DebugPreview::load_game, false);
    preview_button(action, "... a long name", DebugPreview::load_game_long, true);
    preview_button(action, "... its cores", DebugPreview::load_game_cores, true);
    preview_button(action, "... an archive's", DebugPreview::load_game_archive, true);
    preview_button(action, "... STANDALONE CORES", DebugPreview::load_game_standalone, true);
    preview_button(action, "START CORE (the desktop)", DebugPreview::start_core, true);
    preview_button(action, "CHOOSE FOLDER", DebugPreview::choose_folder, false);
    preview_button(action, "... its places", DebugPreview::choose_folder_places, true);
    preview_button(action, "PICTURE SETTINGS", DebugPreview::image_settings, false);
    preview_button(action, "... COLOR and GEOMETRY off", DebugPreview::image_settings_off, true);
    preview_button(action, "PARAMETERS", DebugPreview::shader_params, true);
    // Fake files in the cores folder that can't be used, one per reason.
    retro_ui_begin_disabled(state->cores_open);
    preview_button(action, "CORE MANAGER, unusable cores", DebugPreview::cores_unusable, true);
    retro_ui_end_disabled();
    preview_button(action, "CORE SETTINGS MANAGER: RESET ALL?", DebugPreview::core_options_reset_all, false);
    preview_button(action, "NETWORK: FORGET THIS DEVICE?", DebugPreview::net_forget, true);
    retro_ui_text("FILE MANAGER");
    retro_ui_begin_disabled(state->file_manager_open);
    preview_button(action, "Two folders here", DebugPreview::file_manager, false);
    preview_button(action, "CONNECT grey, CHECK AGAIN", DebugPreview::file_manager_denied, true);
    preview_button(action, "DELETE", DebugPreview::file_manager_delete, true);
    preview_button(action, "RENAME", DebugPreview::file_manager_rename, true);
    preview_button(action, "NEW FOLDER", DebugPreview::file_manager_new_folder, true);
    preview_button(action, "ACTIONS", DebugPreview::file_manager_actions, true);
    retro_ui_end_disabled();
    if (state->file_manager_open)
    {
        retro_ui_dim_text("FILE MANAGER is open: close it to preview it.", nullptr);
    }
    // The phone's screens (on any screen: drawn at the phone's scale).
    retro_ui_text("PHONE UI");
    preview_button(action, "HOME", DebugPreview::phone_home, false);
    preview_button(action, "HOME, no games", DebugPreview::phone_home_empty, true);
    preview_button(action, "PANEL: MAIN MENU over a game", DebugPreview::phone_menu, true);
    preview_button(action, "PANEL: TOOLS over a game", DebugPreview::phone_tools, true);
    preview_button(action, "PANEL: SETTINGS, the list of pages", DebugPreview::phone_settings, true);
    preview_button(action, "PANEL: MAIN MENU over HOME", DebugPreview::phone_panel_home, true);
    preview_button(action, "PANEL: SETTINGS > VIDEO, its PAGE combo", DebugPreview::settings_level, true);
    preview_button(action, "PANEL: SETTINGS > VIDEO, a combo's page", DebugPreview::settings_choice, true);
    preview_button(action, "INPUT REMAPPING upright, fake cards", DebugPreview::remapper_portrait, true);
    preview_button(action, "DVR", DebugPreview::phone_dvr, true);
    preview_button(action, "DVR, FORK FROM HERE held", DebugPreview::phone_dvr_held, true);
    retro_ui_text("DVR");
    preview_button(action, "FORK: PREVIOUS WILL BE LOST", DebugPreview::dvr_replace, false);
    preview_button(action, "DEVICES", DebugPreview::devices, true);
    retro_ui_text("TOUCH GAMEPAD");
    preview_button(action, "MENU BUTTON", DebugPreview::menu_button, false);
    preview_button(action, "Overlay: ring", DebugPreview::overlay_ring, true);
    preview_button(action, "Overlay: list", DebugPreview::overlay_list, true);
    preview_button(action, "Overlay: a button", DebugPreview::overlay_button, true);
    preview_button(action, "Overlay: a menu", DebugPreview::overlay_menu, true);
    preview_button(action, "ROTATE (phone turned)", DebugPreview::rotate, true);
    retro_ui_text("START");
    preview_button(action, "PREPARING FILES", DebugPreview::loading, false);
}

// The knobs' sliders line up in a column after the widest label.
static void snow_label(const char* label)
{
    float column = retro_ui_label_column_width(retro_ui_text_width("DRIFT RIGHT (0..)"));
    float left = retro_ui_cursor_x();
    retro_ui_label(label);
    retro_ui_same_line_at(left + column);
}

static void snow_slider(const char* label, const char* id, float* value, float min, float max, const char* format)
{
    snow_label(label);
    retro_ui_slider(id, value, min, max, format);
}

static void snow_slider_int(const char* label, const char* id, int32_t* value, int32_t min, int32_t max,
                            const char* format)
{
    snow_label(label);
    retro_ui_slider_int(id, value, min, max, format);
}

// EXPERIMENTAL FEATURES: one saved switch, its help under it (as SHOW
// EXPERIMENTAL CORES in CORE MANAGER).
static void draw_experimental(const DebugWindowState* state, DebugWindowAction* action)
{
    retro_ui_check("experimental_features", state->experimental_label, &action->experimental_features);
    retro_ui_dim_text(state->experimental_help, nullptr);
}

// The easter eggs: the menu snow and its sleigh (retroui's snow_view).
static void draw_easter_eggs(const DebugWindowState* state, DebugWindowAction* action)
{
    static const char* const SNOW_NAMES[3] = {"AUTO", "ON", "OFF"};
    uint32_t current = static_cast<uint32_t>(action->snow);
    retro_ui_label("SNOW");
    retro_ui_same_line();
    if (retro_ui_begin_choice("snow", SNOW_NAMES[current]))
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            if (retro_ui_choice_item(i, SNOW_NAMES[i], i == current))
            {
                action->snow = static_cast<DebugSnow>(i);
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_dim_text(state->snow_in_season ? "AUTO: in season (December 24 to 28), it falls."
                                            : "AUTO: out of season (December 24 to 28), no snow.",
                      nullptr);
    retro_ui_dim_text("It falls in MAIN MENU and over widgets, never in GAME; not saved.", nullptr);
    retro_ui_begin_disabled(!state->snow_falling);
    press(action, retro_ui_button("SLEIGH NOW"), DebugWindowPress::sleigh_now);
    retro_ui_end_disabled();
    retro_ui_same_line();
    retro_ui_dim_text(state->snow_falling ? "On December 25 it crosses once a minute."
                                          : "The snow must be falling: set SNOW to ON first.",
                      nullptr);

    // The knobs, live (memory only; DEFAULTS is the look as shipped).
    SnowParams* params = &action->snow_params;
    snow_slider_int("FLAKES: 1 PER", "snow_density", &params->pixels_per_flake, 50, 2000, "%d retro px");
    snow_slider_int("STEPS A SECOND", "snow_hz", &params->step_hz, 6, 120, "%d Hz");
    snow_slider("FALL", "snow_fall", &params->fall, 0.0f, 4.0f, "%.2f px a step");
    snow_slider("FALL EXTRA (0..)", "snow_fall_extra", &params->fall_extra, 0.0f, 4.0f, "%.2f px a step");
    snow_slider("DRIFT RIGHT (0..)", "snow_drift", &params->drift, 0.0f, 4.0f, "%.2f px a step");
    snow_slider_int("SHADES TO PANEL", "snow_spread", &params->shade_spread, 0, 100, "%d%%");
    if (retro_ui_button("DEFAULTS"))
    {
        *params = SnowParams{};
    }
    retro_ui_same_line();
    press(action, retro_ui_button("FROM THE SKY"), DebugWindowPress::snow_restart);
}

void debug_window_draw(const DebugWindowState* state, RetroUiFont* pixel_font, int32_t scale, DebugWindowAction* action)
{
    *action = {};
    for (uint32_t i = 0; i < DEBUG_WINDOW_ICON_COUNT; i++)
    {
        action->icons_forced[i] = state->icons_forced[i];
    }
    action->pair_request_card = state->pair_request_card;
    action->devices_unreadable = state->devices_unreadable;
    action->identity_unreadable = state->identity_unreadable;
    action->device_beacon = state->device_beacon;
    action->snow = state->snow;
    action->quick_menu_panel = state->quick_menu_panel;
    action->experimental_features = state->experimental_features;
    action->snow_params = state->snow_params;

    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow window = {};
    window.id = "debug";
    window.title = "piccolo";
    window.x = 40.0f;
    window.y = 80.0f;
    if (retro_ui_window_begin(&window, scale, &action->closed))
    {
        draw_about(state);
        // Every section after the numbers folds away, closed at first (Andrés, testing rounds 1 and 2).
        // The previews of every widget, window and dialog, together under UI TESTING (Andrés, 2026-12-09).
        if (retro_ui_section_header("ui_testing", "UI testing", false))
        {
            retro_ui_indent();
            if (retro_ui_section_header("hud", "Widgets (HUD)", false))
            {
                draw_hud_widgets(action);
            }
            if (retro_ui_section_header("windows", "Widgets (windows; a game must run)", false))
            {
                draw_window_widgets(state, action);
            }
            if (retro_ui_section_header("effects", "Screen effects (a game must run)", false))
            {
                draw_screen_effects(state, action);
            }
            if (retro_ui_section_header("continue", "CONTINUE card (fake)", false))
            {
                draw_continue_card(action);
            }
            if (retro_ui_section_header("previews", "Dialogs (preview)", false))
            {
                draw_previews(state, action);
            }
            retro_ui_unindent();
        }
        if (retro_ui_section_header("experimental", "Experimental features", false))
        {
            draw_experimental(state, action);
        }
        if (retro_ui_section_header("easter_eggs", "Easter eggs", false))
        {
            draw_easter_eggs(state, action);
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}
