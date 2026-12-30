#pragma once

// The rewind DVR in piccolo (Andrés, 2026-11-20 / 21; docs/design-notes.md
// "Rewind / DVR" and "UI modes"):
//
//   - The history: frontend-libretro's core_rewind, recorded by the core
//     session around every frame. The app owns it (AppGame::rewind); it is
//     set up once the game's settings are known (rewind_setup.h): GENERAL >
//     REWIND, and AUTO's earlier verdict for the game (REWIND KNOWN, in the
//     game's layer). The widget's functions take it, and only look at it
//     and move its cursor.
//   - The GUI is a window widget: it takes the input (one window at a time,
//     opening it closes the QUICK MENU) and the game stops while it's open
//     (its own logic, not a pause cause). Drawn with retroui's dvr_view: the
//     game shrinks into the space above the strip.
//     No navigation: every button acts by itself.
//       UP / DOWN      CURRENT (what is being played) and PREVIOUS (what
//                      was left once, one backup; Andrés, 2026-12-03). FORK
//                      FROM HERE on CURRENT: the future it leaves becomes
//                      PREVIOUS, and if there already is one it asks first,
//                      since that one is lost. On PREVIOUS: the two swap, and
//                      what came after it there goes, without a question. UP
//                      goes to PREVIOUS, DOWN to CURRENT, at the same frame
//                      (or its newest), only to look. Only the one the cursor
//                      is on is drawn, with a stub where the other leaves it.
//       LEFT / RIGHT   CONTINUOUS: plays that way at 1x (back: silent), until
//                      the other way, WATCH REPLAY or an end; held, 2x while
//                      held. SNAPSHOTS: a snapshot; held, one a second
//                      (Andrés, 2026-11-22)
//       L / R          5 s (CONTINUOUS) or a snapshot (INTERFACE's PAGE LEFT / RIGHT)
//       B (accept)     held 1 s, FORK FROM HERE: play on from the cursor
//       Y (menu)       held 1 s, WATCH REPLAY: from the start of what's
//                      recorded, playing; while it plays, either way, a
//                      press pauses (keyboard: Space; Andrés, 2026-12-03)
//       A (back)       held 1 s, RESUME GAME: the game as it was. The
//                      keyboard's back (Escape) at once, without a hold
//                      (Andrés, 2026-12-03)
//     (The RetroPad's names for INTERFACE's default buttons: the bottom,
//     left and right face buttons and the shoulders.)
//     The holds (WATCH REPLAY and the two ways out) are held by the mouse or a finger too, and their key
//     fills meanwhile (Andrés, 2026-12-02: "asi es menos probable que se haga
//     fork o resume por error"). The time isn't a setting.
//     Times are counted from NOW, the game's moment when the DVR opened, on
//     both: PREVIOUS's future past it reads +0:05.
//     A move that can't go further (the oldest or newest frame) lands on
//     the end and the selected thumbnail bounces, its border blinking.
//     Each action is logged (what it did to the cursor).
//     The hints name the controls bound to those INTERFACE actions on the
//     gamepad used last (its profile's, layout's or SDL's names: A / X / B
//     LB RB on an Xbox pad, ✕ □ ○ L1 R1 on a PlayStation one), or the
//     keyboard's keys when it was used last (dvr_widget_name_keys).
//   - REWIND, the hotkey (held, Andrés 2026-12-02): rewinds as LEFT does in
//     the DVR, over the whole screen with no strip; let go, the game plays on
//     from there and what was rewound is gone (PREVIOUS stays as it is).
//     Nothing rewound: the DVR opens
//     (dvr_widget_rewind).
//   - HUD (no input, never pauses): the PLAY state icon after FORK FROM
//     HERE (state_widget), REWINDING while the hotkey rewinds, or a notification card saying why it didn't open.
//
// Split like every window: dvr_widget_prepare builds the strip's view from
// the history and dvr_widget_state fills its words (no GUI), dvr_widget_draw
// draws it and records what was clicked / tapped (and Space), and
// dvr_widget_apply acts on it (no GUI): the history's seek, play, watch,
// timeline, the holds. FORK FROM HERE is reported to the app (the time it
// happened, for the PLAY state icon and the screen effects).
//
// Kept behind these calls on purpose: the app's UI state is being reworked
// (ui-state) and rewires them without touching this file.

#include <cstdint>
#include <vector>

#include "core_rewind.h"
#include "dvr_view.h"
#include "retro_ui_controls.h"
#include "video_texture.h"

struct AppShell;
struct HudStack;
struct CoreSession;
#include "retro_ui_font.h"
struct InputFrame;
struct InputLayouts;
struct InputSdl;
struct InputSystem;
struct Localization;
struct Settings;

// What holds: a gamepad's or the keyboard's INTERFACE action, the mouse or a
// finger, or the keyboard's Space (not an action of the router).
enum class DvrHoldBy : uint8_t
{
    buttons,
    pointer,
    space,
};

struct DvrWidget
{
    bool       open = false;
    // The core's aspect ratio (its geometry's; 0: its pictures' own, pixels
    // square). The thumbnails take it, as the game is shown (Andrés, testing
    // round 3). The caller sets it every frame (SET_GEOMETRY may change it).
    float      core_aspect = 0.0f;

    // The strip.
    DvrView               view;
    std::vector<uint64_t> previews;   // frames with a thumbnail (every 5 s in CONTINUOUS, every snapshot); built at open
    uint64_t              preview_frames = 1;   // frames between two previews
    VideoTexture          thumbs[DVR_VIEW_MAX_THUMBS];
    uint64_t              thumb_frame[DVR_VIEW_MAX_THUMBS] = {};   // the preview each holds
    bool                  thumb_kept[DVR_VIEW_MAX_THUMBS] = {};    // made on PREVIOUS (frames before the fork: both)
    bool                  thumb_used[DVR_VIEW_MAX_THUMBS] = {};
    bool                  thumb_empty[DVR_VIEW_MAX_THUMBS] = {};   // it couldn't be made: not tried again, or the others would wait for it

    // LEFT / RIGHT: the last one pressed and since when (CONTINUOUS: 2x while
    // held; SNAPSHOTS: the next repeat).
    int32_t  held_direction = 0;
    uint64_t held_since_ms  = 0;
    uint64_t next_step_ms   = 0;
    uint64_t start_since_ms = 0;   // L held since (0: not): held, to the start
    bool     start_watching = false;   // ...it was playing forward when L went down: it plays on from there

    // CONTINUOUS: which way it plays (-1 back, 0 still, 1 forward). Forward at 1x
    // is the history's own playback (heard); back and 2x step through the
    // states, `play_frames` keeping the part of a frame that's due.
    int32_t  play_direction = 0;
    double   play_frames    = 0.0;
    uint64_t play_last_ms   = 0;
    bool     play_stepping  = false;   // forward, stepped at 2x (back to the playback when let go)

    // The keyboard was used last (the hints show its keys, Space is WATCH).
    bool keyboard = false;
    // The gamepad used last in the interface (a controller index, -1 none
    // yet: the first GUI gamepad), whose buttons the hints name.
    int32_t gamepad = -1;
    // What is being held (WATCH REPLAY or a way out; none: nothing), since
    // when and by what.
    DvrViewAction hold = DvrViewAction::none;
    uint64_t      hold_since_ms = 0;
    DvrHoldBy     hold_by = DvrHoldBy::buttons;
    bool          pointer_spent = false;   // the mouse's press already paused: not a hold of WATCH REPLAY too

    // FORK FROM HERE would lose PREVIOUS: the question is up. The DVR takes no
    // buttons meanwhile.
    bool asking = false;

    // The question was answered YES once this game: later forks replace PREVIOUS
    // without asking (Andrés, 2026-12-16: "sino cada Split pregunta"). CANCEL
    // leaves it false. dvr_widget_new_game clears it.
    bool replace_confirmed = false;

    // REWIND held: the history is open with no strip (`open` is false).
    bool rewinding = false;
    bool rewound   = false;   // it moved
    bool rewind_held = false; // the hotkey is down since a press already handled

    // The hints' control names (dvr_widget_name_keys): FORK FROM HERE,
    // WATCH REPLAY, RESUME GAME and the jumps' pair. "" = the RetroPad's.
    char key_accept[32] = {};
    char key_watch[32]  = {};
    char key_back[32]   = {};
    char key_pages[64]  = {};
    // Which face button each of those is (a gamepad's; none on the keyboard).
    RetroUiFace face_accept = RetroUiFace::none;
    RetroUiFace face_watch  = RetroUiFace::none;
    RetroUiFace face_back   = RetroUiFace::none;

    // A move hit an end of the history: the selected thumbnail bounces.
    int32_t  bump_direction = 0;   // -1 the oldest, 1 the newest
    uint64_t bump_ms        = 0;

    // Thumbnails cost a load and a frame, twice: with slow loads (bsnes,
    // 20 ms) they're spaced out so stepping stays smooth.
    uint64_t next_thumb_ms = 0;

    // Why it didn't open: a notification card for a few seconds (HUD).
    char     hud[96] = {};
    uint64_t hud_since_ms = 0;

    char     play_hint[64] = {};   // the strip's "DIRECTION · 2X" and its hold ring (dvr_widget_prepare)

    // The phone's strip held by a finger (dvr_view_draw_phone): CONTINUOUS moves
    // faster the further it is from where it went down; SNAPSHOTS moves a
    // snapshot per picture it slides.
    bool     dragging = false;
    uint64_t drag_last_ms = 0;
    double   drag_frames = 0.0;   // CONTINUOUS: the part of a frame due; SNAPSHOTS: of a picture

    char readout[16] = {};
    char recorded[48] = {};
    char mode[48]     = {};
    char resume_key[48] = {};    // the keys' names: "A"
    char fork_key[48]   = {};    // "B"
    char watch_key[48]   = {};   // "X"
};

// Opens the GUI. False (and the HUD says why) if there's nothing to go back to.
bool dvr_widget_open(DvrWidget* widget, CoreRewind* rewind, const Localization* strings, uint64_t now_ms);
// RESUME GAME: closes, the game as it was.
void dvr_widget_close(DvrWidget* widget, CoreRewind* rewind);

// Every frame, after input_update: the gamepads' and keyboard's actions
// while open (and, open or not, which gamepad was used last). Returns when
// FORK FROM HERE happened this frame (0: it did not).
uint64_t dvr_widget_update(DvrWidget* widget, CoreRewind* rewind, const InputFrame* frame, uint64_t now_ms);

// REWIND, every frame before the hotkeys act: `held` is the hotkey (false
// when anything but the game has the input). Only while the DVR is closed.
enum class DvrRewind : uint8_t
{
    none,
    rewinding,   // held
    played_on,   // let go: the game plays on from where it got (*played_from_ms)
    show_dvr,    // let go without having rewound anything: the DVR should open (or say why it can't)
};
DvrRewind dvr_widget_rewind(DvrWidget* widget, CoreRewind* rewind, bool held, uint64_t now_ms, uint64_t* played_from_ms);

// The question's CANCEL (a held SELECT: the app closes what's on top).
void dvr_widget_cancel_question(DvrWidget* widget);

// While open, before dvr_widget_prepare: names the hints' controls from the
// INTERFACE bindings of the gamepad used last, or the keyboard's.
void dvr_widget_name_keys(DvrWidget* widget, const InputSystem* input, const InputSdl* sdl, const InputLayouts* layouts);

// While open, in a frame (after app_shell_acquire, before the session's own
// upload): makes the next missing thumbnail.
void dvr_widget_upload(DvrWidget* widget, CoreRewind* rewind, CoreSession* session, AppShell* shell);

// What moves the picture in the DVR now, for the screen effects (the REWIND
// hotkey too: `rewinding`).
enum class DvrTape : uint8_t
{
    still,
    back,      // LEFT: played back at either speed, or snapshot after snapshot while held
    play,      // the recording watched at its own speed
    forward,   // RIGHT held: 2x, or snapshot after snapshot
};
DvrTape dvr_widget_tape(const DvrWidget* widget, const CoreRewind* rewind, uint64_t now_ms);

// Window pixels the strip takes at the bottom (0 when closed): the game is
// drawn above it.
float dvr_widget_strip_height(const DvrWidget* widget, const CoreRewind* rewind, int32_t scale);

// Every frame before dvr_widget_state: the GUI follows the history (closed
// when the game stopped) and, while open, the strip's view is built from the
// cursor. `touch_screen`: there is one; `by_buttons`: a
// gamepad or the keyboard drives (the button guide's driver), not a finger.
// By touch the strip's hints are buttons and the phone's LEGEND has no keys;
// by buttons both name the controls.
void dvr_widget_prepare(DvrWidget* widget, const CoreRewind* rewind, const Localization* strings, bool touch_screen, bool by_buttons,
                        uint64_t now_ms);

// What the strip shows besides its view (the widget's own, from prepare).
struct DvrWidgetState
{
    DvrViewText text;   // the header's words, the phone's buttons
    bool  phone = false;          // the phone UI: dvr_view_draw_phone, at the touch scale
    const Localization* strings = nullptr;
    bool asking = false;          // the question FORK FROM HERE asks is up
    float game_aspect = 4.0f / 3.0f;   // the game's picture (the phone's layout leaves it room)
};

// What a click / tap on the strip (or Space) did this frame.
struct DvrWidgetAction
{
    DvrViewAction press = DvrViewAction::none;
    RetroUiAnswer answer = RetroUiAnswer::none;   // the question's
    DvrViewAction held  = DvrViewAction::none;   // a way out held by the mouse or a finger
    int32_t       clicked = -1;      // a thumbnail clicked (-1 none): the cursor goes there
    bool          space_pressed = false;   // Space: WATCH REPLAY, PAUSE
    bool          space_down = false;
    bool          keyboard = false;  // Space was used: the hints name the keyboard's keys
    bool          dragging = false;  // the phone's strip held (dvr_view_draw_phone's)
    float         drag_from = 0.0f;
    float         drag_moved = 0.0f;
};

void dvr_widget_state(DvrWidgetState* state, const DvrWidget* widget, const CoreRewind* rewind, const Localization* strings, bool phone,
                      float game_aspect);

// The phone UI while the DVR is open: the game's room (window pixels) on a
// screen this size, the panel taking the rest (dvr_view_phone_areas).
// False when closed.
bool dvr_widget_phone_game_area(const DvrWidget* widget, const CoreRewind* rewind, float screen_width, float screen_height, int32_t scale,
                                float game_aspect, float* width, float* height);

// The strip, above every window.
void dvr_widget_draw(DvrWidget* widget, const DvrWidgetState* state, RetroUiFont* pixel_font, int32_t scale,
                     DvrWidgetAction* action);

// A click / tap: as the buttons do. Returns when FORK FROM HERE happened (0: it did not).
uint64_t dvr_widget_apply(DvrWidget* widget, CoreRewind* rewind, const DvrWidgetAction* action, uint64_t now_ms);

// Why it didn't open, as a notification card for a few seconds (hud_view).
void dvr_widget_add_hud(const DvrWidget* widget, HudStack* stack, uint64_t now_ms);

// For SETTINGS > GENERAL: AUTO measuring, or no savestates ("" = nothing: the
// mode in use is the caller's).
void dvr_widget_note(const CoreRewind* rewind, const Localization* strings, char* out, size_t out_size);

// A new game starts: the replace question is asked again.
void dvr_widget_new_game(DvrWidget* widget);

// Frees the thumbnails (the history goes with the game: core_session_stop).
void dvr_widget_destroy(DvrWidget* widget, AppShell* shell);
