// IMAGE SETTINGS as a TV (image_window.h). The TV, the knobs and the header's
// scope in retroui's touch look (retro pixels); the list's rows are SETTINGS'.

#include "image_window.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "touch_knob.h"
#include "touch_ui.h"
#include "ui_toolkit.h"

// Shading over the cut-off parts, and the outline of what stays (0xAARRGGBB).
constexpr uint32_t CROP_SHADE   = 0xC0000000u;
constexpr uint32_t CROP_OUTLINE = 0xFFF0C040u;   // amber

// Retro pixels.
constexpr float MARGIN = 6.0f;
constexpr float GAP = 8.0f;             // between the TV and the list
constexpr float SIDE_SHARE = 0.55f;     // sideways: the TV's part of the width
constexpr float CONSOLE_SHARE = 0.53f;  // ... on a console, whose rows keep one line
constexpr float UPRIGHT_SHARE = 0.42f;  // upright: its part of the height, at most
constexpr float EDGE = 6.0f;            // from the TV's edge to its screen's
constexpr float THIN_EDGE = 1.0f;      // around a phone's picture
constexpr float PHONE_SHARE = 0.385f;  // a phone sideways: the picture's part of the width (Sideways B)
constexpr float BEZEL = 2.0f;           // the screen's dark edge
constexpr float STRIP = 3.0f;           // over and under the knobs
constexpr float KNOB_RADIUS = 11.0f;
constexpr float KNOB_RADIUS_LOW = 8.0f;   // on a low screen
constexpr float LOW_SCREEN = 230.0f;
constexpr float ROW_START_SLACK = 12.0f;   // a row's first control starts at most this far from the column's start
constexpr float CONSOLE_NAME_MAX = 104.0f;  // a row's name on a console, at most
constexpr float BUTTON = 18.0f;         // the two under the list
constexpr float SCOPE_HEIGHT = 16.0f;
constexpr float SCOPE_PADDING = 4.0f;   // inside each, at its sides
constexpr float HEADER = 24.0f;         // the title's row
constexpr float SMOOTH_UNDER = 3.0f;    // a picture scaled by less than this is smoothed

static const char* const CROP_KEYS[] = {PICCOLO_VIDEO_CROP_TOP, PICCOLO_VIDEO_CROP_BOTTOM, PICCOLO_VIDEO_CROP_LEFT,
                                        PICCOLO_VIDEO_CROP_RIGHT};
constexpr int32_t CROP_KEY_COUNT = 4;

// The knobs; what they don't take of the picture controls goes to the list.
struct KnobSetting
{
    const char* key;
    float       step;
};
static const KnobSetting KNOBS[] = {
    {PICCOLO_IMAGE_BRIGHTNESS, 0.02f}, {PICCOLO_IMAGE_CONTRAST, 0.02f}, {PICCOLO_IMAGE_SATURATION, 0.02f}, {PICCOLO_IMAGE_HUE, 2.0f}};
constexpr int32_t KNOB_COUNT = 4;

static bool is_knob(const char* key)
{
    for (int32_t i = 0; i < KNOB_COUNT; i++)
    {
        if (std::strcmp(KNOBS[i].key, key) == 0)
        {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Back inside it

bool image_window_takes_back(const ImageWindow* window)
{
    return window->turning >= 0 || window->value_taken;
}

void image_window_back(ImageWindow* window)
{
    if (window->turning >= 0)
    {
        window->turning = -1;
        return;
    }
    ui_toolkit_nav_key(UiNavKey::back, true);   // the toolkit's own: a slider lets go
    ui_toolkit_nav_key(UiNavKey::back, false);
}

// ---------------------------------------------------------------------------
// Drawing

struct Area
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

static void draw_texture(const TouchUi* ui, uint64_t texture, const Area* area, float u_max, float v_max, bool smooth)
{
    if (smooth)
    {
        touch_ui_image_smooth(ui, texture, area->x, area->y, area->width, area->height, u_max, v_max);
    }
    else
    {
        touch_ui_image(ui, texture, area->x, area->y, area->width, area->height, u_max, v_max);
    }
}

// The frame as big as fits on the TV's screen, in its middle (black at the
// sides, or over and under), what the crop cuts off shaded.
static void draw_picture(const TouchUi* ui, const ImageWindowState* state, const Area* screen, bool original)
{
    const ImageWindowSource* source = &state->source;
    float frame_width = static_cast<float>(source->frame_width);
    float frame_height = static_cast<float>(source->frame_height);
    float fit_x = screen->width / frame_width;
    float fit_y = screen->height / frame_height;
    float factor = fit_x < fit_y ? fit_x : fit_y;
    bool smooth = factor * static_cast<float>(ui->scale) < SMOOTH_UNDER;
    Area whole;
    whole.width = frame_width * factor;
    whole.height = frame_height * factor;
    whole.x = screen->x + (screen->width - whole.width) * 0.5f;
    whole.y = screen->y + (screen->height - whole.height) * 0.5f;
    draw_texture(ui, source->texture_id, &whole, source->uv_max_x, source->uv_max_y, smooth);
    if (original)
    {
        return;   // the frame as the core gave it
    }
    // In CROP_KEYS' order: top, bottom, left, right.
    float cut[CROP_KEY_COUNT] = {};
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        cut[i] = state->geometry ? state->crop[i] : 0.0f;
    }
    // Same rule as the viewport: a crop that leaves nothing on an axis is ignored there.
    if (cut[0] + cut[1] >= frame_height)
    {
        cut[0] = 0.0f;
        cut[1] = 0.0f;
    }
    if (cut[2] + cut[3] >= frame_width)
    {
        cut[2] = 0.0f;
        cut[3] = 0.0f;
    }
    float keep_width = frame_width - cut[2] - cut[3];
    float keep_height = frame_height - cut[0] - cut[1];
    Area keep;
    keep.x = whole.x + cut[2] * factor;
    keep.y = whole.y + cut[0] * factor;
    keep.width = keep_width * factor;
    keep.height = keep_height * factor;
    // Pass 0's result is the part the game shows. When it matches the kept
    // part (it may not: editing a scope whose crop isn't the one in use),
    // it's drawn there, so the picture controls show on the TV.
    if (source->processed_texture_id != 0 && static_cast<float>(source->processed_width) == keep_width &&
        static_cast<float>(source->processed_height) == keep_height)
    {
        draw_texture(ui, source->processed_texture_id, &keep, 1.0f, 1.0f, smooth);
    }
    if (keep_width == frame_width && keep_height == frame_height)
    {
        return;
    }
    touch_ui_rect(ui, whole.x, whole.y, whole.width, keep.y - whole.y, CROP_SHADE);
    touch_ui_rect(ui, whole.x, keep.y + keep.height, whole.width, whole.y + whole.height - keep.y - keep.height, CROP_SHADE);
    touch_ui_rect(ui, whole.x, keep.y, keep.x - whole.x, keep.height, CROP_SHADE);
    touch_ui_rect(ui, keep.x + keep.width, keep.y, whole.x + whole.width - keep.x - keep.width, keep.height, CROP_SHADE);
    touch_ui_outline(ui, keep.x, keep.y, keep.width, keep.height, 1.0f, CROP_OUTLINE);
}

// A rounded box: its corners' pixel is missing.
static void draw_box(const TouchUi* ui, float x, float y, float width, float height, uint32_t argb)
{
    touch_ui_rect(ui, x + 1.0f, y, width - 2.0f, height, argb);
    touch_ui_rect(ui, x, y + 1.0f, width, height - 2.0f, argb);
}

// The knobs' names and how they go in a strip that wide.
static TouchKnobRow knob_row(const TouchUi* ui, const ImageWindowState* state, float width, float radius)
{
    float names[KNOB_COUNT] = {};
    for (int32_t i = 0; i < KNOB_COUNT; i++)
    {
        SettingRowState setting = {};
        settings_view_row(state->settings, state->strings, state->scope, KNOBS[i].key, &setting);
        names[i] = touch_knob_label_width(ui, setting.label);
    }
    return touch_knob_row(names, KNOB_COUNT, radius, width);
}

static void draw_knobs(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows,
                       const Area* area, float radius)
{
    TouchKnobRow row = knob_row(ui, state, area->width, radius);
    float x = std::floor(area->x + area->width * 0.5f - row.pitch * static_cast<float>(KNOB_COUNT - 1) * 0.5f);
    window->knob_focused = false;
    for (int32_t i = 0; i < KNOB_COUNT; i++)
    {
        SettingRowState setting = {};
        settings_view_row(state->settings, state->strings, state->scope, KNOBS[i].key, &setting);
        const SettingDescriptor* descriptor = setting.descriptor;
        TouchKnob knob;
        knob.label = setting.label;
        knob.format = descriptor->real_format != nullptr ? descriptor->real_format : "%.2f";
        knob.min = static_cast<float>(descriptor->min_real);
        knob.max = static_cast<float>(descriptor->max_real);
        knob.start = static_cast<float>(std::strtod(descriptor->default_value, nullptr));
        knob.step = KNOBS[i].step;
        knob.radius = radius;
        knob.name_lines = row.name_lines;
        knob.name_line = row.name_lines > 1.0f ? static_cast<float>(i % 2) : 0.0f;
        knob.enabled = image_window_setting_on(state, KNOBS[i].key);
        float value = setting.real;
        bool turning = window->turning == i;
        bool was = turning;
        TouchKnobResult result;
        if ((!window->was_open && i == 0 && state->color) || window->focus_knob == i)
        {
            window->focus_knob = -1;
            touch_ui_focus_next_quiet();
        }
        touch_knob(ui, KNOBS[i].key, x, area->y, row.pitch, &knob,
                   &value, &turning, &result);
        window->knob_focused = window->knob_focused || result.focused;
        window->last_knob = result.focused ? i : window->last_knob;
        if (setting.help != nullptr)
        {
            retro_ui_item_help(setting.label, setting.help);
        }
        if (turning != was)
        {
            window->turning = turning ? i : -1;
        }
        SettingRowAction action = {};
        if (result.changed)
        {
            action.edit = SettingRowEdit::set_real;
            action.real = static_cast<double>(value);
            settings_ui_add_edit(rows, KNOBS[i].key, &action);
        }
        else if (result.reset || (window->pad_reset && result.focused))
        {
            action.edit = SettingRowEdit::reset;
            settings_ui_add_edit(rows, KNOBS[i].key, &action);
        }
        x += row.pitch;
    }
}

// What a screen shows: the game's picture, the original's word, or the note.
static void draw_screen(const TouchUi* ui, const ImageWindow* window, const ImageWindowState* state, const Area* screen)
{
    const RetroUiPalette* palette = &ui->palette;
    touch_ui_rect(ui, screen->x, screen->y, screen->width, screen->height, 0xFF000000u);
    const ImageWindowSource* source = &state->source;
    touch_ui_push_clip(ui, screen->x, screen->y, screen->width, screen->height);
    if (source->texture_id != 0 && source->frame_width > 0 && source->frame_height > 0)
    {
        bool original = window->original || window->pad_original;
        draw_picture(ui, state, screen, original);
        if (original)
        {
            const char* word = piccolo_text(state->strings, Str::image_original);
            float width = touch_ui_text_width(ui, word, TouchText::normal) + 8.0f;
            touch_ui_rect(ui, screen->x, screen->y + screen->height - 14.0f, width, 14.0f, palette->panel_dark);
            touch_ui_text(ui, screen->x + 4.0f, touch_ui_centered_text_y(ui, screen->y + screen->height - 14.0f, 14.0f, TouchText::normal),
                          word, palette->text_highlight, TouchText::normal);
        }
    }
    else
    {
        const char* note = piccolo_text(state->strings, Str::image_no_picture);
        float width = touch_ui_text_width(ui, note, TouchText::normal);
        float height = 2.0f * touch_ui_text_height(ui, TouchText::normal);
        touch_ui_text(ui, screen->x + std::floor((screen->width - width) * 0.5f), screen->y + std::floor((screen->height - height) * 0.5f),
                      note, palette->text_disabled, TouchText::normal);
    }
    touch_ui_pop_clip();
}

// A phone's: the picture in a thin edge.
static void draw_thin_screen(const TouchUi* ui, const ImageWindow* window, const ImageWindowState* state, const Area* area)
{
    Area screen;
    screen.x = area->x + THIN_EDGE;
    screen.y = area->y + THIN_EDGE;
    screen.width = area->width - 2.0f * THIN_EDGE;
    screen.height = area->height - 2.0f * THIN_EDGE;
    touch_ui_rect(ui, area->x, area->y, area->width, area->height, ui->palette.panel_light);
    draw_screen(ui, window, state, &screen);
}

// As tall as the picture is for that width (a TV's shape with no game).
static float thin_height(const ImageWindowState* state, float width)
{
    const ImageWindowSource* source = &state->source;
    bool picture = source->texture_id != 0 && source->frame_width > 0 && source->frame_height > 0;
    float shape = picture ? static_cast<float>(source->frame_height) / static_cast<float>(source->frame_width) : 0.75f;
    return std::floor((width - 2.0f * THIN_EDGE) * shape + 2.0f * THIN_EDGE);
}

static void draw_tv(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows,
                    const Area* tv, float radius)
{
    const RetroUiPalette* palette = &ui->palette;
    draw_box(ui, tv->x, tv->y, tv->width, tv->height, palette->panel_dark);
    draw_box(ui, tv->x + 1.0f, tv->y + 1.0f, tv->width - 2.0f, tv->height - 2.0f, palette->panel_light);
    touch_ui_rect(ui, tv->x + 2.0f, tv->y + 2.0f, tv->width - 4.0f, tv->height - 4.0f, palette->background);

    float knobs = touch_knob_height(ui, radius, knob_row(ui, state, tv->width - 4.0f, radius).name_lines);
    Area glass;   // the screen with its dark edge
    glass.x = tv->x + EDGE;
    glass.y = tv->y + EDGE;
    glass.width = tv->width - 2.0f * EDGE;
    glass.height = tv->height - EDGE - 2.0f * STRIP - knobs - 2.0f;
    touch_ui_rect(ui, glass.x, glass.y, glass.width, glass.height, palette->panel_dark);
    Area screen;
    screen.x = glass.x + BEZEL;
    screen.y = glass.y + BEZEL;
    screen.width = glass.width - 2.0f * BEZEL;
    screen.height = glass.height - 2.0f * BEZEL;
    draw_screen(ui, window, state, &screen);

    Area strip;
    strip.x = tv->x + 2.0f;
    strip.y = glass.y + glass.height + STRIP;
    strip.width = tv->width - 4.0f;
    strip.height = knobs;
    draw_knobs(ui, window, state, rows, &strip, radius);
    // The power light, at the bottom right corner.
    float light_x = tv->x + tv->width - 8.0f;
    float light_y = tv->y + tv->height - 6.0f;
    touch_ui_rect(ui, light_x - 1.0f, light_y - 1.0f, 5.0f, 4.0f, palette->panel_dark);
    touch_ui_rect(ui, light_x, light_y, 3.0f, 2.0f, state->color ? TOUCH_UI_LAMP_ONLINE : palette->field_face);
}

// On a console: a name that would leave its control too little goes over it.
static bool name_too_long(const ImageWindowState* state, const char* key, float block)
{
    SettingRowState setting = {};
    if (!retro_ui_console() || !settings_view_row(state->settings, state->strings, state->scope, key, &setting))
    {
        return false;
    }
    return retro_ui_text_width(setting.label) > CONSOLE_NAME_MAX * block;
}

// A list of values whose longest doesn't fit beside the names, whichever is
// picked: the row keeps its shape. `room`: from the names' end to RESET or the
// row's end.
static bool value_too_long(const ImageWindowState* state, const char* key, float room)
{
    SettingRowState setting = {};
    if (!settings_view_row(state->settings, state->strings, state->scope, key, &setting) ||
        setting.descriptor->type != SettingType::enumeration)
    {
        return false;
    }
    float widest = 0.0f;
    for (uint32_t i = 0; i < setting.descriptor->value_count; i++)
    {
        const SettingEnumValue* value = &setting.descriptor->values[i];
        const char* label = value->label == SETTING_NO_TEXT ? value->key : piccolo_text_id(state->strings, value->label);
        float width = retro_ui_text_width(label);
        widest = width > widest ? width : widest;
    }
    // The list's arrow, and what a button has around its text.
    float around = retro_ui_line_height() + retro_ui_button_width("");
    return widest + around > room;
}

// One of the list's rows; Y puts it back when it has the focus.
static void draw_list_row(ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows, const char* key)
{
    bool on = image_window_setting_on(state, key);
    if (!on)
    {
        retro_ui_begin_disabled(true);
    }
    bool over = name_too_long(state, key, window->block) || value_too_long(state, key, window->value_room);
    if (over)
    {
        retro_ui_set_rows_stacked(true);
    }
    settings_ui_row(rows, key, nullptr);
    if (over)
    {
        retro_ui_set_rows_stacked(window->stacked);
    }
    if (!on)
    {
        retro_ui_end_disabled();
    }
    if (on)
    {
        window->list_last = retro_ui_row_focused();
        window->list_first = window->list_first || (!window->list_drawn && window->list_last);
        window->list_drawn = true;
    }
    if (window->pad_reset && on && retro_ui_row_focused())
    {
        SettingRowAction action = {};
        action.edit = SettingRowEdit::reset;
        settings_ui_add_edit(rows, key, &action);
    }
}

// A section's header; true while it's open.
static bool draw_section(ImageWindow* window, const char* id, const char* label)
{
    bool open = retro_ui_section_header(id, label, true);
    window->list_last = retro_ui_item_focused();
    window->list_first = window->list_first || (!window->list_drawn && window->list_last);
    window->list_drawn = true;
    return open;
}

// RESET ALL's words: what to do, or while it's held what it does and the ring.
static void reset_label(const ImageWindow* window, const ImageWindowState* state, char* out, size_t out_size)
{
    if (window->reset_hold > 0.0f)
    {
        retro_ui_hold_label(piccolo_text(state->strings, Str::core_options_reset_all), window->reset_hold, out, out_size);
        return;
    }
    std::snprintf(out, out_size, "%s", piccolo_text(state->strings, Str::image_hold_reset_all));
}

// After its button: the hold (a tap does nothing).
static void hold_reset(ImageWindow* window, const ImageWindowState* state, ImageWindowAction* action)
{
    bool done = false;
    window->reset_hold = retro_ui_item_hold(static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f, &done);
    window->reset_focused = retro_ui_item_focused();
    if (done)
    {
        action->reset_all = true;
        action->scope = state->scope;
    }
}

// The other controls, each group a section that folds.
static void draw_list(ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows, ImageWindowAction* action)
{
    const Localization* strings = state->strings;
    window->list_first = false;
    window->list_drawn = false;
    for (int32_t i = 0; i < KNOB_COUNT && !state->tv; i++)
    {
        draw_list_row(window, state, rows, KNOBS[i].key);
    }
    if (draw_section(window, "profile", piccolo_text(strings, Str::image_section_profile)))
    {
        if (!state->source.controls_available)
        {
            // Without librashader there's no pass 0: the values (here, the
            // knobs' and PICTURE CONTROLS') are kept, not used.
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::image_controls_unavailable), retro_ui_right_edge());
        }
        draw_list_row(window, state, rows, PICCOLO_IMAGE_COLOR_PROFILE);
        draw_list_row(window, state, rows, PICCOLO_IMAGE_PROFILE_STRENGTH);
    }
    if (draw_section(window, "controls", piccolo_text(strings, Str::image_section_controls)))
    {
        for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
        {
            if (!is_knob(PICCOLO_PASS0_CONTROLS[i].key))
            {
                draw_list_row(window, state, rows, PICCOLO_PASS0_CONTROLS[i].key);
            }
        }
    }
    if (draw_section(window, "crop", piccolo_text(strings, Str::image_section_crop)))
    {
        for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
        {
            draw_list_row(window, state, rows, CROP_KEYS[i]);
        }
    }
    if (retro_ui_console())
    {
        // (The gamepad has no button for it; HOLD: ORIGINAL has.)
        char words[128] = {};
        reset_label(window, state, words, sizeof(words));
        char label[160] = {};
        std::snprintf(label, sizeof(label), "%s###reset_all", words);   // (the same button while its words change)
        retro_ui_button_sized(label, retro_ui_width_left(), retro_ui_line_height());
        hold_reset(window, state, action);
        window->list_last = retro_ui_item_focused();
        retro_ui_item_help(piccolo_text(strings, Str::core_options_reset_all), piccolo_text(strings, Str::image_reset_all_help));
    }
}

// SCOPE: [GLOBAL][CORE][GAME], right aligned at `right`; only those there are.
// Returns its width.
static float draw_scope(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, float left, float right, float y, bool fill,
                        ImageWindowAction* action)
{
    const SettingLayer layers[3] = {SettingLayer::global, SettingLayer::core, SettingLayer::game};
    const Str names[3] = {Str::image_scope_global, Str::image_scope_core, Str::image_scope_game};
    uint32_t count = state->has_game ? 3 : state->has_core ? 2 : 1;
    window->scope_focused = false;
    const char* title = piccolo_text(state->strings, Str::scope);
    float title_width = touch_ui_text_width(ui, title, TouchText::normal) + SCOPE_PADDING;
    float width = title_width;
    float widths[3] = {};
    for (uint32_t i = 0; i < count; i++)
    {
        widths[i] = touch_ui_text_width(ui, piccolo_text(state->strings, names[i]), TouchText::normal) + 2.0f * SCOPE_PADDING;
        width += widths[i] + 1.0f;
    }
    float x = fill ? left : right - width;
    touch_ui_text(ui, x, touch_ui_centered_text_y(ui, y, SCOPE_HEIGHT, TouchText::normal), title, ui->palette.text_disabled, TouchText::normal);
    x += title_width;
    float more = fill ? std::floor((right - left - width) / static_cast<float>(count)) : 0.0f;
    for (uint32_t i = 0; i < count; i++)
    {
        TouchButton style = layers[i] == state->scope ? TouchButton::primary : TouchButton::normal;
        char id[16];
        std::snprintf(id, sizeof(id), "##scope%u", static_cast<unsigned>(i));
        if (window->focus_scope && layers[i] == state->scope)
        {
            window->focus_scope = false;
            touch_ui_focus_next_quiet();
        }
        if (touch_ui_button(ui, id, x, y, widths[i] + more, SCOPE_HEIGHT, piccolo_text(state->strings, names[i]), style, TouchText::normal))
        {
            action->set_scope = true;
            action->scope = layers[i];
        }
        window->scope_focused = window->scope_focused || retro_ui_item_focused();
        retro_ui_item_help(title, piccolo_text(state->strings, Str::scope_help));
        x += widths[i] + more + 1.0f;
    }
    return width;
}

// HOLD: ORIGINAL and RESET ALL, side by side; one over the other where their
// words don't fit (Spanish, upright).
static bool buttons_side_by_side(const TouchUi* ui, const ImageWindowState* state, float width)
{
    float half = std::floor((width - GAP * 0.5f) * 0.5f);
    float original = touch_ui_text_width(ui, piccolo_text(state->strings, Str::image_hold_original), TouchText::smaller);
    float reset = touch_ui_text_width(ui, piccolo_text(state->strings, Str::image_hold_reset_all), TouchText::smaller);
    return (original > reset ? original : reset) + 2.0f * SCOPE_PADDING <= half;
}

static float buttons_height(const TouchUi* ui, const ImageWindowState* state, float width)
{
    return buttons_side_by_side(ui, state, width) ? BUTTON : 2.0f * BUTTON + GAP * 0.5f;
}

static void draw_buttons(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const Area* area,
                         ImageWindowAction* action)
{
    const Localization* strings = state->strings;
    bool beside = buttons_side_by_side(ui, state, area->width);
    float width = beside ? std::floor((area->width - GAP * 0.5f) * 0.5f) : area->width;
    if (window->focus_buttons)
    {
        window->focus_buttons = false;
        touch_ui_focus_next_quiet();
    }
    touch_ui_button(ui, "##original", area->x, area->y, width, BUTTON, piccolo_text(strings, Str::image_hold_original),
                    TouchButton::normal, TouchText::smaller);
    window->original = retro_ui_item_held();
    window->buttons_focused = retro_ui_item_focused();
    retro_ui_item_help(piccolo_text(strings, Str::image_original), piccolo_text(strings, Str::image_hold_original_help));
    char words[128] = {};
    reset_label(window, state, words, sizeof(words));
    touch_ui_button(ui, "##reset_all", area->x + area->width - width, area->y + area->height - BUTTON, width, BUTTON, words,
                    TouchButton::normal, TouchText::smaller);
    hold_reset(window, state, action);
    window->buttons_focused = window->buttons_focused || retro_ui_item_focused();
    retro_ui_item_help(piccolo_text(strings, Str::core_options_reset_all), piccolo_text(strings, Str::image_reset_all_help));
}

// The width of the list's names (on a console, of those that keep one line).
static float names_width(const ImageWindowState* state, float block)
{
    const char* keys[CROP_KEY_COUNT + 2 + PICCOLO_PASS0_CONTROL_COUNT] = {};
    uint32_t count = 0;
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        keys[count] = CROP_KEYS[i];
        count++;
    }
    keys[count] = PICCOLO_IMAGE_COLOR_PROFILE;
    count++;
    keys[count] = PICCOLO_IMAGE_PROFILE_STRENGTH;
    count++;
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        keys[count] = PICCOLO_PASS0_CONTROLS[i].key;
        count++;
    }
    uint32_t kept = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        if (!name_too_long(state, keys[i], block))
        {
            keys[kept] = keys[i];
            kept++;
        }
    }
    count = kept;
    return settings_ui_label_width_of(state->settings, state->strings, keys, count);
}

// The arrows between the parts (the title's scopes, the knobs, the list, the
// buttons under it), from where last frame's focus was; within each the toolkit
// moves the focus. Sideways the list is at the knobs' right, upright under them.
static void cross_with_arrows(ImageWindow* window, const ImageWindowState* state, float label_width, float block, bool upright)
{
    float start = label_width > 0.0f ? retro_ui_text_width("C") + retro_ui_item_spacing() + label_width : 0.0f;
    if (retro_ui_finger_area_focused())
    {
        bool row_start = retro_ui_finger_area_row_start(start + ROW_START_SLACK * block);
        bool tv = state->tv;
        bool to_knobs = tv && (upright ? window->list_first && retro_ui_take_arrow(RetroUiMove::up)
                                       : row_start && retro_ui_take_arrow(RetroUiMove::left));
        if ((!tv || !upright) && window->list_first && retro_ui_take_arrow(RetroUiMove::up))
        {
            window->focus_scope = true;
        }
        else if (to_knobs && state->color)
        {
            window->focus_knob = window->last_knob;
        }
        else if (to_knobs)
        {
            window->focus_scope = true;   // (grey knobs take no focus)
        }
        else if (window->list_last && !retro_ui_console() && retro_ui_take_arrow(RetroUiMove::down))
        {
            window->focus_buttons = true;
        }
        return;
    }
    if (window->buttons_focused)
    {
        if (retro_ui_take_arrow(RetroUiMove::up))
        {
            retro_ui_focus_finger_area();
        }
        return;
    }
    if (window->knob_focused)
    {
        bool last = window->last_knob == KNOB_COUNT - 1;
        RetroUiMove to_list = upright ? RetroUiMove::down : RetroUiMove::right;
        if ((upright || last) && retro_ui_take_arrow(to_list))
        {
            retro_ui_focus_finger_area();
        }
        else if (retro_ui_take_arrow(RetroUiMove::up))
        {
            window->focus_scope = true;
        }
        else
        {
            retro_ui_take_arrow(RetroUiMove::down);   // nothing is under them
        }
        return;
    }
    // The title's row: the scopes and X.
    if (retro_ui_take_arrow(RetroUiMove::down))
    {
        if (state->tv && upright && state->color)
        {
            window->focus_knob = window->last_knob;
        }
        else
        {
            retro_ui_focus_finger_area();
        }
    }
}

// The list, at the cursor.
static void draw_list_area(ImageWindow* window, const ImageWindowState* state, SettingsUiContext* rows, const Area* area,
                           float block, bool upright, ImageWindowAction* action)
{
    window->block = block;
    rows->label_width = names_width(state, block);
    // The controls under their labels where a column of these would leave
    // them too little (Andrés, testing round 1: they were about 30 pixels, "1.").
    constexpr float CONTROL_MIN_WIDTH = 80.0f;   // retro pixels
    constexpr float SCROLL_BAR_ROOM = 9.0f;
    float beside = retro_ui_text_width("C") + 2.0f * retro_ui_item_spacing() + rows->label_width +
                   retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + (CONTROL_MIN_WIDTH + SCROLL_BAR_ROOM) * block;
    bool console = retro_ui_console();
    rows->no_reset = console;
    bool stacked = retro_ui_page_upright() || (!console && beside > area->width * block);
    window->stacked = stacked;
    // (The scroll bar's room always: the row doesn't change when it shows.)
    window->value_room = (area->width - SCROLL_BAR_ROOM) * block - retro_ui_text_width("C") - retro_ui_item_spacing() - rows->label_width;
    if (!console)
    {
        window->value_room -= retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + retro_ui_item_spacing();
    }
    retro_ui_set_rows_stacked(stacked);
    cross_with_arrows(window, state, stacked ? 0.0f : rows->label_width, block, upright);
    retro_ui_set_cursor_x(area->x * block);
    retro_ui_down_to(area->y * block);
    if (retro_ui_begin_finger_area("controls", area->width * block, area->height * block))
    {
        if (console)
        {
            retro_ui_push_close_rows();
        }
        draw_list(window, state, rows, action);
        if (console)
        {
            retro_ui_pop_close_rows();
        }
    }
    retro_ui_end_finger_area();
    retro_ui_set_rows_stacked(false);
}

static void draw_contents(ImageWindow* window, const ImageWindowState* state, const TouchUi* ui, float bottom,
                          ImageWindowAction* action)
{
    float block = static_cast<float>(ui->scale);
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    SettingsUiContext rows = {};
    rows.settings = state->settings;
    rows.strings = state->strings;
    rows.scope = state->scope;
    rows.edit = &action->setting;

    float radius = height < LOW_SCREEN ? KNOB_RADIUS_LOW : KNOB_RADIUS;
    bool console = retro_ui_console();
    float top = HEADER + 4.0f;
    Area tv;
    Area list;
    Area buttons;
    bool upright = height > width;
    tv.x = MARGIN;
    if (upright)
    {
        draw_scope(ui, window, state, MARGIN, width - MARGIN, top, true, action);
        top += SCOPE_HEIGHT + 4.0f;
        tv.width = width - 2.0f * MARGIN;
    }
    else
    {
        retro_ui_begin_title_items();
        draw_scope(ui, window, state, 0.0f, width - HEADER - 4.0f, std::floor((HEADER - SCOPE_HEIGHT) * 0.5f), false, action);
        retro_ui_end_title_items();
        tv.width = std::floor((width - 2.0f * MARGIN - GAP) * (console ? CONSOLE_SHARE : SIDE_SHARE));
    }
    tv.y = top;
    float room = upright ? std::floor(height * UPRIGHT_SHARE) : bottom - top;
    if (state->tv)
    {
        float names = knob_row(ui, state, tv.width - 4.0f, radius).name_lines;
        float around = EDGE + 2.0f * STRIP + touch_knob_height(ui, radius, names) + 2.0f + 2.0f * BEZEL;   // the TV less its picture
        float picture = std::floor((tv.width - 2.0f * EDGE - 2.0f * BEZEL) * 0.75f);   // a TV is 4:3
        tv.height = around + picture < room ? around + picture : room;
    }
    else
    {
        tv.x = upright ? 0.0f : MARGIN;
        tv.width = upright ? width : std::floor(width * PHONE_SHARE);
        float picture = thin_height(state, tv.width);
        tv.height = picture < room ? picture : room;
        if (!window->was_open)
        {
            retro_ui_focus_finger_area_first();   // (no knob to start on)
        }
    }
    list.x = upright ? MARGIN : tv.x + tv.width + GAP;
    list.y = upright ? tv.y + tv.height + 4.0f : top;
    list.width = width - MARGIN - list.x;
    buttons.x = list.x;
    buttons.width = list.width;
    buttons.height = buttons_height(ui, state, list.width);
    buttons.y = bottom - buttons.height;
    list.height = bottom - list.y - (console ? 2.0f : buttons.height + 4.0f);
    // (The list first: it goes at the window's own cursor, which only goes down.)
    draw_list_area(window, state, &rows, &list, block, upright, action);
    if (state->tv)
    {
        draw_tv(ui, window, state, &rows, &tv, radius);
    }
    else
    {
        window->knob_focused = false;
        draw_thin_screen(ui, window, state, &tv);
    }
    if (console)
    {
        window->original = false;
        return;
    }
    draw_buttons(ui, window, state, &buttons, action);
}

void image_window_draw(bool* open, ImageWindow* window, const ImageWindowState* state, RetroUiFont* pixel_font,
                       int32_t scale, ImageWindowAction* action)
{
    if (!*open)
    {
        *window = ImageWindow{};
        return;
    }
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame = {};
    frame.id = "image_settings";
    frame.title = piccolo_text(state->strings, Str::image_title);
    frame.full_screen = true;
    frame.scrolls = false;
    frame.focus_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        TouchUi ui;
        ui.font = pixel_font;
        ui.scale = scale;
        ui.palette = *retro_ui_palette();
        float bottom = std::floor((retro_ui_cursor_y() + retro_ui_height_left()) / static_cast<float>(scale));
        draw_contents(window, state, &ui, bottom, action);
        window->value_taken = retro_ui_value_taken();
        window->was_open = true;
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    window->pad_reset = false;
    if (closed)
    {
        *open = false;
        *window = ImageWindow{};
    }
}

// ---------------------------------------------------------------------------
// Apply

bool image_window_apply(const ImageWindowAction* action, Settings* settings)
{
    SettingsUiEdit edit = action->setting;
    bool changed = settings_ui_apply_edit(settings, &edit);
    if (!action->reset_all)
    {
        return changed;
    }
    SettingRowAction reset = {};
    reset.edit = SettingRowEdit::reset;
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        changed = settings_view_apply(settings, action->scope, CROP_KEYS[i], &reset) || changed;
    }
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        changed = settings_view_apply(settings, action->scope, PICCOLO_PASS0_CONTROLS[i].key, &reset) || changed;
    }
    changed = settings_view_apply(settings, action->scope, PICCOLO_IMAGE_COLOR_PROFILE, &reset) || changed;
    return settings_view_apply(settings, action->scope, PICCOLO_IMAGE_PROFILE_STRENGTH, &reset) || changed;
}
