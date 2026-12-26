#include "onscreen_pad.h"

#include <cmath>
#include <cstdio>

#include <SDL3/SDL.h>

#include "input_devices.h"
#include "pad_layout.h"
#include "pixel_font_imgui.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "touch_ui.h"
#include "ui_toolkit.h"

// ---------------------------------------------------------------------------
// State

void onscreen_pad_init(OnscreenPad* pad, const char* settings_dir)
{
    pad_layouts_init(&pad->layouts);
    if (settings_dir[0] != '\0')
    {
        pad->path = std::string(settings_dir) + "/touch_layouts.cfg";
        settings_file_load(&pad->file, pad->path.c_str());   // (none yet: the defaults)
        pad_layouts_load_file(&pad->layouts, &pad->file);
        hud_squares_load(&pad->squares.place, &pad->file);
    }
    haptics_open(&pad->haptics);
    // A touch screen (AUTO): asked once here (SDL allocates the list); a
    // finger later says so too. Only screens (DIRECT): SDL lists touchpads
    // as touch devices too (a DualSense's, a laptop's; on KMS/DRM, evdev).
    int count = 0;
    SDL_TouchID* touches = SDL_GetTouchDevices(&count);
    pad->touch_screen = false;
    for (int i = 0; i < count; i++)
    {
        pad->touch_screen = pad->touch_screen || SDL_GetTouchDeviceType(touches[i]) == SDL_TOUCH_DEVICE_DIRECT;
    }
    SDL_free(touches);
}

void onscreen_pad_shutdown(OnscreenPad* pad)
{
    haptics_close(&pad->haptics);
}

void onscreen_pad_event(OnscreenPad* pad, const SDL_Event* event, float display_width, float display_height)
{
    // A touchpad's fingers (SDL lists those as touch devices too) aren't on
    // the screen: they neither show the pad (AUTO) nor press it.
    bool finger = event->type == SDL_EVENT_FINGER_DOWN || event->type == SDL_EVENT_FINGER_MOTION ||
                  event->type == SDL_EVENT_FINGER_UP || event->type == SDL_EVENT_FINGER_CANCELED;
    if (finger && SDL_GetTouchDeviceType(event->tfinger.touchID) != SDL_TOUCH_DEVICE_DIRECT)
    {
        return;
    }
    if (event->type == SDL_EVENT_FINGER_DOWN)
    {
        pad->touch_screen = true;
    }
    touch_fingers_event(&pad->fingers, event, display_width, display_height);
}

bool onscreen_pad_enabled(const OnscreenPad* pad, OnscreenPadShow show)
{
    if (show == OnscreenPadShow::on)
    {
        return true;
    }
    if (show == OnscreenPadShow::off)
    {
        return false;
    }
    return pad->touch_screen;   // AUTO
}

// The menus' entries that go on (FAST FORWARD): lit when the menu opens again.
static void follow_entries(OnscreenPad* pad)
{
    for (size_t i = 0; i < pad->faces.size(); i++)
    {
        for (size_t e = 0; e < pad->faces[i].entries.size(); e++)
        {
            pad->faces[i].entries[e].on = overlay_run_goes_on(&pad->run, i, e);
        }
    }
}

void onscreen_pad_update(OnscreenPad* pad, TouchDevice* touch, InputSystem* input, bool enabled, OnscreenPadShow show,
                         bool playing)
{
    bool finger_began = false;
    for (int32_t f = 0; f < pad->fingers.count; f++)
    {
        finger_began = finger_began || pad->fingers.fingers[f].began;
    }
    // The parts are played here, before touch_device_update reads pad->pad
    // (retroui's pad_layout_play): the pad never waits a frame for the
    // drawing, and a frame that isn't drawn lets go of what it held.
    // onscreen_pad_draw only draws what this found.
    if (pad->shown && !pad->editor.active)
    {
        float screen_width = 0.0f;
        float screen_height = 0.0f;
        ui_toolkit_screen_size(&screen_width, &screen_height);
        TouchUi ui;
        ui.scale = touch_ui_scale_for(screen_width, screen_height);
        ui.fingers = &pad->fingers;
        ui.pad = &pad->pad;
        ui.pad_grace_ms = pad->grace_ms;
        ui.now_ms = SDL_GetTicks();
        PadFrame frame = pad->placement.frame;
        // The loose buttons first: a finger that goes down on one isn't the pad's.
        pad_extras_play(&pad->extras, &pad->extras_play, &pad->fingers, touch_ui_width(&ui), touch_ui_height(&ui),
                        static_cast<float>(ui.scale), ui.now_ms);
        overlay_run_update(&pad->run, &pad->extras, &pad->extras_play, input);
        pad_layout_play(&ui, &frame, pad_layouts_get(&pad->layouts, pad->layout));
        pad->pad.buttons = static_cast<uint16_t>(pad->pad.buttons | pad->run.buttons);
    }
    else
    {
        pad->pad = RetroPad{};
        pad->extras_play = PadExtrasPlay{};
        overlay_run_clear(&pad->run);
    }
    follow_entries(pad);
    touch_device_update(touch, input, enabled, show == OnscreenPadShow::automatic, finger_began,
                        playing && !pad->editor.active, &pad->pad);
}

// A controller layout's labels by SDL position (InputMapControl) onto the
// RetroPad: the bottom face button is B, the right one A, and so on (the
// same places input_bindings maps a real gamepad to).
struct StyleButton
{
    InputMapControl control;
    RetroPadButton  button;
};

static const StyleButton STYLE_BUTTONS[] = {
    {InputMapControl::south, RetroPadButton::b},           {InputMapControl::east, RetroPadButton::a},
    {InputMapControl::west, RetroPadButton::y},            {InputMapControl::north, RetroPadButton::x},
    {InputMapControl::left_shoulder, RetroPadButton::l},   {InputMapControl::right_shoulder, RetroPadButton::r},
    {InputMapControl::left_trigger, RetroPadButton::l2},   {InputMapControl::right_trigger, RetroPadButton::r2},
    {InputMapControl::back, RetroPadButton::select},       {InputMapControl::start, RetroPadButton::start},
    {InputMapControl::left_stick, RetroPadButton::l3},     {InputMapControl::right_stick, RetroPadButton::r3},
};

void onscreen_pad_set_style(OnscreenPad* pad, const InputLayout* layout, const char* name)
{
    pad->style_name = name;
    pad->style = PadStyle{};
    pad->styled = layout != nullptr;
    // The layout file's own buttons and places ([touch]), else the whole RetroPad's.
    PadArrangement arrangement;
    if (layout != nullptr)
    {
        arrangement.edits = layout->id.substr(layout->id.rfind('/') + 1);   // (the model's name, unless the file says another)
        for (size_t r = 0; r < layout->touch.size(); r++)
        {
            pad_arrangement_set(&arrangement, layout->touch[r].key.c_str(), layout->touch[r].value.c_str());
        }
    }
    pad_layouts_arrange(&pad->layouts, &arrangement, &pad->file);
    if (layout == nullptr)
    {
        return;
    }
    if (arrangement.face != PadFace::none)
    {
        pad_arrangement_style(&pad->layouts.arrangement, &pad->style);   // for a tall picture: the RetroPad with its letters
        return;
    }
    for (size_t i = 0; i < sizeof(STYLE_BUTTONS) / sizeof(STYLE_BUTTONS[0]); i++)
    {
        const std::string* label = &layout->labels[static_cast<int32_t>(STYLE_BUTTONS[i].control)];
        if (!label->empty())
        {
            pad->style.labels[static_cast<int32_t>(STYLE_BUTTONS[i].button)] = label->c_str();
        }
    }
    if (layout->dpad)
    {
        // The arrows stay ("": the part's own label).
        pad->style.labels[static_cast<int32_t>(RetroPadButton::up)] = "";
        pad->style.labels[static_cast<int32_t>(RetroPadButton::down)] = "";
        pad->style.labels[static_cast<int32_t>(RetroPadButton::left)] = "";
        pad->style.labels[static_cast<int32_t>(RetroPadButton::right)] = "";
    }
    pad->style.sticks = layout->sticks > 0;
    pad->style.six_face = layout->six_face;
}

void onscreen_pad_place(OnscreenPad* pad, const TouchDevice* touch, bool playing, float aspect, float width, float height)
{
    pad->shown = pad->editor.active || (touch_device_visible(touch) && playing);
    // Landscape over the picture; upright under it if it fits, else over a
    // tall picture (retroui decides, the same as piccoletto's REMOTE PLAY).
    float block = static_cast<float>(touch_ui_scale_for(width, height));
    pad->placement = pad_layouts_place(&pad->layouts, width / block, height / block, aspect,
                                       hud_squares_gap(&pad->squares.place));
    pad->layout = pad->placement.id;
    pad->below = pad->shown && pad->placement.below;
    pad->picture_height = pad->below ? pad->placement.picture_height * block : height;
}

bool onscreen_pad_has(OnscreenPad* pad, float x, float y)
{
    if (!pad->shown)
    {
        return false;
    }
    if (pad->editor.active)
    {
        return true;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    float block = static_cast<float>(touch_ui_scale_for(screen_width, screen_height));
    for (size_t i = 0; i < pad->extras.extras.size() && i < PAD_EXTRAS_MAX; i++)
    {
        if (pad->extras_play.plays[i].held && pad_extra_is_menu(&pad->extras.extras[i]))
        {
            return true;   // an open menu: its finger goes anywhere
        }
    }
    if (pad_extras_at(&pad->extras, x / block, y / block, std::floor(screen_width / block), std::floor(screen_height / block)) >= 0)
    {
        return true;
    }
    return pad_layout_part_at(&pad->placement.frame, pad_layouts_get(&pad->layouts, pad->layout), x / block, y / block);
}

// The theme's levels (ui_pad_*, in the settings with the rest of the palette)
// or the user's own (touch_pad_*), whichever is in force (touch_pad_look_set).
PadLook onscreen_pad_look(const Settings* settings)
{
    const char* fill = PICCOLO_UI_PAD_FILL;
    const char* border = PICCOLO_UI_PAD_BORDER;
    const char* labels = PICCOLO_UI_PAD_LABELS;
    const char* background = PICCOLO_UI_PAD_BACKGROUND;
    if (settings_get_bool(settings, PICCOLO_TOUCH_PAD_LOOK_SET))
    {
        fill = PICCOLO_TOUCH_PAD_OPACITY;
        border = PICCOLO_TOUCH_PAD_BORDER_OPACITY;
        labels = PICCOLO_TOUCH_PAD_LABEL_OPACITY;
        background = PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY;
    }
    PadLook look;
    look.fill = static_cast<float>(settings_get_int(settings, fill)) / 100.0f;
    look.border = static_cast<float>(settings_get_int(settings, border)) / 100.0f;
    look.labels = static_cast<float>(settings_get_int(settings, labels)) / 100.0f;
    look.background = static_cast<float>(settings_get_int(settings, background)) / 100.0f;
    look.smooth = settings_get_bool(settings, PICCOLO_TOUCH_PAD_SMOOTH);
    return look;
}

void onscreen_pad_state(OnscreenPadState* state, const Settings* settings, const Localization* strings)
{
    PadEditorText* words = &state->editor_text;
    words->title = piccolo_text(strings, Str::input_touch_pad_edit);
    words->opacity = piccolo_text(strings, Str::pad_edit_opacity);
    words->look = piccolo_text(strings, Str::pad_edit_look);
    words->fill = piccolo_text(strings, Str::pad_edit_fill);
    words->border = piccolo_text(strings, Str::pad_edit_border);
    words->labels = piccolo_text(strings, Str::pad_edit_labels);
    words->background = piccolo_text(strings, Str::pad_edit_background);
    words->rounding = piccolo_text(strings, Str::pad_edit_rounding);
    words->smooth = piccolo_text(strings, Str::pad_edit_smooth);
    words->snap = piccolo_text(strings, Str::pad_edit_snap);
    words->reset = piccolo_text(strings, Str::pad_edit_reset);
    words->done = piccolo_text(strings, Str::pad_edit_done);
    words->add_button = piccolo_text(strings, Str::overlay_add_button);
    words->add_menu = piccolo_text(strings, Str::overlay_add_menu);
    words->add_area = piccolo_text(strings, Str::overlay_add_area);
    words->change = piccolo_text(strings, Str::overlay_edit);
    words->remove = piccolo_text(strings, Str::overlay_delete);
    words->block = piccolo_text(strings, Str::pad_edit_squares);
    // In PadGroup's order.
    const Str GROUPS[PAD_GROUP_COUNT] = {Str::pad_edit_group_left_shoulders, Str::pad_edit_group_right_shoulders,
                                         Str::pad_edit_group_dpad,           Str::pad_edit_group_face,
                                         Str::pad_edit_group_center,         Str::pad_edit_group_left_stick,
                                         Str::pad_edit_group_right_stick,    Str::pad_edit_group_second_dpad,
                                         Str::pad_edit_group_keypad};
    for (int32_t g = 0; g < PAD_GROUP_COUNT; g++)
    {
        words->groups[g] = piccolo_text(strings, GROUPS[g]);
    }
    state->look = onscreen_pad_look(settings);
    state->vibrate = settings_get_bool(settings, PICCOLO_TOUCH_PAD_VIBRATE);
    state->slide_grace_ms = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_TOUCH_PAD_SLIDE_GRACE));
}

void onscreen_pad_end_frame(OnscreenPad* pad)
{
    touch_fingers_end_frame(&pad->fingers);
}

// ---------------------------------------------------------------------------
// Drawing

// Whether a finger is on a button, the d-pad's too: not a stick (it's held to
// be moved), nor a button only SLIDE GRACE holds (it has its own pulse).
static bool button_under_finger(const PadLayout* layout)
{
    for (int32_t i = 0; i < layout->count && i < PAD_MAX_PARTS; i++)
    {
        uint32_t bit = 1u << static_cast<uint32_t>(i);
        if (layout->parts[i].kind == PadPartKind::button && (layout->held & ~layout->grace.graced & bit) != 0)
        {
            return true;
        }
    }
    return false;
}

// A loose button under a finger (an open menu ticks by its entries, a mouse area not at all).
static bool extra_button_held(const OnscreenPad* pad)
{
    for (size_t i = 0; i < pad->extras.extras.size() && i < PAD_EXTRAS_MAX; i++)
    {
        if (pad->extras_play.plays[i].held && pad->extras.extras[i].shape == PadExtraShape::button)
        {
            return true;
        }
    }
    return false;
}

void onscreen_pad_draw(OnscreenPad* pad, const OnscreenPadState* state, RetroUiFont* pixel_font,
                       OnscreenPadAction* action)
{
    *action = {};
    // OVERLAY BUTTON has the screen: the editor comes back when it closes.
    if (!pad->shown || (pad->editor.active && pad->button_window.open))
    {
        return;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = touch_ui_scale_for(screen_width, screen_height);
    ui.palette = *retro_ui_palette();
    ui.fingers = &pad->fingers;
    ui.pad = &pad->pad;
    pad->grace_ms = state->slide_grace_ms;   // for the next onscreen_pad_update
    // The same look in every layout, upright or sideways, under the picture
    // or over it (Andrés, 2026-11-26): the theme's levels, or the settings'
    // once set, which EDIT LAYOUT's sliders change (they reach the settings
    // in onscreen_pad_apply).
    pad->look = state->look;
    pad->look.rounding = pad->layouts.rounding;
    pad->editor.look = &pad->look;
    pad->editor.rounding = pad->layouts.rounding;
    for (int32_t i = 0; i < PAD_LAYOUT_COUNT; i++)
    {
        pad->layouts.layouts[i].look = &pad->look;
        // (An arranged layout has only its controller's parts, with their letters.)
        PadLayoutId id = static_cast<PadLayoutId>(i);
        bool arranged = id == PadLayoutId::arranged_below || id == PadLayoutId::arranged_overlay_landscape;
        pad->layouts.layouts[i].style = pad->styled && !arranged ? &pad->style : nullptr;
    }
    PadLayout* layout = pad_layouts_get(&pad->layouts, pad->layout);
    layout->menu_label = nullptr;     // (no menu nor action button: the ☰ is pad_squares.h's)
    layout->action_label = nullptr;
    PadFrame frame = pad->placement.frame;
    // The overlay window takes the taps meanwhile (nothing under it reacts).
    touch_ui_begin_overlay(&ui, "##onscreen_pad");
    if (pad->editor.active)
    {
        retro_ui_bring_window_to_front();   // EDIT LAYOUT: above everything
    }
    if (pad->editor.active)
    {
        pad->editor.text = state->editor_text;
        pad->editor.extras = pad->extras_editable ? &pad->extras : nullptr;
        pad->editor.faces = &pad->faces;
        pad->editor.glyphs = &pad->glyphs;
        // The four squares move as one.
        const StatsHudRect* row = &pad->squares.row;
        float block = pad->squares.block;
        PadEditorBlock squares;
        squares.rect = PadExtraRect{row->x / block, row->y / block, row->width / block, row->height / block};
        squares.rounding = &pad->squares.place.rounding;
        pad->editor.block = pad->squares.shown ? &squares : nullptr;
        if (pad_editor_draw(&pad->editor, &ui, &frame, layout))
        {
            action->edit_done = true;
        }
        pad->editor.block = nullptr;
        if (squares.reset)
        {
            hud_squares_reset(&pad->squares.place, screen_width, screen_height);
        }
        else if (squares.dx != 0.0f || squares.dy != 0.0f)
        {
            hud_squares_move(&pad->squares.place, row, squares.dx, squares.dy, screen_width, screen_height);
        }
        if (pad->editor.look_changed)
        {
            pad->editor.look_changed = false;
            action->look_changed = true;
            action->look = pad->look;
        }
    }
    else
    {
        pad_layout_draw(&ui, &frame, layout);
        pad_extras_draw(&ui, &pad->extras, &pad->faces, &pad->glyphs, &pad->extras_play, &pad->look);
        // A slide onto another button ticks instead of buzzing (its new
        // button counts as a press too).
        action->cross = state->vibrate && pad->fingers.crossings > 0;
        action->buzz = state->vibrate && pad->fingers.presses > 0 && !action->cross;
        action->grace_held = state->vibrate && layout->grace.graced != 0;
        action->button_held = state->vibrate && (button_under_finger(layout) || extra_button_held(pad));
    }
    touch_ui_end_screen();
}

// ---------------------------------------------------------------------------
// Apply

static void save_layouts(OnscreenPad* pad)
{
    if (pad->path.empty())
    {
        return;
    }
    pad_layouts_save_file(&pad->layouts, &pad->file);
    hud_squares_save(&pad->squares.place, &pad->file);
    settings_file_save(&pad->file, pad->path.c_str(), "piccolo's on-screen gamepad layouts (EDIT LAYOUT)");
}

void onscreen_pad_edit_end(OnscreenPad* pad)
{
    if (pad->editor.active)
    {
        pad->editor.active = false;
        save_layouts(pad);
    }
}

void onscreen_pad_edit(OnscreenPad* pad, TouchDevice* touch)
{
    pad->editor = PadEditor{};
    pad->editor.active = true;
    touch_device_show(touch);
}

// `key` takes `theme_key`'s value (only when it differs: a set marks the
// settings changed).
static void follow_level(Settings* settings, const char* key, const char* theme_key)
{
    int32_t level = settings_get_int(settings, theme_key);
    if (settings_get_int(settings, key) != level)
    {
        settings_set_int(settings, SettingLayer::global, key, level);
    }
}

void onscreen_pad_apply(OnscreenPad* pad, const OnscreenPadAction* action, Settings* settings)
{
    if (action->look_changed)
    {
        const char* const keys[] = {PICCOLO_TOUCH_PAD_OPACITY, PICCOLO_TOUCH_PAD_BORDER_OPACITY, PICCOLO_TOUCH_PAD_LABEL_OPACITY,
                                    PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY};
        const float values[] = {action->look.fill, action->look.border, action->look.labels, action->look.background};
        bool levels = false;
        for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        {
            int32_t level = static_cast<int32_t>(std::lround(values[i] * 100.0f));
            if (settings_get_int(settings, keys[i]) != level)
            {
                settings_set_int(settings, SettingLayer::global, keys[i], level);
                levels = true;
            }
        }
        if (levels)
        {
            // From now on these win for every theme (SMOOTH alone leaves the theme's).
            settings_set_bool(settings, SettingLayer::global, PICCOLO_TOUCH_PAD_LOOK_SET, true);
        }
        settings_set_bool(settings, SettingLayer::global, PICCOLO_TOUCH_PAD_SMOOTH, action->look.smooth);
    }
    // The theme's look in force: the settings rows show its values.
    if (!settings_get_bool(settings, PICCOLO_TOUCH_PAD_LOOK_SET))
    {
        follow_level(settings, PICCOLO_TOUCH_PAD_OPACITY, PICCOLO_UI_PAD_FILL);
        follow_level(settings, PICCOLO_TOUCH_PAD_BORDER_OPACITY, PICCOLO_UI_PAD_BORDER);
        follow_level(settings, PICCOLO_TOUCH_PAD_LABEL_OPACITY, PICCOLO_UI_PAD_LABELS);
        follow_level(settings, PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY, PICCOLO_UI_PAD_BACKGROUND);
    }
    if (action->edit_done)
    {
        onscreen_pad_edit_end(pad);
    }
    uint64_t now_ms = SDL_GetTicks();
    if (action->cross)
    {
        haptics_cross(&pad->haptics, now_ms);
    }
    if (action->buzz)
    {
        haptics_buzz(&pad->haptics);
    }
    // The pulse: on while a button is held by grace, off with the pad
    // hidden or VIBRATE off (the action is all false then).
    haptics_hold(&pad->haptics, action->grace_held, now_ms);
    haptics_keep(&pad->haptics, action->button_held, action->buzz || action->cross, now_ms);
    haptics_update(&pad->haptics, now_ms);
}
