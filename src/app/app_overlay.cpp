// The touch gamepad's loose buttons and menus in the app (app_overlay.h).

#include "app_overlay.h"

#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_files.h"
#include "core_config_editors.h"
#include "core_config_remap.h"
#include "host_fs.h"
#include "input_window.h"
#include "piccolo_text.h"

// The keys a button may play, in the list's order (letters, digits and F keys are added by number).
static const SDL_Keycode KEYS[] = {
    SDLK_RETURN, SDLK_ESCAPE, SDLK_SPACE, SDLK_TAB, SDLK_BACKSPACE, SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
    SDLK_LSHIFT, SDLK_LCTRL, SDLK_LALT, SDLK_RSHIFT, SDLK_RCTRL, SDLK_RALT, SDLK_INSERT, SDLK_DELETE, SDLK_HOME, SDLK_END,
    SDLK_PAGEUP, SDLK_PAGEDOWN, SDLK_COMMA, SDLK_PERIOD, SDLK_MINUS, SDLK_EQUALS, SDLK_SLASH,
};

struct HotkeyGlyph
{
    InputAction action;
    const char* glyph;
};

static const HotkeyGlyph HOTKEY_GLYPHS[] = {
    {InputAction::hotkey_menu, "quick_menu"}, {InputAction::hotkey_save_state, "save_state"},
    {InputAction::hotkey_load_state, "load_state"}, {InputAction::hotkey_slots, "states"},
    {InputAction::hotkey_fast_forward, "fast_forward"}, {InputAction::hotkey_rewind, "rewind"},
    {InputAction::hotkey_slow_motion, "slow_motion"}, {InputAction::hotkey_touch_controls, "gamepad"},
    {InputAction::hotkey_pause, "pause"}, {InputAction::hotkey_screenshot, "screenshot"},
    {InputAction::hotkey_reset, "reset"}, {InputAction::hotkey_dvr, "record"},
};

static void add_choice(OverlayChoices* choices, PadExtraKind kind, const char* id, const char* label,
                       const char* glyph)
{
    OverlayChoice choice;
    choice.id = id;
    choice.label = label;
    choice.glyph = glyph;
    choices->kinds[static_cast<int32_t>(kind)].push_back(choice);
}

static void add_key(OverlayChoices* choices, SDL_Keycode key)
{
    const char* name = SDL_GetKeyName(key);
    add_choice(choices, PadExtraKind::key, name, name, "");
}

// Everything a button may play with the core that runs, by its names.
static void list_choices(App* app, OverlayChoices* choices)
{
    *choices = OverlayChoices{};
    const Localization* strings = &app->strings;
    std::vector<RemapControl> controls;
    core_config_remap_port_controls(app->session.host, strings, 0, &controls);
    for (size_t i = 0; i < app->input.combos.size(); i++)
    {
        const InputCombo* combo = &app->input.combos[i];
        if (combo->core == app->input.core_name)
        {
            add_choice(choices, PadExtraKind::combo, combo->id.c_str(), core_config_combo_label(combo, &controls, strings).c_str(), "combo");
        }
    }
    for (size_t i = 0; i < app->input.macros.size(); i++)
    {
        const InputMacro* macro = &app->input.macros[i];
        if (macro->core == app->input.core_name)
        {
            add_choice(choices, PadExtraKind::macro, macro->id.c_str(), core_config_macro_label(macro, strings).c_str(), "macro");
        }
    }
    for (size_t i = 0; i < controls.size(); i++)
    {
        if (static_cast<uint32_t>(controls[i].action) < INPUT_PAD_BUTTON_COUNT)
        {
            add_choice(choices, PadExtraKind::turbo, std::to_string(static_cast<uint32_t>(controls[i].action)).c_str(), controls[i].label.c_str(),
                       "turbo");
        }
    }
    for (uint32_t a = 0; a < INPUT_ACTION_COUNT; a++)
    {
        InputAction action = static_cast<InputAction>(a);
        if (!input_action_is_fired_hotkey(action))
        {
            continue;
        }
        const char* glyph = "";
        for (size_t g = 0; g < sizeof(HOTKEY_GLYPHS) / sizeof(HOTKEY_GLYPHS[0]); g++)
        {
            glyph = HOTKEY_GLYPHS[g].action == action ? HOTKEY_GLYPHS[g].glyph : glyph;
        }
        add_choice(choices, PadExtraKind::hotkey, input_action_name(action), input_window_action_name(strings, action), glyph);
    }
    for (size_t k = 0; k < sizeof(KEYS) / sizeof(KEYS[0]); k++)
    {
        add_key(choices, KEYS[k]);
    }
    for (SDL_Keycode key = SDLK_A; key <= SDLK_Z; key++)
    {
        add_key(choices, key);
    }
    for (SDL_Keycode key = SDLK_0; key <= SDLK_9; key++)
    {
        add_key(choices, key);
    }
    for (SDL_Keycode key = SDLK_F1; key <= SDLK_F12; key++)
    {
        add_key(choices, key);
    }
    add_choice(choices, PadExtraKind::mouse, "left", piccolo_text(strings, Str::input_action_mouse_left), "mouse_left");
    add_choice(choices, PadExtraKind::mouse, "right", piccolo_text(strings, Str::input_action_mouse_right), "mouse_right");
    add_choice(choices, PadExtraKind::mouse, "middle", piccolo_text(strings, Str::input_action_mouse_middle), "");
}

// Once, with the folders known: the glyphs.
void app_overlay_init(App* app)
{
    std::string glyphs;
    if (!app->paths.root.empty())
    {
        glyphs = app->paths.root + "/glyphs";
        host_fs_make_directories(glyphs.c_str());
    }
    pad_glyphs_load(&app->input_state.onscreen_pad.glyphs, glyphs.c_str());
}

// ---------------------------------------------------------------------------
// Every frame

// Whether a button or menu is another than when they were named (moved only: the same one).
static bool extras_changed(const PadExtras* named, const PadExtras* extras)
{
    if (named->extras.size() != extras->extras.size())
    {
        return true;
    }
    for (size_t i = 0; i < extras->extras.size(); i++)
    {
        if (!pad_extra_same(&named->extras[i], &extras->extras[i]))
        {
            return true;
        }
    }
    return false;
}

// Before the pad is played: its layout follows the core, the folder and the
// game; its buttons' names are made again as play starts, and while it's edited
// when something changed, never during play (the list is about 150 strings).
// What a finger changed in EDIT LAYOUT is kept as it lifts.
void app_overlay_update(App* app)
{
    AppOverlay* overlay = &app->input_state.overlay;
    OnscreenPad* pad = &app->input_state.onscreen_pad;
    const char* folder = app->input.game_name.empty() ? "" : running_folder_name(app);
    bool another_game = false;
    if (overlay->scopes.core != app->input.core_name || overlay->scopes.game != app->input.game_name || overlay->scopes.folder != folder)
    {
        overlay->scopes.core = app->input.core_name;
        overlay->scopes.game = app->input.game_name;
        overlay->scopes.folder = folder;
        onscreen_pad_set_scopes(pad, &overlay->scopes);
        another_game = true;
    }
    for (int32_t f = 0; pad->editor.active && f < pad->fingers.count; f++)
    {
        if (pad->fingers.fingers[f].lifted)
        {
            onscreen_pad_keep_changes(pad);
            break;
        }
    }
    pad->run.forward_on = app->input_state.forward_latch.on;
    pad->extras_editable = !overlay->scopes.core.empty();
    bool playing = app->ui_derived.overlay_active;
    bool started = playing && !overlay->playing;
    overlay->playing = playing;
    bool unnamed = pad->faces.size() != pad->extras.extras.size();   // (another layout came)
    bool editing = pad->editor.active;
    bool picking = editing && pad->button_window.open;
    bool opened = (editing && !overlay->editing) || (picking && !overlay->picking);
    overlay->editing = editing;
    overlay->picking = picking;
    bool edited = editing && (opened || another_game || overlay->language != app->strings.language ||
                              extras_changed(&overlay->named, &pad->extras));
    if (pad->extras_editable && (unnamed || started || edited))
    {
        list_choices(app, &overlay->choices);
        overlay_faces(&overlay->choices, &pad->extras, &pad->faces);
        overlay->named = pad->extras;
        overlay->language = app->strings.language;
    }
}

static void send_key(App* app, const std::string* name, bool down)
{
    SDL_Event event = {};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.key = SDL_GetKeyFromName(name->c_str());
    event.key.scancode = SDL_GetScancodeFromKey(event.key.key, nullptr);
    event.key.down = down;
    if (event.key.key != SDLK_UNKNOWN)
    {
        core_session_handle_event(&app->session, &app->shell, &event, true);
    }
}

// After the router: the hotkeys and the mouse into its frame, the keys to the core.
void app_overlay_merge(App* app, InputFrame* frame)
{
    AppOverlay* overlay = &app->input_state.overlay;
    OverlayRun* run = &app->input_state.onscreen_pad.run;
    overlay_run_merge(run, frame);
    for (size_t k = overlay->keys_down.size(); k > 0; k--)
    {
        bool held = false;
        for (uint32_t h = 0; h < run->key_count; h++)
        {
            held = held || *run->keys[h] == overlay->keys_down[k - 1];
        }
        if (!held)
        {
            send_key(app, &overlay->keys_down[k - 1], false);
            overlay->keys_down.erase(overlay->keys_down.begin() + static_cast<long>(k - 1));
        }
    }
    for (uint32_t h = 0; h < run->key_count; h++)
    {
        bool sent = false;
        for (size_t k = 0; k < overlay->keys_down.size(); k++)
        {
            sent = sent || overlay->keys_down[k] == *run->keys[h];
        }
        if (!sent)
        {
            send_key(app, run->keys[h], true);
            overlay->keys_down.push_back(*run->keys[h]);
        }
    }
}

// ---------------------------------------------------------------------------
// What EDIT LAYOUT and OVERLAY BUTTON asked for

static void add_extra(App* app, PadExtraShape shape)
{
    OnscreenPad* pad = &app->input_state.onscreen_pad;
    if (pad->extras.extras.size() >= PAD_EXTRAS_MAX)
    {
        return;
    }
    PadExtra extra;
    extra.shape = shape;
    extra.action.kind = PadExtraKind::hotkey;
    extra.action.id = input_action_name(InputAction::hotkey_fast_forward);
    if (shape == PadExtraShape::ring)
    {
        extra.entries.push_back(extra.action);
        extra.action = PadExtraAction{};
    }
    pad->extras.extras.push_back(extra);
    pad->editor.picked = static_cast<int32_t>(pad->extras.extras.size()) - 1;
    onscreen_pad_place_extras(pad, true);
    if (shape != PadExtraShape::mouse_area)
    {
        overlay_window_open(&pad->button_window, pad->editor.picked);
    }
}

void app_overlay_apply(App* app, const OverlayWindowAction* action)
{
    OnscreenPad* pad = &app->input_state.onscreen_pad;
    overlay_window_apply(&pad->button_window, &pad->extras, action);   // (saved when the editor closes)
    if (action->save_element)
    {
        onscreen_pad_save_element(pad, static_cast<size_t>(pad->button_window.extra));
    }
    switch (action->element_press)
    {
    case OverlayElementPress::add:
        onscreen_pad_add_element(pad, static_cast<size_t>(pad->button_window.element));
        pad->button_window.open = false;   // (it is picked in the layout)
        break;
    case OverlayElementPress::remove:
        onscreen_pad_remove_element(pad, static_cast<size_t>(pad->button_window.element));
        pad->button_window.element = pad->button_window.element > 0 ? pad->button_window.element - 1 : 0;
        break;
    case OverlayElementPress::none:
        break;
    }
    PadEditorRequest request = pad->editor.active ? pad->editor.request : PadEditorRequest::none;
    pad->editor.request = PadEditorRequest::none;
    switch (request)
    {
    case PadEditorRequest::add_button:
        add_extra(app, PadExtraShape::button);
        break;
    case PadEditorRequest::add_menu:
        add_extra(app, PadExtraShape::ring);
        break;
    case PadEditorRequest::add_area:
        add_extra(app, PadExtraShape::mouse_area);
        break;
    case PadEditorRequest::add_kept:
        overlay_window_open_elements(&pad->button_window);
        break;
    case PadEditorRequest::change:
        if (pad->editor.picked >= 0 && static_cast<size_t>(pad->editor.picked) < pad->extras.extras.size() &&
            pad->extras.extras[static_cast<size_t>(pad->editor.picked)].shape != PadExtraShape::mouse_area)
        {
            overlay_window_open(&pad->button_window, pad->editor.picked);
        }
        break;
    case PadEditorRequest::none:
    case PadEditorRequest::reset:   // (onscreen_pad_apply's)
        break;
    }
}
