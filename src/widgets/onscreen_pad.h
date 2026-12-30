#pragma once

// The on-screen gamepad (Andrés, 2026-11-20): piccoletto's touch pad
// (retroui's pad_layout, the same layouts and EDIT LAYOUT) over the game.
//
//   - A controller like any other in the input router: "TOUCH PAD", a
//     device that hands a RetroPad (input_devices_set_retropad, as phones'
//     pads do). START joins a port; remaps, turbo, DEVICES all work on it.
//     The device, and AUTO hiding it, are touch_device.h's; the pad says
//     what the fingers hold and whether a finger touched.
//   - Landscape: over the picture. Upright: under the picture when it fits
//     (the picture is drawn in the space above it), else over its lower part
//     (a tall picture). Drawn the same everywhere (Andrés, 2026-11-26): the
//     theme's pad colors (one set per kind of part) at the FILL / BORDER /
//     LABEL opacities. While the pad shows, the space the game picture leaves
//     empty is the theme's pad_background at the BACKGROUND opacity, over
//     black (the screen's own color: app_picture.cpp's screen_color). The
//     opacities are the theme's own (ui_pad_*) until the user sets theirs
//     (EDIT LAYOUT's sliders, or SETTINGS > INPUT > ON-SCREEN GAMEPAD:
//     touch_pad_look_set), then those win for every theme.
//   - The middle row is SELECT and START. The menus open with the overlay's
//     ☰, one of its four squares (pad_squares.h).
//   - SHOW: AUTO (a touch screen: shown until a real gamepad plays, a tap
//     brings it back), ON, OFF.
//   - STYLE: AUTO (the default) looks like the game's controller, by its file's
//     extension, else by the core (layouts/*.cfg extensions =, cores =): only
//     its buttons, where it has them (the file's [touch]: retroui's
//     pad_arrangement.h); with none, the RetroPad. RETROPAD or a layout by name
//     otherwise.
//   - EDIT LAYOUT (SETTINGS > INPUT > OVERLAY): piccoletto's editor. SCOPE says
//     whose layout it is (touch_scopes.h): a whole one, the places and what was
//     added, in <settings>/touch_layouts.cfg; its sliders in the settings, in
//     the same layer. What plays is the most specific one there is.
//
// Fingers come from SDL's finger events (touch_fingers); with the mouse on
// a desktop (left button held), so it can be tried there too.
//
// Split like every window: onscreen_pad_state fills what it shows (no GUI),
// onscreen_pad_draw draws it and records what was pressed, and
// onscreen_pad_apply acts on it (no GUI): EDIT LAYOUT's save and sliders, the
// vibrations (a press, a slide onto another button, a button held, SLIDE GRACE's pulse:
// retroui's pad_grace.h). The fingers' RetroPad stays the
// pad's own state (the router gets it next frame, in onscreen_pad_update).

#include <cstdint>
#include <string>

#include "haptics.h"
#include "input_bindings.h"
#include "input_layouts.h"
#include "localization.h"
#include "overlay_run.h"
#include "overlay_window.h"
#include "pad_editor.h"
#include "pad_layouts.h"
#include "pad_squares.h"
#include "retro_ui_font.h"
#include "retropad.h"
#include "settings.h"
#include "settings_file.h"
#include "settings_view.h"   // SETTINGS_SCOPES
#include "touch_device.h"
#include "touch_fingers.h"
#include "touch_scopes.h"

union SDL_Event;

enum class OnscreenPadShow
{
    automatic,
    on,
    off,
};

struct OnscreenPad
{
    TouchFingers fingers;
    PadLayouts   layouts;
    PadEditor    editor;
    Haptics      haptics;
    SettingsFile store;         // touch_layouts.cfg, every scope's
    std::string  path;
    TouchScopes  scopes;        // what runs
    SettingLayer scope = SettingLayer::global;   // the one in force, or the one EDIT LAYOUT is on
    SettingsFile file;          // its layout, as pad_layouts.h reads it
    std::string  loaded;        // ... as text when it was loaded or last kept: EDIT LAYOUT keeps only what changed
    bool         unsaved = false;   // `store` has something the file doesn't
    RetroPad     pad;           // what the fingers held at the last draw: the router's next frame
    bool         touch_screen = false;   // there is one (at start, or a finger came since)
    OnscreenPadShow show = OnscreenPadShow::automatic;   // SHOW last frame: a change undoes what the player did by hand
    // Where it goes this frame (onscreen_pad_place): under the picture
    // (`below`, the picture keeps `picture_height` window pixels at the top)
    // or over it.
    bool         shown = false;
    bool         below = false;
    float        picture_height = 0.0f;
    PadLayoutId  layout = PadLayoutId::remote_overlay_landscape;   // the one shown
    PadPlacement placement;     // retroui's pad_layouts_place: the layout, its frame, the picture's room
    // STYLE (touch_pad_style): the controller it looks like; its labels point
    // into the InputLayouts it came from, which live as long as the app.
    PadStyle     style;
    bool         styled = false;   // false: the whole RetroPad
    std::string  style_name;       // the setting's value it was made from (AUTO: with the layout it picked)
    PadLook      look;             // this frame's opacities and corners (the theme's, the settings, or EDIT LAYOUT's sliders)
    PadButtonsLook buttons;        // the added buttons', menus' and squares' (onscreen_pad_follow, or EDIT LAYOUT's sliders)
    PadExtras                  extras;             // the loose buttons and menus of the layout
    PadExtras                  elements;           // the global elements (touch_scopes.h): copies of them go into any layout
    bool                       extras_editable = false;   // a core runs: their names are known
    PadExtrasPlay              extras_play;
    OverlayRun                 run;
    std::vector<PadExtraFaces> faces;
    PadGlyphs                  glyphs;
    OverlayWindow              button_window;   // OVERLAY BUTTON, over EDIT LAYOUT
    PadSquares   squares;         // the touch controls', STATISTICS' and ☰, pad or not
    uint32_t     grace_ms = 0;     // SLIDE GRACE (touch_pad_slide_grace), from the last draw's state
};

// STYLE: look like `layout` (a controller layout from layouts/: only its
// buttons, with its names, in its [touch] places if it has them, else the
// RetroPad's); nullptr = the whole RetroPad. `name` is what it was made from, kept to see it change.
void onscreen_pad_set_style(OnscreenPad* pad, const InputLayout* layout, const char* name);

// Loads the layouts (`settings_dir` "" = nothing saved) and opens the vibrator.
void onscreen_pad_init(OnscreenPad* pad, const char* settings_dir);
void onscreen_pad_shutdown(OnscreenPad* pad);

// Writes the layouts now, with what EDIT LAYOUT has changed so far (it stays
// open): piccolo may end without its DONE.
void onscreen_pad_save(OnscreenPad* pad);

// Another core, folder or game runs: its layout, the most specific there is.
// (One being edited is kept first.) What was held is let go.
void onscreen_pad_set_scopes(OnscreenPad* pad, const TouchScopes* scopes);
// EDIT LAYOUT's SCOPE: what was changed stays with the scope it was changed in,
// and `layer`'s layout (or the one under it) is edited from now on.
void onscreen_pad_pick_scope(OnscreenPad* pad, SettingLayer layer);
// Its RESET: the scope's own layout and look go, the ones under it show; GLOBAL's are the first ones again.
void onscreen_pad_reset_scope(OnscreenPad* pad, Settings* settings);
// No added button on another, upright nor sideways: the one just `added` (the
// last) gets a free place in both, else those stacked do.
void onscreen_pad_place_extras(OnscreenPad* pad, bool added);
// The global elements: the layout's `extra` into them, one of them into the layout (picked there), one away.
void onscreen_pad_save_element(OnscreenPad* pad, size_t extra);
void onscreen_pad_add_element(OnscreenPad* pad, size_t element);
void onscreen_pad_remove_element(OnscreenPad* pad, size_t element);
// While it is edited, a finger lifted: what it changed is the scope's from then on.
void onscreen_pad_keep_changes(OnscreenPad* pad);
// Whether the layer has a layout or a look of its own.
bool onscreen_pad_scope_own(const OnscreenPad* pad, const Settings* settings, SettingLayer layer);

// Every SDL event (fingers; the toolkit's screen size for their positions).
void onscreen_pad_event(OnscreenPad* pad, const SDL_Event* event, float display_width, float display_height);

// SHOW resolved: AUTO = a touch screen (seen at start, or a finger since).
bool onscreen_pad_enabled(const OnscreenPad* pad, OnscreenPadShow show);

// Every frame before it is placed: the added buttons' and squares' look and size, and the squares folded or not.
void onscreen_pad_follow(OnscreenPad* pad, const Settings* settings);

// EDIT LAYOUT off (Escape, DONE): saved, and the layout in force shows.
void onscreen_pad_edit_end(OnscreenPad* pad);

// Every frame before input_update: the touch device (touch_device.h) in the
// router while `enabled`, handed what the fingers held while `playing` (else
// nothing held); AUTO hides it when a real gamepad plays.
void onscreen_pad_update(OnscreenPad* pad, TouchDevice* touch, InputSystem* input, bool enabled, OnscreenPadShow show,
                         bool playing);

// Before the game is drawn: shown or not (`playing`: a game runs with no
// menu up, or EDIT LAYOUT), and where, for a picture of `aspect` (width /
// height) in a `width` x `height` window.
// Where its parts are, window pixels (all 0: not shown).
void onscreen_pad_bounds(const OnscreenPad* pad, float* x, float* y, float* width, float* height);
void onscreen_pad_place(OnscreenPad* pad, const TouchDevice* touch, bool playing, float aspect, float width, float height);

// Whether a finger at (x, y), window pixels, is the pad's: on one of its
// parts, or anywhere while EDIT LAYOUT is up. For what is
// drawn under the pad (STATISTICS' buttons).
bool onscreen_pad_has(OnscreenPad* pad, float x, float y);

struct OnscreenPadState
{
    PadEditorText editor_text;             // EDIT LAYOUT's words
    PadLook     look;                      // FILL / BORDER / LABEL / BACKGROUND OPACITY, 0..1, and SMOOTH
    PadEditorScope scopes[SETTINGS_SCOPES];   // EDIT LAYOUT's SCOPE row: the ones there are now
    SettingLayer   scope_layers[SETTINGS_SCOPES] = {};
    uint32_t       scope_count = 0;
    uint32_t       scope = 0;               // the one edited
    bool        vibrate = false;           // a buzz on each press (and the slides' ticks, the grace's pulse)
    uint32_t    slide_grace_ms = 0;        // SLIDE GRACE: a button slid off stays held this long (0: off)
    // What the game gets on the pad's port, from a gamepad or the keyboard too:
    // those parts light as under a finger (Andrés, 2026-12-26).
    RetroPad    lit;
};

struct OnscreenPadAction
{
    bool edit_done = false;      // EDIT LAYOUT's DONE
    bool look_changed = false;   // EDIT LAYOUT's sliders moved: `look` goes to the settings, in the scope's layer
    PadLook look;
    bool buttons_changed = false;   // ... and `buttons`
    PadButtonsLook buttons;
    bool reset = false;             // its RESET
    bool scope_picked = false;      // its SCOPE: `scope` from now on
    SettingLayer scope = SettingLayer::global;
    // With VIBRATE on (haptics.h): a press, a slide onto another button
    // (instead of the press's buzz), a button held by SLIDE GRACE (the pulse),
    // a finger that stays on a button, the d-pad's too (light ticks).
    bool buzz = false;
    bool cross = false;
    bool grace_held = false;
    bool button_held = false;
};

// The look as it is at `layer` (the theme's levels, or the settings' once the
// user set them): the pad's, and the browser page's. SettingLayer::game: the one in force.
PadLook onscreen_pad_look(const Settings* settings, SettingLayer layer);
// The layer whose look shows now: EDIT LAYOUT's scope, else the one in force.
SettingLayer onscreen_pad_look_layer(const OnscreenPad* pad);

void onscreen_pad_state(OnscreenPadState* state, const OnscreenPad* pad, const Settings* settings, const Localization* strings);

// The pad (or EDIT LAYOUT), over the game.
void onscreen_pad_draw(OnscreenPad* pad, const OnscreenPadState* state, RetroUiFont* pixel_font,
                       OnscreenPadAction* action);

// EDIT LAYOUT's DONE (saved), its SCOPE and RESET, its sliders (into `settings`,
// the scope's layer, and touch_pad_look_set), the buzz; while the look is the
// theme's, the settings rows are kept showing the theme's values.
void onscreen_pad_apply(OnscreenPad* pad, const OnscreenPadAction* action, Settings* settings);

// After the frame: the fingers' frame ends.
void onscreen_pad_end_frame(OnscreenPad* pad);

// EDIT LAYOUT on (the layout shown now, its SCOPE on the one it comes from);
// saved when DONE. The pad shows even if AUTO had hidden it.
void onscreen_pad_edit(OnscreenPad* pad, TouchDevice* touch, const Settings* settings);
