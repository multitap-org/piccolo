#pragma once

// The debug window (MENU > DEBUG): versions, the GPU, timing and audio
// numbers, and WIDGETS, every widget on demand to see and try them without
// the situation that brings them up (Andrés, 2026-11-21). In English only:
// it's for developers. The numbers stay in view; the widget sections fold
// away (testing round 1).
//
// The rule (Andrés): every new dialog, window or pop-up gets a way to show it
// here, live, without the situation that brings it up: a HUD card with fake
// text, or a preview of the window with fake state (debug_preview.h).
//
// The pattern of every window: the app (src/app/) fills a DebugWindowState (plain
// data, no GUI), debug_window_draw draws it with retroui and returns what was
// pressed as a DebugWindowAction, and the app applies it.

#include <cstdint>

#include "retro_ui_font.h"
#include "snow_view.h"

// The state icons the window can force on (StateIcon order: pause, rewind,
// play, fast forward).
constexpr uint32_t DEBUG_WINDOW_ICON_COUNT = 6;

// The windows the debug window shows as previews (debug_preview.h), one at a
// time: drawn by their own draw functions with fake state, what's pressed in
// them ignored, closing them (X, CLOSE, Escape) ends the preview.
enum class DebugPreview
{
    none,
    // PAIR, each step of both modes (pair_window.h).
    pair_device_list,          // PAIR A DEVICE: the devices found, ENTER A CODE
    pair_device_paired,        // a device already paired picked: PAIR greyed (ALREADY PAIRED)
    pair_device_empty,         // nothing found on this network: NO LOCAL DEVICES FOUND, ENTER A CODE
    pair_device_no_network,    // FILE TRANSFER's connection couldn't start: NETWORK ERROR, PAIR greyed
    pair_device_refused,       // the list after a refused try: its reason above the devices
    pair_device_type,          // the code a device on this network popped up, to type
    pair_device_internet,      // ENTER A CODE: the code from a device elsewhere
    pair_device_done,          // paired: its permissions here (an unsigned build)
    pair_code_shown,           // GENERATE PAIRING CODE: our code, waiting
    pair_code_timed_out,       // our code ran out: PAIRING TIMED OUT, NEW CODE
    pair_code_network_off,     // networking off: NETWORKING IS OFF, ENABLE NETWORK
    pair_code_no_internet,     // our code without the beacon: ENABLE INTERNET DISCOVERY
    pair_code_request,         // a device asking: its code and permissions
    pair_code_unsigned,        // the red UNSIGNED BUILD question (FILE TRANSFER ticked)
    pair_code_done,            // paired: permissions granted here and there
    pair_code_done_piccoletto, // paired with a piccoletto: granted here only (it grants nothing back)
    about,                     // MISC > ABOUT (about_window.h)
    // REMOTE PLAY (guest_window.h).
    remote_network_off,        // networking off: ENABLE NETWORK
    remote_no_internet,        // no beacon: ENABLE INTERNET DISCOVERY
    remote_no_link,            // before CREATE LINK
    remote_no_guests,          // a link, nobody in
    remote_no_clipboard,       // a link where nothing can be copied: COPY LINK greyed out
    remote_guests,             // a link, a player on a port and a spectator
    quick_menu,                // QUICK MENU, its list (quick_menu.h): no game needed
    quick_menu_states,         // ...SAVE STATES on the slot saved last
    quick_menu_unreadable,     // ...SAVE STATES on a slot that can't be read
    quick_menu_remote,         // ...REMOTE PLAY: two devices, two guests
    quick_menu_invite,         // ...REMOTE PLAY on INVITE (the desktop window's tab; the panel's page)
    quick_menu_picture,        // ...PICTURE
    quick_menu_tabs,           // ...with the focus on the tabs, the last one open
    quick_menu_touch,          // ...as a finger drives it: a first tap picked HARD RESET
    // The phone UI (mobile_home.h), at the phone's touch scale.
    phone_home,                // HOME with recent games
    phone_home_empty,          // HOME, no recent games yet
    phone_panel_home,          // the one panel's MAIN MENU over HOME (☰, no game)
    phone_tools,               // ... its TOOLS over a paused game
    phone_settings,            // ... its SETTINGS over a paused game: the list of its pages (settings_rail.h, version 3)
    phone_menu,                // ... its MAIN MENU over a paused game (keep it last of the phone's: is_phone)
    phone_dvr,                 // the DVR's phone panel (dvr_view_draw_phone): two timelines, no pictures
    dvr_replace,               // FORK FROM HERE's question: it would lose PREVIOUS
    phone_dvr_held,            // ... FORK FROM HERE half held
    devices,                   // DEVICES (ports_view's board): fake controllers on four ports; rows upright on a phone
    devices_link_start,        // ...the link cable's console cards: GBA 2 START, GBA 3 dimmed
    devices_link_running,      // ...GBA 2 runs on PORT 2: STOP, half held (the ring); GBA 3 START
    link_cable,                // LINK CABLE: the link cable's consoles to add (link_cable_window.h)
    screen_manager,            // SCREEN MANAGER over two fake DS screens: the tiles move them (screen_manager_window.h)
    screen_labels,             // the views' labels: TOP / BOTTOM and TOUCH over two fake DS screens
    settings_error,            // the red SETTINGS COULD NOT BE READ dialog (settings_error_window.h)
    settings_level,            // a phone's VIDEO page from SETTINGS' list: its PAGE combo (PICTURE / DISPLAY), SCOPE, fake cards
    settings_choice,           // ... its THEME combo's page open
    remapper_portrait,         // INPUT REMAPPING's EDIT MAPPING on a phone upright: the sections' list, two line cards
    // The full screen modals' previews: modals on a phone, windows elsewhere.
    safe_start,                // SAFE START
    shader_check,              // KEEP / REVERT a slow shader
    map_waiting,               // MAP CONTROLLER, STEP 2 waiting for a button
    map_role,                  // ... STEP 3 asking for its longest role
    map_taken,                 // ... a button already bound was pressed
    map_question,              // STEP 4's question
    load_game,                 // LOAD GAME with a file picked (core after the file)
    load_game_long,            // ... a long name picked
    load_game_cores,           // ... its cores
    load_game_archive,         // ... an archive with several games: BROWSE ARCHIVE and the cores that take archives
    load_game_standalone,      // ... STANDALONE CORES
    load_game_locked,          // ... the link cable's START A DIFFERENT GAME: CORE read-only, titled for GBA 2
    start_core,                // GAME > START CORE (the desktop's window): STANDALONE CORES
    choose_folder,             // CHOOSE FOLDER on a page
    choose_folder_places,      // ... FOLDER's list
    image_settings,            // IMAGE SETTINGS, no game
    image_settings_off,        // ... with COLOR and GEOMETRY off
    shader_params,             // PARAMETERS, crt-easymode's
    menu_button,               // the floating ☰ over the game (menu_button.h), over the screen
    overlay_ring,              // a menu of the touch gamepad open (pad_extras.h): the ring, its entries lit in turn
    overlay_list,              // ... the list
    overlay_button,            // OVERLAY BUTTON (overlay_window.h): a button's
    overlay_menu,              // ... a menu's
    rotate,                    // ROTATE during play (rotate_widget.h): the chip after the phone was turned
    loading,                   // PREPARING FILES (loading_screen.h): the first start after an install or update
    cores_unusable,            // TOOLS > CORE MANAGER (cores_window.h) with files that CAN'T BE USED
    // TOOLS > FILE MANAGER (file_manager_window.h): fake folders, nothing on disk.
    file_manager,              // two folders of this piccolo, two files picked
    file_manager_denied,       // the right pane on a paired piccolo that gave no FILE TRANSFER: CHECK AGAIN
    file_manager_delete,       // DELETE's question: a game, its save and states
    file_manager_rename,       // RENAME's window, a game picked
    file_manager_new_folder,   // NEW FOLDER's window
    file_manager_actions,      // ACTIONS (ALTERNATE, the ACTIONS button)
    core_options_reset_all,    // OPTIONS MANAGER's RESET ALL question (core_options_ui.h), a fake core
    net_forget,                // SETTINGS > NETWORK > DEVICES' FORGET question (net_window.h), a fake device
};

// MENU > DEBUG > SNOW: the menu snow (an easter egg with no setting) forced
// on or off, or left to the season. Kept in memory only, never saved.
enum class DebugSnow
{
    automatic,   // AUTO: December 24 to 28, local date
    on,
    off,
};

struct DebugWindowState
{
    // About
    const char* piccolo_version = "";
    const char* host_version    = "";
    const char* gpu_device      = "";
    const char* gpu_api         = "";
    const char* gpu_swapchain   = "";
    const char* gpu_validation  = "";
    int32_t     ui_scale        = 1;
    double      screen_hz       = 0.0;   // loops presented in the last second
    double      work_ms         = 0.0;   // the loop's own work, on average

    // The game, when one runs
    bool        game_running   = false;
    const char* core_name      = "";
    double      core_fps       = 0.0;
    const char* timing_mode    = "";
    double      audio_ratio    = 1.0;
    uint32_t    audio_queued_ms = 0;
    double      audio_target_ms = 0.0;
    bool        audio_automatic = false;
    uint64_t    audio_underruns = 0;
    uint64_t    missed_refreshes = 0;
    uint64_t    caught_up_frames = 0;
    uint32_t    frame_delay_ms   = 0;

    // WIDGETS
    bool icons_forced[DEBUG_WINDOW_ICON_COUNT] = {};
    bool measure_possible = false;    // AUTO decides the rewind's mode for the game that runs
    bool devices_available = false;   // a port has a controller (DEVICES has something to show)
    bool text_box_allowed  = false;   // no text box is pending already
    bool keep_revert_allowed = false; // KEEP / REVERT isn't asking already
    bool pair_request_card = false;   // the fake pairing request's card is up
    bool pair_open = false;           // the real PAIR is open (no preview of it meanwhile)
    bool devices_unreadable = false;  // the fake "paired devices list couldn't be read" is on
    bool identity_unreadable = false; // the fake "network identity couldn't be read" is on
    bool device_beacon = false;       // the fake paired device with its own beacon is in SETTINGS > NETWORK > DEVICES
    bool about_open = false;          // the real ABOUT
    bool link_cable_open = false;     // the real LINK CABLE (one ImGui id with its preview)
    bool screen_manager_open = false; // the real SCREEN MANAGER (no preview of it meanwhile)
    bool settings_error_open = false; // the real SETTINGS COULD NOT BE READ dialog
    bool file_manager_open = false;   // the real FILE MANAGER (no preview of it meanwhile)
    bool guest_open = false;          // the real REMOTE PLAY
    bool cores_open = false;          // the real CORE MANAGER
    bool desktop = false;             // neither the phone UI nor a console: QUICK MENU STYLE counts
    bool quick_menu_panel = false;    // QUICK MENU STYLE: PANEL (else WINDOW, the desktop's default)

    // EXPERIMENTAL FEATURES (a saved setting, PICCOLO_EXPERIMENTAL_FEATURES)
    bool        experimental_features = false;
    const char* experimental_label = "";   // its SETTINGS label and help, translated
    const char* experimental_help  = "";

    // EASTER EGGS
    DebugSnow snow = DebugSnow::automatic;
    bool snow_in_season = false;      // today is in the snow's season (local date)
    bool snow_falling = false;        // the snow shows now (MAIN MENU or a widget)
    SnowParams snow_params = {};      // its knobs (snow_view.h), memory only
};

enum class DebugWindowPress
{
    none,
    remap_card,       // a remap card for port 1's first controller
    remap_card_long,  // the same with a long name: its title wraps onto a second line
    link_card,        // the link cable's request card (holding START opens LINK CABLE's preview)
    play_from_here,   // the PLAY icon as after FORK FROM HERE
    dvr_card_off,
    dvr_card_unsupported,
    dvr_card_nothing,
    ports_rise,       // the ports' tabs rise
    open_devices,
    open_dvr,
    open_remapper,       // the remapper widget for port 1's first gamepad
    measure_again,    // SETTINGS > GENERAL > REWIND > MEASURE AGAIN
    text_box,         // a fake TEXT request from the game
    keep_revert,      // the KEEP / REVERT question
    card_link_copied,     // REMOTE PLAY's LINK COPIED TO THE CLIPBOARD
    card_pair_timed_out,  // PAIRING TIMED OUT
    card_pair_failed,     // PAIRING FAILED
    card_pair_refused,    // PAIR A DEVICE refused: each press the next reason's words
    card_pair_too_many,   // TOO MANY WRONG PAIRING ATTEMPTS (our code ended, or a device failed 5 codes)
    card_forget_here_only,   // FORGET couldn't tell the device: REMOVE THIS DEVICE ON IT TOO
    card_undo_save,       // SAVE STATE UNDONE, SLOT 3
    card_undo_load,       // LOAD STATE UNDONE
    card_screen_layout,   // F7 SCREEN MANAGER with the layout in use (app_views.h)
    card_undo_nothing,    // NOTHING TO UNDO
    card_resumed,         // RESUMED WHERE YOU LEFT OFF (SAVE STATE ON EXIT)
    card_resume_failed,   // COULD NOT RESUME WHERE YOU LEFT OFF
    card_save_unreadable,    // THE SAVE FILE COULDN'T BE READ (as a game starts)
    card_state_unreadable,   // THAT STATE COULDN'T BE READ (a load)
    effect_snap,          // the REWIND screen effect (SNAP), as after FORK FROM HERE
    effect_shutter,       // the SCREENSHOT screen effect (SHUTTER), without a screenshot
    vhs_connecting,       // a link console's CONNECTING: on console 2 when it runs, else on the game picture
    vhs_signal_back,      // its SIGNAL BACK: the same
    vhs_reconnecting,     // the rest of the VHS look, on the game picture with made-up numbers
    vhs_rewind,
    vhs_fast_forward,
    statistics_well,      // STATISTICS' card at TIMING with made-up numbers: all well
    statistics_late,      // ... and late frames, an underrun
    sleigh_now,           // the December 25 sleigh crosses now (the snow must be falling)
    guide_next,           // the button guide as the next controller's (then the real one)
    snow_restart,         // the snow starts again from the sky
    level_volume,         // the VOLUME widget, as after VOLUME UP / DOWN (nothing changed)
    level_zoom,           // the ZOOM widget, as after ZOOM IN (nothing changed)
    continue_resume,      // the CONTINUE card, fake: RESUME
    continue_no_states,   // ... START, the core can't save states (a card and a fake shelf of games)
    continue_newer_save,  // ... RESTART / RESUME, the save file is newer
    continue_vertical,    // ... a vertical (3:4) game in the card
    continue_phone,       // ... the phone's HOME card
    continue_real,        // the real card again (or none)
    continue_window,      // RECENT GAMES, the desktop's window (the fake cards above show in it while it's open)
};

struct DebugWindowAction
{
    DebugWindowPress press = DebugWindowPress::none;
    bool closed = false;
    bool icons_forced[DEBUG_WINDOW_ICON_COUNT] = {};   // the checkboxes after this frame
    bool pair_request_card = false;                    // its checkbox after this frame
    bool devices_unreadable = false;                   // its checkbox after this frame
    bool identity_unreadable = false;                  // its checkbox after this frame
    bool device_beacon = false;                        // its checkbox after this frame
    DebugPreview preview = DebugPreview::none;         // a preview to show
    DebugSnow snow = DebugSnow::automatic;             // SNOW after this frame
    bool quick_menu_panel = false;                     // QUICK MENU STYLE after this frame (true: PANEL)
    bool experimental_features = false;                // EXPERIMENTAL FEATURES after this frame
    SnowParams snow_params = {};                       // the knobs after this frame
};

// Draws the window (inside the retro theme's push / pop, done here).
// action->icons_forced, pair_request_card, snow, quick_menu_panel, experimental_features and snow_params
// start as the state's.
void debug_window_draw(const DebugWindowState* state, RetroUiFont* pixel_font, int32_t scale, DebugWindowAction* action);
