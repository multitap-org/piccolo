// IMAGE SETTINGS as a TV (image_window.h). The TV, the knobs and the header's
// scope in retroui's touch look (retro pixels); the list's rows are SETTINGS'.

#include "image_window.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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
constexpr float UPRIGHT_SHARE = 0.42f;  // upright: its part of the height, at most
constexpr float EDGE = 6.0f;            // from the TV's edge to its screen's
constexpr float BEZEL = 2.0f;           // the screen's dark edge
constexpr float STRIP = 3.0f;           // over and under the knobs
constexpr float KNOB_RADIUS = 11.0f;
constexpr float KNOB_RADIUS_LOW = 8.0f;   // on a low screen
constexpr float LOW_SCREEN = 230.0f;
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
// State

// The crop as it resolves at the scope being edited (what this window edits).
static float crop_at_scope(const Settings* settings, SettingLayer scope, const char* key)
{
    const char* value = settings_get_at(settings, scope, key, nullptr);
    return value != nullptr ? static_cast<float>(std::strtol(value, nullptr, 10)) : 0.0f;
}

// COLOR or GEOMETRY as it resolves there.
static bool on_at_scope(const Settings* settings, SettingLayer scope, const char* key)
{
    const char* value = settings_get_at(settings, scope, key, nullptr);
    return value != nullptr && std::strcmp(value, "true") == 0;
}

void image_window_state(ImageWindowState* state, const Settings* settings, const Localization* strings,
                        SettingLayer scope, bool has_core, bool has_game, const ImageWindowSource* source)
{
    state->settings = settings;
    state->strings = strings;
    state->scope = scope;
    state->has_core = has_core;
    state->has_game = has_game;
    state->color = on_at_scope(settings, scope, PICCOLO_IMAGE_COLOR);
    state->geometry = on_at_scope(settings, scope, PICCOLO_VIDEO_GEOMETRY);
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        state->crop[i] = crop_at_scope(settings, scope, CROP_KEYS[i]);
    }
    state->source = source != nullptr ? *source : ImageWindowSource{};
}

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

static void draw_knobs(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows,
                       const Area* area, float radius)
{
    float widths[KNOB_COUNT] = {};
    float all = 0.0f;
    SettingRowState settings[KNOB_COUNT] = {};
    for (int32_t i = 0; i < KNOB_COUNT; i++)
    {
        settings_view_row(state->settings, state->strings, state->scope, KNOBS[i].key, &settings[i]);
        float label = touch_knob_label_width(ui, settings[i].label);
        float round = 2.0f * (radius + TOUCH_KNOB_MARKS);
        widths[i] = label > round ? label : round;
        all += widths[i];
    }
    // The room left over is shared, between them and at the ends.
    window->knob_focused = false;
    float gap = (area->width - all) / static_cast<float>(KNOB_COUNT);
    float x = area->x + gap * 0.5f;
    for (int32_t i = 0; i < KNOB_COUNT; i++)
    {
        const SettingDescriptor* descriptor = settings[i].descriptor;
        TouchKnob knob;
        knob.label = settings[i].label;
        knob.format = descriptor->real_format != nullptr ? descriptor->real_format : "%.2f";
        knob.min = static_cast<float>(descriptor->min_real);
        knob.max = static_cast<float>(descriptor->max_real);
        knob.start = static_cast<float>(std::strtod(descriptor->default_value, nullptr));
        knob.step = KNOBS[i].step;
        knob.radius = radius;
        knob.enabled = state->color;
        float value = settings[i].real;
        bool turning = window->turning == i;
        bool was = turning;
        TouchKnobResult result;
        if (!window->was_open && i == 0 && state->color)
        {
            touch_ui_focus_next();
        }
        touch_knob(ui, KNOBS[i].key, std::floor(x + widths[i] * 0.5f), area->y, widths[i] + (gap > 0.0f ? gap : 0.0f), &knob,
                   &value, &turning, &result);
        window->knob_focused = window->knob_focused || result.focused;
        if (settings[i].help != nullptr)
        {
            retro_ui_item_help(settings[i].label, settings[i].help);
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
        x += widths[i] + gap;
    }
}

static void draw_tv(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows,
                    const Area* tv, float radius)
{
    const RetroUiPalette* palette = &ui->palette;
    draw_box(ui, tv->x, tv->y, tv->width, tv->height, palette->panel_dark);
    draw_box(ui, tv->x + 1.0f, tv->y + 1.0f, tv->width - 2.0f, tv->height - 2.0f, palette->panel_light);
    touch_ui_rect(ui, tv->x + 2.0f, tv->y + 2.0f, tv->width - 4.0f, tv->height - 4.0f, palette->background);

    float knobs = touch_knob_height(ui, radius);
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
    touch_ui_rect(ui, screen.x, screen.y, screen.width, screen.height, 0xFF000000u);
    const ImageWindowSource* source = &state->source;
    touch_ui_push_clip(ui, screen.x, screen.y, screen.width, screen.height);
    if (source->texture_id != 0 && source->frame_width > 0 && source->frame_height > 0)
    {
        bool original = window->original || window->pad_original;
        draw_picture(ui, state, &screen, original);
        if (original)
        {
            const char* word = piccolo_text(state->strings, Str::image_original);
            float width = touch_ui_text_width(ui, word, TouchText::normal) + 8.0f;
            touch_ui_rect(ui, screen.x, screen.y + screen.height - 14.0f, width, 14.0f, palette->panel_dark);
            touch_ui_text(ui, screen.x + 4.0f, touch_ui_centered_text_y(ui, screen.y + screen.height - 14.0f, 14.0f, TouchText::normal),
                          word, palette->text_highlight, TouchText::normal);
        }
    }
    else
    {
        const char* note = piccolo_text(state->strings, Str::image_no_picture);
        float width = touch_ui_text_width(ui, note, TouchText::normal);
        float height = 2.0f * touch_ui_text_height(ui, TouchText::normal);
        touch_ui_text(ui, screen.x + std::floor((screen.width - width) * 0.5f), screen.y + std::floor((screen.height - height) * 0.5f),
                      note, palette->text_disabled, TouchText::normal);
    }
    touch_ui_pop_clip();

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

// One of the list's rows; Y puts it back when it has the focus.
static void draw_list_row(ImageWindow* window, const SettingsUiContext* rows, const char* key)
{
    settings_ui_row(rows, key, nullptr);
    if (window->pad_reset && retro_ui_row_focused())
    {
        SettingRowAction action = {};
        action.edit = SettingRowEdit::reset;
        settings_ui_add_edit(rows, key, &action);
    }
}

// The other controls, each group a section that folds.
static void draw_list(ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows)
{
    const Localization* strings = state->strings;
    if (!state->color)
    {
        retro_ui_begin_disabled(true);
    }
    if (retro_ui_section_header("profile", piccolo_text(strings, Str::image_section_profile), true))
    {
        if (!state->source.controls_available)
        {
            // Without librashader there's no pass 0: the values (here, the
            // knobs' and PICTURE CONTROLS') are kept, not used.
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::image_controls_unavailable), retro_ui_right_edge());
        }
        draw_list_row(window, rows, PICCOLO_IMAGE_COLOR_PROFILE);
        draw_list_row(window, rows, PICCOLO_IMAGE_PROFILE_STRENGTH);
    }
    if (retro_ui_section_header("controls", piccolo_text(strings, Str::image_section_controls), true))
    {
        for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
        {
            if (!is_knob(PICCOLO_PASS0_CONTROLS[i].key))
            {
                draw_list_row(window, rows, PICCOLO_PASS0_CONTROLS[i].key);
            }
        }
    }
    if (!state->color)
    {
        retro_ui_end_disabled();
    }
    if (!state->geometry)
    {
        retro_ui_begin_disabled(true);
    }
    if (retro_ui_section_header("crop", piccolo_text(strings, Str::image_section_crop), true))
    {
        for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
        {
            draw_list_row(window, rows, CROP_KEYS[i]);
        }
    }
    if (!state->geometry)
    {
        retro_ui_end_disabled();
    }
}

// SCOPE: [GLOBAL][CORE][GAME], right aligned at `right`; only those there are.
// Returns its width.
static float draw_scope(const TouchUi* ui, const ImageWindowState* state, float left, float right, float y, bool fill,
                        ImageWindowAction* action)
{
    const SettingLayer layers[3] = {SettingLayer::global, SettingLayer::core, SettingLayer::game};
    const Str names[3] = {Str::image_scope_global, Str::image_scope_core, Str::image_scope_game};
    uint32_t count = state->has_game ? 3 : state->has_core ? 2 : 1;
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
        if (touch_ui_button(ui, id, x, y, widths[i] + more, SCOPE_HEIGHT, piccolo_text(state->strings, names[i]), style, TouchText::normal))
        {
            action->set_scope = true;
            action->scope = layers[i];
        }
        retro_ui_item_help(title, piccolo_text(state->strings, Str::scope_help));
        x += widths[i] + more + 1.0f;
    }
    return width;
}

// HOLD: ORIGINAL and RESET ALL, side by side.
static void draw_buttons(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const Area* area)
{
    const Localization* strings = state->strings;
    float half = std::floor((area->width - GAP * 0.5f) * 0.5f);
    touch_ui_button(ui, "##original", area->x, area->y, half, area->height, piccolo_text(strings, Str::image_hold_original),
                    TouchButton::normal, TouchText::smaller);
    window->original = retro_ui_item_held();
    retro_ui_item_help(piccolo_text(strings, Str::image_original), piccolo_text(strings, Str::image_hold_original_help));
    if (touch_ui_button(ui, "##reset_all", area->x + area->width - half, area->y, half, area->height,
                        piccolo_text(strings, Str::core_options_reset_all), TouchButton::normal, TouchText::smaller))
    {
        window->asking_reset = true;
    }
    retro_ui_item_help(piccolo_text(strings, Str::core_options_reset_all), piccolo_text(strings, Str::image_reset_all_help));
}

static void ask_reset(ImageWindow* window, const ImageWindowState* state, ImageWindowAction* action)
{
    const Localization* strings = state->strings;
    RetroUiQuestion question = {};
    question.id = "image_reset_all";
    question.title = piccolo_text(strings, Str::core_options_reset_all);
    question.text = piccolo_text(strings, Str::image_reset_all_question);
    question.yes = piccolo_text(strings, Str::core_options_reset_all);
    question.no = piccolo_text(strings, Str::cores_cancel);
    RetroUiAnswer answer = retro_ui_question(&question, window->asking_reset);
    if (answer == RetroUiAnswer::yes)
    {
        action->reset_all = true;
        action->scope = state->scope;
    }
    if (answer != RetroUiAnswer::none)
    {
        window->asking_reset = false;
    }
}

// The list, at the cursor.
static void draw_list_area(ImageWindow* window, const ImageWindowState* state, SettingsUiContext* rows, const Area* area,
                           float block)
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
    rows->label_width = settings_ui_label_width_of(state->settings, state->strings, keys, count);
    // The controls under their labels where a column of these would leave
    // them too little (Andrés, testing round 1: they were about 30 pixels, "1.").
    constexpr float CONTROL_MIN_WIDTH = 80.0f;   // retro pixels
    constexpr float SCROLL_BAR_ROOM = 9.0f;
    float beside = retro_ui_text_width("C") + 2.0f * retro_ui_item_spacing() + rows->label_width +
                   retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + (CONTROL_MIN_WIDTH + SCROLL_BAR_ROOM) * block;
    retro_ui_set_rows_stacked(beside > area->width * block);
    retro_ui_set_cursor_x(area->x * block);
    retro_ui_down_to(area->y * block);
    if (retro_ui_begin_finger_area("controls", area->width * block, area->height * block))
    {
        draw_list(window, state, rows);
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
    float around = EDGE + 2.0f * STRIP + touch_knob_height(ui, radius) + 2.0f + 2.0f * BEZEL;   // the TV less its picture
    float top = HEADER + 4.0f;
    Area tv;
    Area list;
    Area buttons;
    bool upright = height > width;
    tv.x = MARGIN;
    if (upright)
    {
        draw_scope(ui, state, MARGIN, width - MARGIN, top, true, action);
        top += SCOPE_HEIGHT + 4.0f;
        tv.width = width - 2.0f * MARGIN;
    }
    else
    {
        retro_ui_begin_title_items();
        draw_scope(ui, state, 0.0f, width - HEADER - 4.0f, std::floor((HEADER - SCOPE_HEIGHT) * 0.5f), false, action);
        retro_ui_end_title_items();
        tv.width = std::floor((width - 2.0f * MARGIN - GAP) * SIDE_SHARE);
    }
    tv.y = top;
    float room = upright ? std::floor(height * UPRIGHT_SHARE) : bottom - top;
    float picture = std::floor((tv.width - 2.0f * EDGE - 2.0f * BEZEL) * 0.75f);   // a TV is 4:3
    tv.height = around + picture < room ? around + picture : room;
    list.x = upright ? MARGIN : tv.x + tv.width + GAP;
    list.y = upright ? tv.y + tv.height + 4.0f : top;
    list.width = width - MARGIN - list.x;
    list.height = bottom - list.y - BUTTON - 4.0f;
    buttons.x = list.x;
    buttons.y = bottom - BUTTON;
    buttons.width = list.width;
    buttons.height = BUTTON;
    // (The list first: it goes at the window's own cursor, which only goes down.)
    draw_list_area(window, state, &rows, &list, block);
    draw_tv(ui, window, state, &rows, &tv, radius);
    draw_buttons(ui, window, state, &buttons);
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
        ask_reset(window, state, action);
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
