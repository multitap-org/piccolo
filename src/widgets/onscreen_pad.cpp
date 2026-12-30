#include "onscreen_pad.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "host_fs.h"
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
// The layout: whose it is, loaded and kept

static const char* const EXTRAS_SECTION = "buttons";
static const char* const FILE_COMMENT = "piccolo's on-screen gamepad layouts (EDIT LAYOUT)";

// What is on the screen now as a layout's file.
static void collect(const OnscreenPad* pad, SettingsFile* layout)
{
    *layout = pad->file;   // (the styles that aren't shown stay in it)
    pad_layouts_save_file(&pad->layouts, layout);
    hud_squares_save(&pad->squares.place, layout);
    pad_extras_save(&pad->extras, layout, EXTRAS_SECTION);
}

static std::string layout_text(const SettingsFile* layout)
{
    std::string text;
    settings_file_to_text(layout, nullptr, &text);
    return text;
}

static void remember_loaded(OnscreenPad* pad)
{
    SettingsFile layout;
    collect(pad, &layout);
    pad->loaded = layout_text(&layout);
}

// A hotkey under its name before (hotkey.quick_menu: MENU's since
// 2026-12-21) gets today's, so the editor finds its choice, label and glyph.
static void current_hotkey_name(PadExtraAction* action)
{
    InputAction hotkey = InputAction::count;
    if (action->kind == PadExtraKind::hotkey && input_action_parse(action->id.c_str(), &hotkey))
    {
        action->id = input_action_name(hotkey);
    }
}

// The layout `layer` sees: its own, or the most specific one under it.
static void load_layout(OnscreenPad* pad, SettingLayer layer)
{
    touch_scope_read(&pad->store, &pad->scopes, touch_scope_in_force(&pad->store, &pad->scopes, layer), &pad->file);
    pad_layouts_load_file(&pad->layouts, &pad->file);
    hud_squares_load(&pad->squares.place, &pad->file);
    pad_extras_load(&pad->extras, &pad->file, EXTRAS_SECTION);
    for (size_t e = 0; e < pad->extras.extras.size(); e++)
    {
        PadExtra* extra = &pad->extras.extras[e];
        current_hotkey_name(&extra->action);
        for (size_t n = 0; n < extra->entries.size(); n++)
        {
            current_hotkey_name(&extra->entries[n]);
        }
    }
    onscreen_pad_place_extras(pad, false);
    pad->extras_play = PadExtrasPlay{};
    overlay_run_clear(&pad->run);
    pad_editor_unpick(&pad->editor);
    pad->button_window.open = false;
    pad->faces.clear();   // (another set's: the app names this one's)
    remember_loaded(pad);
}

static void save_store(OnscreenPad* pad)
{
    if (pad->unsaved && !pad->path.empty())
    {
        settings_file_save(&pad->store, pad->path.c_str(), FILE_COMMENT);
    }
    pad->unsaved = false;
}

void onscreen_pad_place_extras(OnscreenPad* pad, bool added)
{
    float across = 0.0f;
    float down = 0.0f;
    ui_toolkit_screen_size(&across, &down);
    if (across <= 0.0f || down <= 0.0f)
    {
        return;
    }
    // In the pad's retro pixels, the same size either way up.
    float block = static_cast<float>(touch_ui_scale_for(across, down));
    float shorter = std::floor(std::fmin(across, down) / block);
    float longer = std::floor(std::fmax(across, down) / block);
    if (added)
    {
        pad_extras_find_place(&pad->extras, pad->extras.extras.size() - 1, shorter, longer);
        pad_extras_find_place(&pad->extras, pad->extras.extras.size() - 1, longer, shorter);
    }
    else
    {
        pad_extras_unstack(&pad->extras, shorter, longer);
        pad_extras_unstack(&pad->extras, longer, shorter);
    }
}

static void keep_elements(OnscreenPad* pad)
{
    pad_extras_save(&pad->elements, &pad->store, TOUCH_ELEMENTS_SECTION);
    pad->unsaved = true;
}

void onscreen_pad_save_element(OnscreenPad* pad, size_t extra)
{
    std::vector<PadExtra>* elements = &pad->elements.extras;
    if (extra >= pad->extras.extras.size())
    {
        return;
    }
    size_t at = pad_extras_keep_index(&pad->elements, &pad->extras.extras[extra]);
    if (at < elements->size())
    {
        (*elements)[at] = pad->extras.extras[extra];
    }
    else if (at < PAD_EXTRAS_MAX)
    {
        elements->push_back(pad->extras.extras[extra]);
    }
    keep_elements(pad);
}

void onscreen_pad_add_element(OnscreenPad* pad, size_t element)
{
    if (element >= pad->elements.extras.size() || pad->extras.extras.size() >= PAD_EXTRAS_MAX)
    {
        return;
    }
    pad->extras.extras.push_back(pad->elements.extras[element]);
    pad_extras_share(&pad->extras, pad->buttons.size, pad->buttons.rounding);   // (this layout's size, before it gets a place)
    onscreen_pad_place_extras(pad, true);
    pad_editor_unpick(&pad->editor);
    pad->editor.picked = static_cast<int32_t>(pad->extras.extras.size()) - 1;
}

void onscreen_pad_remove_element(OnscreenPad* pad, size_t element)
{
    if (element < pad->elements.extras.size())
    {
        pad->elements.extras.erase(pad->elements.extras.begin() + static_cast<long>(element));
        keep_elements(pad);
    }
}

void onscreen_pad_keep_changes(OnscreenPad* pad)
{
    SettingsFile layout;
    collect(pad, &layout);
    std::string text = layout_text(&layout);
    if (text == pad->loaded)
    {
        return;
    }
    touch_scope_write(&pad->store, &pad->scopes, pad->scope, &layout);
    pad->file = layout;
    pad->loaded = text;
    pad->unsaved = true;
}

void onscreen_pad_save(OnscreenPad* pad)
{
    if (pad->editor.active)
    {
        onscreen_pad_keep_changes(pad);
        save_store(pad);
    }
}

void onscreen_pad_set_scopes(OnscreenPad* pad, const TouchScopes* scopes)
{
    onscreen_pad_save(pad);   // (the game closed under the editor)
    pad->scopes = *scopes;
    pad->scope = touch_scope_in_force(&pad->store, &pad->scopes, SettingLayer::game);
    load_layout(pad, SettingLayer::game);
}

void onscreen_pad_pick_scope(OnscreenPad* pad, SettingLayer layer)
{
    onscreen_pad_keep_changes(pad);
    pad->scope = layer;
    load_layout(pad, layer);
}

static const char* const LOOK_KEYS[] = {PICCOLO_TOUCH_PAD_OPACITY, PICCOLO_TOUCH_PAD_BORDER_OPACITY, PICCOLO_TOUCH_PAD_LABEL_OPACITY,
                                        PICCOLO_TOUCH_PAD_BACKGROUND_OPACITY};
static const char* const OTHER_LOOK_KEYS[] = {PICCOLO_TOUCH_PAD_LOOK_SET, PICCOLO_TOUCH_PAD_SMOOTH, PICCOLO_TOUCH_BUTTONS_FILL,
                                              PICCOLO_TOUCH_BUTTONS_BORDER, PICCOLO_TOUCH_BUTTONS_LABELS, PICCOLO_TOUCH_BUTTONS_SIZE,
                                              PICCOLO_TOUCH_BUTTONS_ROUNDING};
constexpr size_t LOOK_KEY_COUNT = sizeof(LOOK_KEYS) / sizeof(LOOK_KEYS[0]);
constexpr size_t OTHER_LOOK_KEY_COUNT = sizeof(OTHER_LOOK_KEYS) / sizeof(OTHER_LOOK_KEYS[0]);

void onscreen_pad_reset_scope(OnscreenPad* pad, Settings* settings)
{
    for (size_t i = 0; i < LOOK_KEY_COUNT; i++)
    {
        settings_reset(settings, pad->scope, LOOK_KEYS[i]);
    }
    for (size_t i = 0; i < OTHER_LOOK_KEY_COUNT; i++)
    {
        settings_reset(settings, pad->scope, OTHER_LOOK_KEYS[i]);
    }
    if (pad->scope != SettingLayer::global)
    {
        touch_scope_drop(&pad->store, &pad->scopes, pad->scope);
        pad->unsaved = true;
        load_layout(pad, pad->scope);
        return;
    }
    // GLOBAL has nothing under it: this STYLE's first places, and nothing added.
    pad_layouts_reset(&pad->layouts);
    hud_squares_reset(&pad->squares.place);
    pad->extras.extras.clear();
    pad->faces.clear();
    pad_editor_unpick(&pad->editor);
    onscreen_pad_keep_changes(pad);
}

bool onscreen_pad_scope_own(const OnscreenPad* pad, const Settings* settings, SettingLayer layer)
{
    if (touch_scope_has(&pad->store, &pad->scopes, layer))
    {
        return true;
    }
    bool own = false;
    for (size_t i = 0; i < LOOK_KEY_COUNT; i++)
    {
        own = own || settings_get_layer(settings, layer, LOOK_KEYS[i]) != nullptr;
    }
    for (size_t i = 0; i < OTHER_LOOK_KEY_COUNT; i++)
    {
        own = own || settings_get_layer(settings, layer, OTHER_LOOK_KEYS[i]) != nullptr;
    }
    return own;
}

// The loose buttons were in a file of their own, by core and game, until
// EDIT LAYOUT had its SCOPE (2026-12-26): each set goes into a layout of that
// scope, a copy of GLOBAL's with it. Once: the old file gets another name.
static void take_old_buttons(OnscreenPad* pad, const char* settings_dir)
{
    constexpr const char* OLD = "buttons:";
    std::string path = std::string(settings_dir) + "/overlay_buttons.cfg";
    SettingsFile old;
    if (!host_fs_exists(path.c_str()) || !settings_file_load(&old, path.c_str()))
    {
        return;
    }
    for (size_t s = 0; s < old.sections.size(); s++)
    {
        const std::string* name = &old.sections[s].name;
        if (name->compare(0, std::strlen(OLD), OLD) != 0)
        {
            continue;
        }
        TouchScopes scopes;
        scopes.core = name->substr(std::strlen(OLD));
        size_t slash = scopes.core.find('/');
        SettingLayer layer = SettingLayer::core;
        if (slash != std::string::npos)
        {
            layer = SettingLayer::game;
            scopes.game = scopes.core.substr(slash + 1);
            scopes.core.erase(slash);
        }
        SettingsFile layout;
        touch_scope_read(&pad->store, &scopes, SettingLayer::global, &layout);
        PadExtras extras;
        pad_extras_load(&extras, &old, name->c_str());
        pad_extras_save(&extras, &layout, EXTRAS_SECTION);
        touch_scope_write(&pad->store, &scopes, layer, &layout);
        pad->unsaved = true;
    }
    if (!pad->unsaved || settings_file_save(&pad->store, pad->path.c_str(), FILE_COMMENT))
    {
        pad->unsaved = false;
        host_fs_rename(path.c_str(), (path + ".old").c_str());
    }
}

// ---------------------------------------------------------------------------
// State

void onscreen_pad_init(OnscreenPad* pad, const char* settings_dir)
{
    pad_layouts_init(&pad->layouts);
    if (settings_dir[0] != '\0')
    {
        pad->path = std::string(settings_dir) + "/touch_layouts.cfg";
        settings_file_load(&pad->store, pad->path.c_str());   // (none yet: the defaults)
        take_old_buttons(pad, settings_dir);
        pad_extras_load(&pad->elements, &pad->store, TOUCH_ELEMENTS_SECTION);
        load_layout(pad, SettingLayer::global);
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
    onscreen_pad_save(pad);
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

void onscreen_pad_bounds(const OnscreenPad* pad, float* x, float* y, float* width, float* height)
{
    *x = 0.0f;
    *y = 0.0f;
    *width = 0.0f;
    *height = 0.0f;
    if (!pad->shown)
    {
        return;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    float block = static_cast<float>(touch_ui_scale_for(screen_width, screen_height));
    const PadLayout* layout = &pad->layouts.layouts[static_cast<int32_t>(pad->layout)];
    const PadFrame* frame = &pad->placement.frame;
    float left = screen_width;
    float top = screen_height;
    float right = 0.0f;
    float bottom = 0.0f;
    for (int32_t g = 0; g < PAD_GROUP_COUNT; g++)
    {
        PadGroup group = static_cast<PadGroup>(g);
        if (!pad_layout_has_group(layout, group))
        {
            continue;
        }
        float group_x = 0.0f;
        float group_y = 0.0f;
        float group_width = 0.0f;
        float group_height = 0.0f;
        pad_layout_group_rect(layout, group, &group_x, &group_y, &group_width, &group_height);
        left = std::fmin(left, pad_x(frame, group_x) * block);
        top = std::fmin(top, pad_y(frame, group_y) * block);
        right = std::fmax(right, pad_x(frame, group_x + group_width) * block);
        bottom = std::fmax(bottom, pad_y(frame, group_y + group_height) * block);
    }
    if (right > left && bottom > top)
    {
        *x = left;
        *y = top;
        *width = right - left;
        *height = bottom - top;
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
    if (pad->shown && playing && !pad->editor.active)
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
    if (show != pad->show)
    {
        pad->show = show;
        touch_device_forget(touch);
    }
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

// A percent setting as it is at `layer`, 0..1; `own` (may be nullptr): some layer has it, not only its default.
static float share_at(const Settings* settings, SettingLayer layer, const char* key, bool* own)
{
    SettingLayer source = SettingLayer::defaults;
    const char* text = settings_get_at(settings, layer, key, &source);
    if (own != nullptr)
    {
        *own = source != SettingLayer::defaults;
    }
    return text != nullptr ? static_cast<float>(std::strtol(text, nullptr, 10)) / 100.0f : 0.0f;
}

static bool on_at(const Settings* settings, SettingLayer layer, const char* key)
{
    const char* text = settings_get_at(settings, layer, key, nullptr);
    return text != nullptr && std::strcmp(text, "true") == 0;
}

// The theme's levels (ui_pad_*, in the settings with the rest of the palette)
// or the user's own (touch_pad_*), whichever is in force there (touch_pad_look_set).
PadLook onscreen_pad_look(const Settings* settings, SettingLayer layer)
{
    static const char* const THEME_KEYS[LOOK_KEY_COUNT] = {PICCOLO_UI_PAD_FILL, PICCOLO_UI_PAD_BORDER, PICCOLO_UI_PAD_LABELS,
                                                           PICCOLO_UI_PAD_BACKGROUND};
    const char* const* keys = on_at(settings, layer, PICCOLO_TOUCH_PAD_LOOK_SET) ? LOOK_KEYS : THEME_KEYS;
    PadLook look;
    look.fill = share_at(settings, layer, keys[0], nullptr);
    look.border = share_at(settings, layer, keys[1], nullptr);
    look.labels = share_at(settings, layer, keys[2], nullptr);
    look.background = share_at(settings, layer, keys[3], nullptr);
    look.smooth = on_at(settings, layer, PICCOLO_TOUCH_PAD_SMOOTH);
    return look;
}

SettingLayer onscreen_pad_look_layer(const OnscreenPad* pad)
{
    return pad->editor.active ? pad->scope : SettingLayer::game;
}

// The added buttons' and squares': the gamepad's opacities until they have their own.
static PadButtonsLook buttons_look(const Settings* settings, SettingLayer layer)
{
    PadLook pad = onscreen_pad_look(settings, layer);
    PadButtonsLook look;
    bool own = false;
    look.fill = share_at(settings, layer, PICCOLO_TOUCH_BUTTONS_FILL, &own);
    look.border = share_at(settings, layer, PICCOLO_TOUCH_BUTTONS_BORDER, nullptr);
    look.labels = share_at(settings, layer, PICCOLO_TOUCH_BUTTONS_LABELS, nullptr);
    if (!own)   // (the three are set together)
    {
        look.fill = pad.fill;
        look.border = pad.border;
        look.labels = pad.labels;
    }
    look.size = share_at(settings, layer, PICCOLO_TOUCH_BUTTONS_SIZE, nullptr);
    look.rounding = share_at(settings, layer, PICCOLO_TOUCH_BUTTONS_ROUNDING, nullptr);
    return look;
}

void onscreen_pad_follow(OnscreenPad* pad, const Settings* settings)
{
    pad->buttons = buttons_look(settings, onscreen_pad_look_layer(pad));
    pad->squares.place.size = pad->buttons.size;
    pad->squares.place.folded = settings_get_bool(settings, PICCOLO_TOUCH_SQUARES_FOLDED);
    pad_extras_share(&pad->extras, pad->buttons.size, pad->buttons.rounding);
}

// EDIT LAYOUT's SCOPE row: the layers there are now, with the theme's colors for them.
static void scope_state(OnscreenPadState* state, const OnscreenPad* pad, const Settings* settings, const Localization* strings)
{
    const RetroUiPalette* palette = retro_ui_palette();
    state->scope_count = 0;
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        SettingLayer layer = SETTINGS_SCOPE_LAYERS[i];
        if (!touch_scope_exists(&pad->scopes, layer))
        {
            continue;
        }
        PadEditorScope* scope = &state->scopes[state->scope_count];
        scope->name = settings_view_scope_name(strings, layer);
        scope->color = layer == SettingLayer::core     ? palette->override_core
                       : layer == SettingLayer::folder ? palette->override_folder
                       : layer == SettingLayer::game   ? palette->override_game
                                                       : 0;
        scope->own = onscreen_pad_scope_own(pad, settings, layer);
        state->scope_layers[state->scope_count] = layer;
        state->scope = layer == pad->scope ? state->scope_count : state->scope;
        state->scope_count++;
    }
}

void onscreen_pad_state(OnscreenPadState* state, const OnscreenPad* pad, const Settings* settings, const Localization* strings)
{
    PadEditorText* words = &state->editor_text;
    words->title = piccolo_text(strings, Str::input_touch_pad_edit);
    words->elements = piccolo_text(strings, Str::pad_edit_elements);
    words->pixel = piccolo_text(strings, Str::pad_edit_pixel);
    words->current = piccolo_text(strings, Str::pad_edit_current);
    words->common = piccolo_text(strings, Str::pad_edit_common);
    words->size = piccolo_text(strings, Str::pad_edit_size);
    words->add = piccolo_text(strings, Str::pad_edit_add);
    words->show = piccolo_text(strings, Str::pad_edit_show);
    words->area = piccolo_text(strings, Str::pad_edit_area);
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
    words->kept = piccolo_text(strings, Str::overlay_elements_title);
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
    state->look = onscreen_pad_look(settings, onscreen_pad_look_layer(pad));
    if (pad->editor.active)
    {
        scope_state(state, pad, settings, strings);
    }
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
    ui.lit = pad->editor.active ? nullptr : &state->lit;
    pad->grace_ms = state->slide_grace_ms;   // for the next onscreen_pad_update
    // The same look in every layout, upright or sideways, under the picture
    // or over it (Andrés, 2026-11-26): the theme's levels, or the settings'
    // once set, which EDIT LAYOUT's sliders change (they reach the settings
    // in onscreen_pad_apply).
    pad->look = state->look;
    pad->look.rounding = pad->layouts.rounding;
    pad->editor.look = &pad->look;
    pad->editor.rounding = pad->layouts.rounding;
    pad->editor.buttons = &pad->buttons;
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
        pad->editor.text = state->editor_text;
        pad->editor.extras = pad->extras_editable ? &pad->extras : nullptr;
        pad->editor.faces = &pad->faces;
        pad->editor.glyphs = &pad->glyphs;
        pad->editor.scope_count = state->scope_count;
        pad->editor.scope = state->scope;
        for (uint32_t i = 0; i < state->scope_count; i++)
        {
            pad->editor.scopes[i] = state->scopes[i];
        }
        // The squares move as one (folded, the arrow that shows is what is dragged).
        const StatsHudRect* whole = &pad->squares.whole;
        float width = touch_ui_width(&ui);
        float height = touch_ui_height(&ui);
        StatsHudRect row = hud_squares_shown(&pad->squares.place, whole, width);
        PadEditorBlock squares;
        squares.rect = PadExtraRect{row.x, row.y, row.width, row.height};
        pad->editor.block = pad->squares.shown ? &squares : nullptr;
        if (pad_editor_draw(&pad->editor, &ui, &frame, layout))
        {
            action->edit_done = true;
        }
        pad->editor.block = nullptr;
        if (squares.dx != 0.0f || squares.dy != 0.0f)
        {
            float block = static_cast<float>(ui.scale);
            hud_squares_move(&pad->squares.place, whole, squares.dx / block, squares.dy / block, width, height);
        }
        action->reset = pad->editor.request == PadEditorRequest::reset;
        if (pad->editor.scope_picked >= 0)
        {
            action->scope_picked = true;
            action->scope = state->scope_layers[pad->editor.scope_picked];
        }
        if (pad->editor.buttons_changed)
        {
            pad->editor.buttons_changed = false;
            action->buttons_changed = true;
            action->buttons = pad->buttons;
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
        PadLook buttons = pad_buttons_look(&pad->buttons, pad->look.smooth);
        pad_extras_draw(&ui, &pad->extras, &pad->faces, &pad->glyphs, &pad->extras_play, &buttons);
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

void onscreen_pad_edit_end(OnscreenPad* pad)
{
    if (!pad->editor.active)
    {
        return;
    }
    onscreen_pad_save(pad);
    pad->editor.active = false;
    // The one in force from now on, whatever scope was edited last.
    pad->scope = touch_scope_in_force(&pad->store, &pad->scopes, SettingLayer::game);
    load_layout(pad, SettingLayer::game);
}

void onscreen_pad_edit(OnscreenPad* pad, TouchDevice* touch, const Settings* settings)
{
    pad_editor_open(&pad->editor);
    // On what plays: the most specific scope with a layout or a look of its own.
    pad->scope = SettingLayer::global;
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        SettingLayer layer = SETTINGS_SCOPE_LAYERS[i];
        bool own = touch_scope_exists(&pad->scopes, layer) && onscreen_pad_scope_own(pad, settings, layer);
        pad->scope = own ? layer : pad->scope;
    }
    remember_loaded(pad);   // (another STYLE's places may have come since)
    touch_device_unhide(touch);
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

static void set_share(Settings* settings, SettingLayer layer, const char* key, float share)
{
    settings_set_int(settings, layer, key, static_cast<int32_t>(std::lround(share * 100.0f)));
}

// EDIT LAYOUT's gamepad look into the scope's layer. A level that moved sets the
// four: from then on they win there for every theme (SMOOTH alone leaves the theme's).
static void keep_look(Settings* settings, SettingLayer layer, const PadLook* look)
{
    const PadLook before = onscreen_pad_look(settings, layer);
    if (look->fill != before.fill || look->border != before.border || look->labels != before.labels || look->background != before.background)
    {
        const float values[LOOK_KEY_COUNT] = {look->fill, look->border, look->labels, look->background};
        for (size_t i = 0; i < LOOK_KEY_COUNT; i++)
        {
            set_share(settings, layer, LOOK_KEYS[i], values[i]);
        }
        settings_set_bool(settings, layer, PICCOLO_TOUCH_PAD_LOOK_SET, true);
    }
    if (look->smooth != before.smooth)
    {
        settings_set_bool(settings, layer, PICCOLO_TOUCH_PAD_SMOOTH, look->smooth);
    }
}

// The buttons' the same way: their three opacities together, the size and the corners each on its own.
static void keep_buttons_look(Settings* settings, SettingLayer layer, const PadButtonsLook* look)
{
    const PadButtonsLook before = buttons_look(settings, layer);
    if (look->fill != before.fill || look->border != before.border || look->labels != before.labels)
    {
        set_share(settings, layer, PICCOLO_TOUCH_BUTTONS_FILL, look->fill);
        set_share(settings, layer, PICCOLO_TOUCH_BUTTONS_BORDER, look->border);
        set_share(settings, layer, PICCOLO_TOUCH_BUTTONS_LABELS, look->labels);
    }
    if (look->size != before.size)
    {
        set_share(settings, layer, PICCOLO_TOUCH_BUTTONS_SIZE, look->size);
    }
    if (look->rounding != before.rounding)
    {
        set_share(settings, layer, PICCOLO_TOUCH_BUTTONS_ROUNDING, look->rounding);
    }
}

void onscreen_pad_apply(OnscreenPad* pad, const OnscreenPadAction* action, Settings* settings)
{
    if (action->look_changed)
    {
        keep_look(settings, pad->scope, &action->look);
    }
    if (action->buttons_changed)
    {
        keep_buttons_look(settings, pad->scope, &action->buttons);
    }
    if (action->reset)
    {
        onscreen_pad_reset_scope(pad, settings);
    }
    if (action->scope_picked)
    {
        onscreen_pad_pick_scope(pad, action->scope);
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
