#include "remapper_widget.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core_config_editors.h"
#include "core_config_remap.h"
#include "imgui.h"
#include "input_window.h"
#include "macro_steps.h"
#include "pad_picture.h"
#include "pad_pictures.h"
#include "piccolo_text.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "side_panel.h"
#include "touch_ui.h"

// The widget is the full-screen GUI (Andrés, 2026-12-05: "los widgets son la
// fullscreen GUI, con botones grandes y mejor estética que las ventanas
// típicas"): its own drawing over the game, laid out in retro pixels after
// mockup v4 (the X1's 480 x 270). CONTROLS' logic, not its drawing.

constexpr float TITLE = 22.0f;          // the title bar
constexpr float SIDE = 10.0f;           // the body's sides
constexpr float BODY_TOP = 8.0f;        // ...and its top, under the title bar
constexpr float HELP = 12.0f;           // the help line (one line; the step's notice takes two)
constexpr float LEFT = 190.0f;          // the pad's column
constexpr float PAD = 140.0f;           // the core's pad in it
constexpr float PAD_TOP = 34.0f;        // ...its top under the body's top: the same on the menu, the intro and the steps
constexpr float RIGHT = 168.0f;         // the menu's buttons' column
constexpr float LABEL = 58.0f;          // SCOPE / CORE DEVICE's labels
constexpr float FIELD = 16.0f;          // a combo field, a tab
constexpr float ITEM = 30.0f;           // a menu button (LOAD GAME's, thicker)
constexpr float ITEM_GAP = 6.0f;
constexpr float ANSWERS = 130.0f;       // a step's answers
constexpr uint32_t ANSWER_ROWS = 8;
constexpr float ANSWER_ROW = 9.0f;
constexpr float DOT = 6.0f;
constexpr float EDIT_LEFT = 166.0f;     // EDIT MAPPING's two pads
constexpr float EDIT_PAD = 150.0f;
constexpr float ROW = 19.0f;            // EDIT MAPPING's rows
constexpr float ROW_NAME = 76.0f;
constexpr float SMALL = 13.0f;          // a row's small buttons, a chip
constexpr float CELL = 20.0f;           // COMBO CREATOR's grid
constexpr uint32_t GRID_COLUMNS = 6;
constexpr float STEP = 17.0f;           // MACRO CREATOR's steps
constexpr float NARROW = 400.0f;        // narrower than this: no pad column (a phone upright)
constexpr uint32_t YELLOW = 0xFFFFDC50u;   // the pad's held yellow (pad_*_held)

// --- The screen ----------------------------------------------------------------

struct Screen
{
    TouchUi ui;
    float   width = 0.0f;    // retro pixels
    float   height = 0.0f;   // down to the help line's bottom (the button guide's room below it)
    float   top = 0.0f;      // the body's top
    float   bottom = 0.0f;   // ...and bottom (above the help line)
    bool    split = true;    // room for the pad's column
};

static uint32_t alpha(uint32_t argb, uint32_t a)
{
    return (argb & 0x00FFFFFFu) | (a << 24);
}

static void rect(const Screen* s, float x, float y, float w, float h, uint32_t argb)
{
    touch_ui_rect(&s->ui, x, y, w, h, argb);
}

static void outline(const Screen* s, float x, float y, float w, float h, uint32_t argb)
{
    rect(s, x, y, w, 1.0f, argb);
    rect(s, x, y + h - 1.0f, w, 1.0f, argb);
    rect(s, x, y, 1.0f, h, argb);
    rect(s, x + w - 1.0f, y, 1.0f, h, argb);
}

static float text(const Screen* s, float x, float y, const char* t, uint32_t argb)
{
    return touch_ui_text(&s->ui, x, y, t, argb, TouchText::normal);
}

static float text_width(const Screen* s, const char* t)
{
    return touch_ui_text_width(&s->ui, t, TouchText::normal);
}

// Text centered on a box `h` tall at `y`, cut to `w`.
static void text_in(const Screen* s, float x, float y, float w, float h, const char* t, uint32_t argb)
{
    touch_ui_text_fit(&s->ui, x, touch_ui_centered_text_y(&s->ui, y, h, TouchText::normal), w, t, argb, TouchText::normal);
}

// A control's name in `w`: where a D-pad direction doesn't fit, every one loses its "D-PAD " (LEFT).
static const char* short_label(const Screen* s, const char* label, float w)
{
    const char* prefix = "D-PAD ";
    bool dpad = true;
    for (uint32_t i = 0; i < 6 && dpad; i++)
    {
        char c = label[i] >= 'a' && label[i] <= 'z' ? static_cast<char>(label[i] - 'a' + 'A') : label[i];
        dpad = c == prefix[i];
    }
    if (text_width(s, "D-PAD RIGHT") > w && dpad)   // (all four the same: the longest decides)
    {
        return label + 6;
    }
    return label;
}

// Text broken at spaces into lines no wider than `w`, each centered in `w` at
// x. Returns the last line's right end through *end_x, and the height.
static float text_centered(const Screen* s, float x, float y, float w, const char* t, uint32_t argb, size_t yellow_from,
                           float* end_x)
{
    // Words, each with where it starts (from `yellow_from` on: the pad's held yellow).
    std::vector<std::string> words;
    std::vector<size_t> starts;
    std::string word;
    size_t start = 0;
    std::string all = std::string(t) + " ";
    for (size_t i = 0; i < all.size(); i++)
    {
        if (all[i] != ' ')
        {
            start = word.empty() ? i : start;
            word += all[i];
            continue;
        }
        if (!word.empty())
        {
            words.push_back(word);
            starts.push_back(start);
        }
        word.clear();
    }
    float space = text_width(s, " ");
    float ly = y;
    size_t first = 0;
    *end_x = x;
    while (first < words.size())
    {
        // As many words as fit the line.
        size_t last = first + 1;
        float lw = text_width(s, words[first].c_str());
        while (last < words.size() && lw + space + text_width(s, words[last].c_str()) <= w)
        {
            lw += space + text_width(s, words[last].c_str());
            last++;
        }
        float wx = x + std::floor((w - lw) * 0.5f);
        for (size_t k = first; k < last; k++)
        {
            wx += text(s, wx, ly, words[k].c_str(), starts[k] >= yellow_from ? YELLOW : argb) + space;
        }
        *end_x = wx - space;
        first = last;
        ly += words.size() > last ? 10.0f : 0.0f;
    }
    return ly - y + 10.0f;
}

static void cursor_at(const Screen* s, float x, float y)
{
    float block = static_cast<float>(s->ui.scale);
    ImGui::SetCursorScreenPos(ImVec2(std::floor(x * block), std::floor(y * block)));
}

// The pad's spinner glyph for `progress` (0..1): the countdown and hold rings.
static void ring(const Screen* s, float x, float y, float progress, uint32_t argb)
{
    progress = progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
    uint32_t frame = static_cast<uint32_t>(progress * static_cast<float>(PIXEL_FONT_SPINNER_FRAMES - 1) + 0.5f);
    // The whole ring dim, the part done over it (frame 0 alone is one pixel).
    char full[4] = {static_cast<char>(0xEE), static_cast<char>(0x80), static_cast<char>(0x80 + PIXEL_FONT_SPINNER_FRAMES - 1), 0};
    text(s, x, y, full, alpha(argb, 0x55));
    char glyph[4] = {static_cast<char>(0xEE), static_cast<char>(0x80), static_cast<char>(0x80 + frame), 0};
    text(s, x, y, glyph, argb);
}

// The widget had the keys' focus last frame.
static bool g_focused = false;

static void begin_screen(Screen* s, const char* title, RetroUiFont* font, int32_t scale)
{
    s->ui.font = font;
    s->ui.scale = scale;
    s->ui.palette = *retro_ui_palette();
    // Focused (it or its lists), but not over a list it opened (focusing it
    // would close the list), and not taking it back from its own lists.
    if (!g_focused && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
    {
        ImGui::SetNextWindowFocus();
    }
    touch_ui_begin_overlay_covered(&s->ui, "##remapper");
    g_focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    s->width = touch_ui_width(&s->ui);
    s->height = touch_ui_height(&s->ui);
    // Under the button guide: its room at the bottom (a phone's strip is reserved already).
    const RetroUiPalette* p = &s->ui.palette;
    if (retro_ui_bottom_reserved() <= 0.0f)
    {
        s->height -= SIDE_PANEL_GUIDE;
        // Its band across the whole width, one color (the guide's own goes only behind its items).
        rect(s, 0.0f, s->height, s->width + 1.0f, SIDE_PANEL_GUIDE + 1.0f, alpha(p->panel_dark, 0xFF));
    }
    // (No backdrop of its own: the app dims the game once behind every widget, BACKGROUND TRANSPARENCY.)
    rect(s, 0.0f, 0.0f, s->width + 1.0f, TITLE, alpha(p->panel_dark, 0xEB));
    rect(s, 0.0f, TITLE - 1.0f, s->width + 1.0f, 1.0f, p->panel_light);
    text_in(s, SIDE, 0.0f, s->width - 2.0f * SIDE, TITLE, title, p->text_highlight);
    s->top = TITLE + BODY_TOP;
    s->bottom = s->height - HELP - 4.0f;
    s->split = s->width >= NARROW;
}

// The help line over the button guide: `name` in the section color, then `line`; `wrap`: two lines (the notice).
static void help_line(const Screen* s, const char* name, const char* line, uint32_t argb, bool wrap)
{
    const RetroUiPalette* p = &s->ui.palette;
    float tall = wrap ? 2.0f * HELP : HELP;
    float y = s->height - tall;
    rect(s, 0.0f, y, s->width + 1.0f, tall, alpha(p->panel_dark, 0xF5));
    rect(s, 0.0f, y, s->width + 1.0f, 1.0f, alpha(p->panel_dark, 0xFF));
    float x = SIDE;
    if (name != nullptr && name[0] != '\0')
    {
        x += text(s, x, y + 3.0f, name, p->section) + 6.0f;
    }
    if (wrap)
    {
        touch_ui_text_wrapped(&s->ui, x, y + 3.0f, s->width - SIDE - x, line, argb, TouchText::normal);
    }
    else
    {
        touch_ui_text_fit(&s->ui, x, y + 3.0f, s->width - SIDE - x, line, argb, TouchText::normal);
    }
}

// --- Buttons -------------------------------------------------------------------

struct Pressed
{
    bool tapped = false;
    bool focused = false;   // the keys' focus, or the mouse over it
};

// A button the keys reach: `face` drawn under the label; focused: the
// highlight and a 1r outline. Nothing drawn here but the face.
static Pressed area(const Screen* s, const char* id, float x, float y, float w, float h, bool enabled)
{
    Pressed result;
    ImGui::BeginDisabled(!enabled);
    bool held = false;
    result.tapped = touch_ui_area(&s->ui, id, x, y, w, h, &held, TouchNav::reachable) && enabled;
    result.focused = enabled && (ImGui::IsItemFocused() || ImGui::IsItemHovered());
    ImGui::EndDisabled();
    return result;
}

// A menu button (LOAD GAME's, thicker): the label at the left, > at the end.
static Pressed big_button_detail(const Screen* s, const char* id, float x, float y, float w, float h, const char* label,
                                 const char* detail, bool enabled);

static Pressed big_button(const Screen* s, const char* id, float x, float y, float w, float h, const char* label, bool enabled)
{
    return big_button_detail(s, id, x, y, w, h, label, "", enabled);
}

// The same with `detail` after the label, dimmer (REMAP ALL's pad name).
static Pressed big_button_detail(const Screen* s, const char* id, float x, float y, float w, float h, const char* label,
                                 const char* detail, bool enabled)
{
    const RetroUiPalette* p = &s->ui.palette;
    Pressed b = area(s, id, x, y, w, h, enabled);
    rect(s, x, y + 3.0f, w, h, 0x59000000u);   // its shadow
    rect(s, x, y, w, h, b.focused ? p->highlight : p->button_face);
    rect(s, x, y + h - 2.0f, w, 2.0f, p->button_dark);
    if (b.focused)
    {
        outline(s, x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, 0xFFFFFFFFu);
    }
    uint32_t color = enabled ? p->text_highlight : p->text_disabled;
    float lw = text_width(s, label);
    text_in(s, x + 9.0f, y, w - 26.0f, h - 2.0f, label, color);
    if (detail[0] != '\0' && lw + 6.0f < w - 26.0f)
    {
        text_in(s, x + 9.0f + lw + 6.0f, y, w - 26.0f - lw - 6.0f, h - 2.0f, detail, enabled ? p->text : p->text_disabled);
    }
    text_in(s, x + w - 14.0f, y, 6.0f, h - 2.0f, ">", color);
    return b;
}

// A row's small button (+, SET, RESET, CLEAR): as wide as its label. Returns its width through *w.
static Pressed small_button(const Screen* s, const char* id, float x, float y, const char* label, bool enabled, float* w)
{
    const RetroUiPalette* p = &s->ui.palette;
    float width = text_width(s, label) + 7.0f;
    *w = width;
    Pressed b = area(s, id, x, y, width, SMALL, enabled);
    rect(s, x, y, width, SMALL, b.focused ? p->highlight : p->button_face);
    rect(s, x, y + SMALL - 1.0f, width, 1.0f, p->button_dark);
    if (b.focused)
    {
        outline(s, x, y, width, SMALL, 0xFFFFFFFFu);
    }
    text_in(s, x + 4.0f, y, width - 4.0f, SMALL - 1.0f, label, enabled ? p->text_highlight : p->text_disabled);
    return b;
}

static float small_width(const Screen* s, const char* label)
{
    return text_width(s, label) + 7.0f;
}

// A combo (retro_ui_begin_choice: on a console or phone its list is a page):
// its label in a column LABEL wide, the field FIELD tall. True while its list is open.
static bool combo_row(const Screen* s, const char* id, const char* label, float label_w, float x, float y, float w,
                      const char* value)
{
    float block = static_cast<float>(s->ui.scale);
    text_in(s, x, y, label_w, FIELD, label, s->ui.palette.text_disabled);
    cursor_at(s, x + label_w, y);
    retro_ui_next_width((w - label_w) * block);
    float pad_y = std::floor((FIELD * block - ImGui::GetFontSize()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, pad_y > 0.0f ? pad_y : 0.0f));
    bool open = retro_ui_begin_choice(id, value);
    ImGui::PopStyleVar();
    return open;
}

// --- The pads ------------------------------------------------------------------

// A pad `width` retro pixels wide with its top left at (x, y) (100 x 46 units).
static void pad_set_at(const Screen* s, const InputLayout* layout, const PadPictureLit* set, float x, float y, float width)
{
    float block = static_cast<float>(s->ui.scale);
    cursor_at(s, x, y);
    pad_picture_draw_on_dark_set(layout, PadView::front, set, width / 100.0f * block, width * block);
}

// The core's pad lighting RetroPad buttons (bit = button): a combo's.
static void buttons_lit(uint16_t buttons, PadPictureLit* set)
{
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        if ((buttons & (1u << b)) != 0)
        {
            bool minus = false;
            InputMapControl control = pad_picture_control(static_cast<InputAction>(b), &minus);
            pad_picture_lit_add(set, control, minus);
        }
    }
}

static float pad_height(float width)
{
    return std::ceil(width * 0.46f);
}

// The left column (no box): the core's pad in the same place on the menu, the
// intro and every step. Returns where the lines under it go.
static float core_pad(const Screen* s, const RemapperWidgetState* state, const PadPictureLit* set)
{
    float x = SIDE + (LEFT - PAD) * 0.5f;
    float y = s->top + PAD_TOP;
    PadPictureLit none;
    pad_set_at(s, state->emulated, set != nullptr ? set : &none, x, y, PAD);
    return y + pad_height(PAD) + 5.0f;
}

// "MAPPING: <controller>" / "TO: <core device>" under the pad, centered in the column.
static void captions(const Screen* s, const RemapperWidgetState* state, float y)
{
    const RetroUiPalette* p = &s->ui.palette;
    const char* lines[2] = {piccolo_text(state->strings, Str::remapper_mapping_caption),
                            piccolo_text(state->strings, Str::remapper_to_caption)};
    const char* names[2] = {state->controller, state->device};
    for (uint32_t i = 0; i < 2; i++)
    {
        char line[160] = {};
        std::snprintf(line, sizeof(line), lines[i], names[i]);
        float w = text_width(s, line);
        w = w < LEFT ? w : LEFT;
        touch_ui_text_fit(&s->ui, SIDE + (LEFT - w) * 0.5f, y + static_cast<float>(i) * 10.0f, LEFT, line, p->text, TouchText::normal);
    }
}

// --- MENU --------------------------------------------------------------------

static const Str ITEM_LABELS[static_cast<uint32_t>(RemapperItem::count)] = {
    Str::remapper_remap_all, Str::remapper_edit_mapping, Str::remapper_combo_creator, Str::remapper_macro_creator};
static const Str ITEM_HELP[static_cast<uint32_t>(RemapperItem::count)] = {
    Str::remapper_remap_all_help, Str::remapper_edit_mapping_help, Str::remapper_combo_creator_help,
    Str::remapper_macro_creator_help};

static void item_help(const RemapperWidgetState* state, RemapperItem item, char* out, size_t size)
{
    uint32_t i = static_cast<uint32_t>(item) < static_cast<uint32_t>(RemapperItem::count) ? static_cast<uint32_t>(item) : 0;
    std::snprintf(out, size, piccolo_text(state->strings, ITEM_HELP[i]), state->device);
}

static void draw_menu(Remapper* remapper, const Screen* s, const RemapperWidgetState* state, bool appeared,
                      RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    if (s->split)
    {
        captions(s, state, core_pad(s, state, nullptr));
    }
    float w = s->split ? RIGHT : s->width - 2.0f * SIDE;
    float x = s->width - SIDE - w;
    float y = s->top;
    // SCOPE (CORE or GAME, never GLOBAL), CORE DEVICE (QUICK MENU > CONTROLLERS' value);
    // the labels' column LABEL wide, or the longer label's.
    float label_w = text_width(s, piccolo_text(strings, Str::quick_menu_device)) + 6.0f;
    float scope_w = text_width(s, piccolo_text(strings, Str::remapper_scope)) + 6.0f;
    label_w = label_w > scope_w ? label_w : scope_w;
    label_w = label_w > LABEL ? label_w : LABEL;
    const char* core = piccolo_text(strings, Str::remapper_scope_core);
    const char* game = piccolo_text(strings, Str::remapper_scope_game);
    if (combo_row(s, "scope", piccolo_text(strings, Str::remapper_scope), label_w, x, y, w, state->game_scope ? game : core))
    {
        if (retro_ui_choice_item_repick(0, core, !state->game_scope))
        {
            action->set_scope = true;
            action->scope_game = false;
        }
        retro_ui_begin_disabled(!state->has_game);
        if (retro_ui_choice_item_repick(1, game, state->game_scope))
        {
            action->set_scope = true;
            action->scope_game = true;
        }
        retro_ui_end_disabled();
        retro_ui_end_choice();
    }
    y += FIELD + 3.0f;
    const LibretroPortControllers* devices = state->devices;
    if (devices == nullptr || devices->count < 2)
    {
        text_in(s, x, y, label_w, FIELD, piccolo_text(strings, Str::quick_menu_device), s->ui.palette.text_disabled);
        rect(s, x + label_w, y, w - label_w, FIELD, s->ui.palette.panel_dark);
        text_in(s, x + label_w + 6.0f, y, w - label_w - 12.0f, FIELD, state->device, s->ui.palette.text);   // nothing to choose
    }
    else if (combo_row(s, "device", piccolo_text(strings, Str::quick_menu_device), label_w, x, y, w, state->device))
    {
        for (uint32_t t = 0; t < devices->count; t++)
        {
            if (retro_ui_choice_item_repick(t, devices->types[t].description, devices->types[t].id == state->device_id))
            {
                action->set_device = true;
                action->device = devices->types[t].id;
            }
        }
        retro_ui_end_choice();
    }
    y += FIELD + 3.0f + 4.0f;
    // The four, stacked, all as wide.
    uint32_t count = static_cast<uint32_t>(RemapperItem::count);
    float room = s->bottom - y;
    float tall = ITEM;
    float gap = ITEM_GAP;
    if (room < static_cast<float>(count) * (tall + gap))
    {
        tall = std::floor(room / static_cast<float>(count)) - 4.0f;   // a small screen: thinner
        gap = 4.0f;
    }
    for (uint32_t i = 0; i < count; i++)
    {
        char id[16] = {};
        std::snprintf(id, sizeof(id), "##item%u", static_cast<unsigned>(i));
        if (appeared && remapper->focused == static_cast<RemapperItem>(i))
        {
            touch_ui_focus_next_quiet();   // where it was (REMAP ALL at first)
        }
        Pressed b = big_button_detail(s, id, x, y, w, tall, piccolo_text(strings, ITEM_LABELS[i]), i == 0 ? state->controller : "", true);
        if (b.tapped)
        {
            action->chosen = static_cast<RemapperItem>(i);
        }
        if (b.focused)
        {
            remapper->focused = static_cast<RemapperItem>(i);
        }
        y += tall + gap;
    }
    char help[200] = {};
    item_help(state, remapper->focused, help, sizeof(help));
    help_line(s, piccolo_text(strings, ITEM_LABELS[static_cast<uint32_t>(remapper->focused) % count]), help,
              s->ui.palette.text, false);
    if (state->driver == RemapperDriver::pointer)
    {
        // With the mouse or a finger, CLOSE (a pad's is in the button guide).
        float bw = 0.0f;
        const char* close = piccolo_text(strings, Str::remap_wizard_close);
        if (small_button(s, "##close", s->width - SIDE - small_width(s, close), (TITLE - SMALL) * 0.5f, close, true, &bw).tapped)
        {
            action->close = true;
        }
    }
}

// --- WIZARD ------------------------------------------------------------------

static void draw_intro(const Screen* s, const RemapperWidgetState* state, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    float x = SIDE;
    if (s->split)
    {
        captions(s, state, core_pad(s, state, nullptr));
        x = SIDE + LEFT + 8.0f;
    }
    float w = s->width - SIDE - x;
    float y = s->top + PAD_TOP;
    y += touch_ui_text_wrapped(&s->ui, x, y, w, piccolo_text(strings, Str::remapper_intro), p->text, TouchText::normal) + 10.0f;
    char line[96] = {};
    std::snprintf(line, sizeof(line), piccolo_text(strings, Str::remapper_starting_in), static_cast<unsigned>(state->seconds_left));
    float tw = text(s, x, y, line, p->text);
    ring(s, x + tw + 6.0f, y, state->intro_progress, YELLOW);
    char help[200] = {};
    item_help(state, RemapperItem::remap_all, help, sizeof(help));
    help_line(s, piccolo_text(strings, Str::remapper_remap_all), help, p->text, false);
    if (state->driver == RemapperDriver::pointer)
    {
        // START NOW and BACK for the mouse and a finger (a pad's are in the button guide).
        float by = y + 20.0f;
        float bw = (w - 6.0f) * 0.5f;
        bw = bw < 100.0f ? bw : 100.0f;
        if (big_button(s, "##start", x, by, bw, 22.0f, piccolo_text(strings, Str::remapper_start_now), true).tapped)
        {
            action->wizard = RemapWizardPress::start;
        }
        if (big_button(s, "##back", x + bw + 6.0f, by, bw, 22.0f, piccolo_text(strings, Str::remap_wizard_back), true).tapped)
        {
            action->wizard = RemapWizardPress::back;
        }
    }
}

// The answers so far, a row per button of the core's pad: what was held for
// it, the current one outlined in yellow; ANSWER_ROWS of them, scrolling by
// itself to keep the current one in view.
static void draw_answers(const Screen* s, const RemapWizard* wizard, const RemapperWidgetState* state, float x, float y, float w)
{
    const RetroUiPalette* p = &s->ui.palette;
    uint32_t first = 0;
    if (state->row_count > ANSWER_ROWS)
    {
        uint32_t at = wizard->at;
        first = at > ANSWER_ROWS / 2 ? at - ANSWER_ROWS / 2 : 0;
        first = first + ANSWER_ROWS > state->row_count ? state->row_count - ANSWER_ROWS : first;
    }
    uint32_t last = first + ANSWER_ROWS < state->row_count ? first + ANSWER_ROWS : state->row_count;
    float label = 34.0f;
    for (uint32_t r = 0; r < state->row_count; r++)
    {
        float lw = text_width(s, short_label(s, state->row_label[r], w * 0.5f));
        label = lw > label ? lw : label;
    }
    label = label < w * 0.5f ? label : w * 0.5f;
    for (uint32_t r = first; r < last; r++)
    {
        float ry = y + static_cast<float>(r - first) * (ANSWER_ROW + 1.0f);
        bool current = r == wizard->at;
        bool reached = state->row_value[r][0] != '\0';
        uint32_t color = current ? YELLOW : (reached ? p->text : p->text_disabled);
        if (current)
        {
            rect(s, x, ry, w - 5.0f, ANSWER_ROW, p->button_face);
            outline(s, x, ry, w - 5.0f, ANSWER_ROW, YELLOW);
        }
        text_in(s, x + 3.0f, ry, label, ANSWER_ROW, short_label(s, state->row_label[r], label), current ? YELLOW : (reached ? p->text_highlight : color));
        text_in(s, x + 3.0f + label + 4.0f, ry, w - label - 15.0f, ANSWER_ROW, reached ? state->row_value[r] : "", color);
    }
    // Its scroll bar.
    if (state->row_count > ANSWER_ROWS)
    {
        float tall = static_cast<float>(ANSWER_ROWS) * (ANSWER_ROW + 1.0f) - 1.0f;
        rect(s, x + w - 2.0f, y, 2.0f, tall, alpha(p->button_dark, 0x80));
        float size = std::floor(tall * static_cast<float>(ANSWER_ROWS) / static_cast<float>(state->row_count));
        float at = std::floor(tall * static_cast<float>(first) / static_cast<float>(state->row_count));
        rect(s, x + w - 2.0f, y + at, 2.0f, size, p->highlight);
    }
}

// A step: the core's pad lit, the prompt and the dots under it, the answers at
// the right. No step counter and no buttons (touch too): it moves on by itself.
static void draw_step(const Remapper* remapper, const Screen* s, const RemapperWidgetState* state)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    const RemapWizard* wizard = &remapper->wizard;
    float column = s->split ? LEFT : s->width - 2.0f * SIDE - ANSWERS - 8.0f;
    // The asked button yellow, the ones answered (bound or reset) in the highlight.
    PadPictureLit set;
    pad_picture_lit_add(&set, state->lit, state->minus);
    for (uint32_t i = 0; i < wizard->actions.size() && i < wizard->answers.size(); i++)
    {
        if (wizard->answers[i] == RemapWizardAnswer::bound || wizard->answers[i] == RemapWizardAnswer::reset)
        {
            bool minus = false;
            pad_picture_done_add(&set, pad_picture_control(wizard->actions[i], &minus));
        }
    }
    float y = s->split ? core_pad(s, state, &set) : s->top + PAD_TOP;
    // HOLD THE BUTTON YOU WANT FOR <the button, yellow>; the hold ring once something is held.
    const char* format = piccolo_text(strings, Str::remap_wizard_press);
    const char* mark = std::strstr(format, "%s");
    size_t yellow_from = mark != nullptr ? static_cast<size_t>(mark - format) : std::strlen(format);
    char line[256] = {};
    std::snprintf(line, sizeof(line), format, wizard->labels[wizard->at].c_str());
    float end_x = 0.0f;
    float h = text_centered(s, SIDE + 6.0f, y, column - 24.0f, line, p->text_highlight, yellow_from, &end_x);
    if (state->bind_progress > 0.0f)
    {
        ring(s, end_x + 4.0f, y + h - 10.0f, state->bind_progress, YELLOW);
    }
    y += h + 5.0f;
    uint32_t total = static_cast<uint32_t>(wizard->actions.size());
    float dots_w = static_cast<float>(total) * (DOT + 3.0f) - 3.0f;
    float dx = SIDE + (column - dots_w) * 0.5f;
    for (uint32_t i = 0; i < total; i++)
    {
        RemapWizardDot dot = remap_wizard_dot(wizard, i);
        bool skipped = i < wizard->answers.size() && wizard->answers[i] == RemapWizardAnswer::skipped;
        uint32_t color = dot == RemapWizardDot::current ? YELLOW
                         : dot == RemapWizardDot::done ? (skipped ? p->text_disabled : p->highlight)
                                                       : p->button_dark;
        rect(s, dx + static_cast<float>(i) * (DOT + 3.0f), y, DOT, DOT, color);
    }
    float answers_h = static_cast<float>(ANSWER_ROWS) * (ANSWER_ROW + 1.0f);
    float ay = s->top + std::floor((s->bottom - s->top - answers_h) * 0.5f);
    draw_answers(s, wizard, state, s->width - SIDE - ANSWERS, ay, ANSWERS);
    if (state->driver == RemapperDriver::remapped)
    {
        help_line(s, "", piccolo_text(strings, Str::remapper_same_pad), YELLOW, true);
    }
    else
    {
        char help[200] = {};
        item_help(state, RemapperItem::remap_all, help, sizeof(help));
        help_line(s, piccolo_text(strings, Str::remapper_remap_all), help, p->text, false);
    }
}

// --- EDIT MAPPING --------------------------------------------------------------

static const Str TAB_LABELS[4] = {Str::remap_mapping, Str::remap_turbo, Str::remap_combos, Str::remap_macros};

// The rows' list: an ImGui child over the panel's rest (the keys scroll it to
// the focused button); rows laid out from its top in retro pixels.
struct List
{
    float x = 0.0f;
    float top = 0.0f;   // the list's content top on screen (scrolled), retro pixels
    float w = 0.0f;
    float y = 0.0f;     // the next row, from the content top
};

static void list_begin(const Screen* s, List* list, const char* id, float x, float y, float w, float h)
{
    float block = static_cast<float>(s->ui.scale);
    cursor_at(s, x, y);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 3.0f * block);
    ImGui::BeginChild(id, ImVec2(w * block, h * block), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    list->x = x;
    list->w = w - 6.0f;
    list->top = (ImGui::GetWindowPos().y - ImGui::GetScrollY()) / block;
    list->y = 0.0f;
}

static void list_end(const Screen* s, const List* list)
{
    cursor_at(s, list->x, list->top + list->y);
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

// The inputs a row has, as the controller names them (its real labels).
static void chips(const Screen* s, const RemapperWidgetState* state, const InputSource* sources, uint32_t count, float x,
                  float y, float w)
{
    const CoreConfigWindowState* c = state->config_state;
    float block = static_cast<float>(s->ui.scale);
    InputSource all[INPUT_SOURCES_PER_ACTION] = {};
    for (uint32_t i = 0; i < count && i < INPUT_SOURCES_PER_ACTION; i++)
    {
        all[i] = sources[i];
    }
    cursor_at(s, x, touch_ui_centered_text_y(&s->ui, y, ROW, TouchText::normal) - 1.0f);
    input_window_draw_sources(c->sdl, c->remap_pad, c->remap_layout, c->remap_profile, all, w * block, state->strings);
}

// PRESS ONE... in yellow while a SET waits on the row.
static void waiting(const Screen* s, const RemapperWidgetState* state, const BindCapture* capture, float x, float y)
{
    const CoreConfigWindowState* c = state->config_state;
    cursor_at(s, x, touch_ui_centered_text_y(&s->ui, y, ROW, TouchText::normal) - 1.0f);
    uint64_t left = bind_capture_seconds_left(capture, c->input, c->now_ms);
    input_window_draw_waiting(c->remap_pad != nullptr && c->remap_pad->kind == InputDeviceKind::keyboard, left, c->hold_progress,
                              state->strings);
}

struct RowButtons
{
    const char* labels[5] = {};
    bool        enabled[5] = {};
    uint32_t    count = 0;
};

// The row's face and its small buttons at the right; returns which was tapped (-1 none) and *focused.
static int32_t row_frame(const Screen* s, const List* list, const char* id, float y, const char* name, bool lit,
                         const RowButtons* buttons, bool* focused, float* chips_w)
{
    const RetroUiPalette* p = &s->ui.palette;
    float sy = list->top + y;
    rect(s, list->x, sy, list->w, ROW, p->panel_face);
    text_in(s, list->x + 6.0f, sy, ROW_NAME, ROW, short_label(s, name, ROW_NAME), lit ? YELLOW : p->text_highlight);
    float bx = list->x + list->w - 4.0f;
    for (uint32_t b = 0; b < buttons->count; b++)
    {
        bx -= small_width(s, buttons->labels[b]) + 2.0f;
    }
    *chips_w = bx - (list->x + 6.0f + ROW_NAME + 5.0f) - 3.0f;
    int32_t tapped = -1;
    *focused = false;
    retro_ui_push_id(id);
    float x = bx + 2.0f;
    for (uint32_t b = 0; b < buttons->count; b++)
    {
        char bid[8] = {};
        std::snprintf(bid, sizeof(bid), "##%u", static_cast<unsigned>(b));
        float w = 0.0f;
        Pressed pressed = small_button(s, bid, x, sy + (ROW - SMALL) * 0.5f, buttons->labels[b], buttons->enabled[b], &w);
        tapped = pressed.tapped ? static_cast<int32_t>(b) : tapped;
        *focused = *focused || pressed.focused;
        x += w + 2.0f;
    }
    retro_ui_pop_id();
    if (*focused)
    {
        outline(s, list->x, sy, list->w, ROW, 0xFFFFFFFFu);
    }
    return tapped;
}

// MAPPING: a row per control, its own inputs (not the turbo ones) as chips, + / SET / RESET / CLEAR.
static void mapping_rows(const Screen* s, List* list, CoreConfigWindow* config, const BindCapture* capture,
                         const RemapperWidgetState* state, const std::vector<RemapControl>& controls, bool reset,
                         RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    const Localization* strings = state->strings;
    for (size_t i = 0; i < controls.size(); i++)
    {
        InputAction input_action = controls[i].action;
        uint32_t index = static_cast<uint32_t>(input_action);
        const InputSource* all = c->remap_effective.sources[index];
        uint32_t total = input_sources_count(all);
        InputSource own[INPUT_SOURCES_PER_ACTION] = {};
        uint32_t where[INPUT_SOURCES_PER_ACTION] = {};
        uint32_t count = 0;
        for (uint32_t k = 0; k < total; k++)
        {
            if (all[k].turbo == 0 || input_action == InputAction::pad_turbo)
            {
                own[count] = all[k];
                where[count] = k;
                count++;
            }
        }
        bool waits = capture->active && config->capture_combo.empty() && !config->capture_turbo &&
                     bind_capture_action(capture) == input_action;
        RowButtons buttons;
        buttons.labels[0] = "+";
        buttons.enabled[0] = !capture->active && count > 0 && count < INPUT_SOURCES_PER_ACTION;
        buttons.labels[1] = piccolo_text(strings, Str::input_set);
        buttons.enabled[1] = !capture->active;
        buttons.count = 2;
        if (reset)
        {
            buttons.labels[2] = piccolo_text(strings, Str::remap_reset_row);
            buttons.enabled[2] = !capture->active;
            buttons.count = 3;
        }
        buttons.labels[buttons.count] = piccolo_text(strings, Str::input_clear);
        buttons.enabled[buttons.count] = !capture->active && count > 0;
        buttons.count++;
        char id[24] = {};
        std::snprintf(id, sizeof(id), "map%u", static_cast<unsigned>(index));
        bool focused = false;
        float chips_w = 0.0f;
        int32_t tapped = row_frame(s, list, id, list->y, controls[i].label.c_str(), waits, &buttons, &focused, &chips_w);
        float cx = list->x + 6.0f + ROW_NAME + 5.0f;
        if (waits)
        {
            waiting(s, state, capture, cx, list->top + list->y);
        }
        else
        {
            chips(s, state, own, count, cx, list->top + list->y, chips_w);
        }
        if (focused)
        {
            config->pad_action = input_action;
            config->pad_row = count > 0 ? where[0] : 0;
        }
        int32_t clear = static_cast<int32_t>(buttons.count) - 1;
        if (tapped == 0)
        {
            action->config.press = CoreConfigPress::set;   // one more
            action->config.input_action = input_action;
            action->config.row = total;
        }
        else if (tapped == 1)
        {
            action->config.press = CoreConfigPress::set;   // replaces the first
            action->config.input_action = input_action;
            action->config.row = count > 0 ? where[0] : total;
        }
        else if (tapped == clear && count > 0)
        {
            action->config.press = CoreConfigPress::clear;   // the last one (again: the one before)
            action->config.input_action = input_action;
            action->config.row = where[count - 1];
        }
        else if (tapped == 2)
        {
            action->config.press = CoreConfigPress::reset_row;
            action->config.input_action = input_action;
        }
        list->y += ROW + 3.0f;
    }
}

// A section's name with a line after it (TURBO's DEDICATED).
static void section(const Screen* s, List* list, const char* name)
{
    const RetroUiPalette* p = &s->ui.palette;
    float y = list->top + list->y + 4.0f;
    float w = text(s, list->x + 2.0f, y, name, p->text);
    rect(s, list->x + w + 6.0f, y + 3.0f, list->w - w - 8.0f, 1.0f, p->button_face);
    list->y += 14.0f;
}

// TURBO: the TURBO BUTTON row (no frequency), then DEDICATED: a row per button,
// NONE until SET, its frequency < 1 / 2 / 3 >, SET, CLEAR.
static void turbo_rows(const Screen* s, List* list, CoreConfigWindow* config, const BindCapture* capture,
                       const RemapperWidgetState* state, const std::vector<RemapControl>& controls, RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    std::vector<RemapControl> turbo_button;
    RemapControl button = {InputAction::pad_turbo, piccolo_text(strings, Str::input_action_pad_turbo)};
    turbo_button.push_back(button);
    mapping_rows(s, list, config, capture, state, turbo_button, true, action);
    section(s, list, piccolo_text(strings, Str::remap_turbo_dedicated));
    for (size_t i = 0; i < controls.size(); i++)
    {
        InputAction input_action = controls[i].action;
        uint32_t index = static_cast<uint32_t>(input_action);
        if (index >= INPUT_PAD_BUTTON_COUNT)
        {
            continue;   // sticks: no turbo
        }
        const InputSource* sources = c->remap_effective.sources[index];
        InputSource turbo = {};
        for (uint32_t k = 0; k < INPUT_SOURCES_PER_ACTION && turbo.type == InputSourceType::none; k++)
        {
            turbo = sources[k].type != InputSourceType::none && sources[k].turbo > 0 ? sources[k] : InputSource{};
        }
        bool has = turbo.type != InputSourceType::none;
        bool waits = capture->active && config->capture_turbo && bind_capture_action(capture) == input_action;
        char frequency[24] = {};
        if (has)
        {
            std::snprintf(frequency, sizeof(frequency), "%s%u%s", PIXEL_FONT_UTF8_ARROW_LEFT, static_cast<unsigned>(turbo.turbo),
                          PIXEL_FONT_UTF8_ARROW_RIGHT);
        }
        else
        {
            std::snprintf(frequency, sizeof(frequency), " - ");   // until an input is SET
        }
        RowButtons buttons;
        buttons.labels[0] = frequency;
        buttons.enabled[0] = !capture->active && has;
        buttons.labels[1] = piccolo_text(strings, Str::input_set);
        buttons.enabled[1] = !capture->active;
        buttons.labels[2] = piccolo_text(strings, Str::input_clear);
        buttons.enabled[2] = !capture->active && has;
        buttons.count = 3;
        char id[24] = {};
        std::snprintf(id, sizeof(id), "turbo%u", static_cast<unsigned>(index));
        bool focused = false;
        float chips_w = 0.0f;
        int32_t tapped = row_frame(s, list, id, list->y, controls[i].label.c_str(), waits, &buttons, &focused, &chips_w);
        float cx = list->x + 6.0f + ROW_NAME + 5.0f;
        if (waits)
        {
            waiting(s, state, capture, cx, list->top + list->y);
        }
        else if (!has)
        {
            text_in(s, cx, list->top + list->y, chips_w, ROW, piccolo_text(strings, Str::remap_turbo_none), p->text_disabled);
        }
        else
        {
            chips(s, state, &turbo, 1, cx, list->top + list->y, chips_w);
        }
        if (focused)
        {
            config->pad_action = input_action;
            config->pad_row = 0;
        }
        if (tapped == 0)
        {
            action->config.press = CoreConfigPress::turbo_frequency;
            action->config.input_action = input_action;
            action->config.percent = static_cast<uint8_t>(turbo.turbo % REMAP_TURBO_FREQUENCIES + 1);
        }
        else if (tapped == 1)
        {
            action->config.press = CoreConfigPress::turbo_set;
            action->config.input_action = input_action;
        }
        else if (tapped == 2)
        {
            action->config.press = CoreConfigPress::turbo_clear;
            action->config.input_action = input_action;
        }
        list->y += ROW + 3.0f;
    }
}

static const InputComboBinding* binding_of(const InputCoreProfile* profile, const std::string& id)
{
    for (size_t k = 0; profile != nullptr && k < profile->combos.size(); k++)
    {
        if (profile->combos[k].combo == id)
        {
            return &profile->combos[k];
        }
    }
    return nullptr;
}

// Buttons as the game names them ("Y + A"; none: PAUSE).
static std::string buttons_named(uint16_t buttons, const std::vector<RemapControl>& controls, const Localization* strings)
{
    std::string named;
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        if ((buttons & (1u << b)) == 0)
        {
            continue;
        }
        std::string name = piccolo_text(strings, Str::remap_macro_pause);
        for (size_t i = 0; i < controls.size(); i++)
        {
            name = static_cast<uint32_t>(controls[i].action) == b ? controls[i].label : name;
        }
        named += named.empty() ? "" : " + ";
        named += name;
    }
    return named.empty() ? std::string(piccolo_text(strings, Str::remap_macro_pause)) : named;
}

// COMBOS / MACROS: a row per one of the core's, its bound input, SET / CLEAR,
// > opens the creator on it; + NEW.
static void combo_rows(Remapper* remapper, const Screen* s, List* list, CoreConfigWindow* config, const BindCapture* capture,
                       const RemapperWidgetState* state, const std::vector<RemapControl>& controls, bool macros,
                       RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    const InputSystem* input = c->input;
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    size_t total = macros ? input->macros.size() : input->combos.size();
    for (size_t k = 0; k < total; k++)
    {
        const InputCombo* combo = macros ? nullptr : &input->combos[k];
        const InputMacro* macro = macros ? &input->macros[k] : nullptr;
        const std::string& core = macros ? macro->core : combo->core;
        if (core != input->core_name)
        {
            continue;
        }
        const std::string& id = macros ? macro->id : combo->id;
        const InputComboBinding* binding = binding_of(c->remap_active, id);
        InputSource none[INPUT_SOURCES_PER_ACTION] = {};
        const InputSource* sources = binding != nullptr ? binding->sources : none;
        uint32_t count = input_sources_count(sources);
        bool waits = capture->active && config->capture_combo == id;
        std::string name = macros ? macro->name : combo->name;
        name = name.empty() ? id : name;
        std::string does = combo != nullptr ? buttons_named(combo->buttons, controls, strings) : macro_label(macro, strings);
        // Bound as MAPPING binds a button: + (one more input), SET, CLEAR; > opens the creator.
        RowButtons buttons;
        buttons.labels[0] = "+";
        buttons.enabled[0] = !capture->active && count > 0 && count < INPUT_SOURCES_PER_ACTION;
        buttons.labels[1] = piccolo_text(strings, Str::input_set);
        buttons.enabled[1] = !capture->active;
        buttons.labels[2] = piccolo_text(strings, Str::input_clear);
        buttons.enabled[2] = !capture->active && count > 0;
        buttons.labels[3] = ">";
        buttons.enabled[3] = !capture->active;
        buttons.count = 4;
        bool focused = false;
        float chips_w = 0.0f;
        int32_t tapped = row_frame(s, list, id.c_str(), list->y, name.c_str(), waits, &buttons, &focused, &chips_w);
        float cx = list->x + 6.0f + ROW_NAME + 5.0f;
        float does_w = std::floor(chips_w * 0.5f);
        text_in(s, cx, list->top + list->y, does_w - 4.0f, ROW, does.c_str(), p->text_disabled);
        if (waits)
        {
            waiting(s, state, capture, cx + does_w, list->top + list->y);
        }
        else
        {
            chips(s, state, sources, count, cx + does_w, list->top + list->y, chips_w - does_w);
        }
        if (focused)
        {
            config->pad_combo = id;
            config->pad_row = 0;
        }
        if (tapped == 0)
        {
            action->config.press = CoreConfigPress::combo_set;   // one more
            action->config.combo = id;
            action->config.row = count;
        }
        else if (tapped == 1)
        {
            action->config.press = CoreConfigPress::combo_set;   // replaces the first
            action->config.combo = id;
            action->config.row = 0;
        }
        else if (tapped == 2 && count > 0)
        {
            action->config.press = CoreConfigPress::combo_clear;   // the last one
            action->config.combo = id;
            action->config.row = count - 1;
        }
        else if (tapped == 3)
        {
            if (combo != nullptr)
            {
                open_combo_editor(config, combo);
                remapper->page = RemapperPage::combo;
            }
            else
            {
                open_macro_editor(config, macro);
                remapper->page = RemapperPage::macro;
            }
        }
        list->y += ROW + 3.0f;
    }
    // + NEW: the creator on a new one.
    const char* label = piccolo_text(strings, macros ? Str::remap_macro_new : Str::remap_combo_new);
    if (area(s, macros ? "##new_macro" : "##new_combo", list->x, list->top + list->y, list->w, ROW, !capture->active).tapped)
    {
        action->chosen = macros ? RemapperItem::macro_creator : RemapperItem::combo_creator;
        remapper->page = RemapperPage::menu;   // (chosen from the menu: a new one)
    }
    bool focused = ImGui::IsItemFocused() || ImGui::IsItemHovered();
    rect(s, list->x, list->top + list->y, list->w, ROW, focused ? p->button_face : alpha(p->panel_face, 0x80));
    if (focused)
    {
        outline(s, list->x, list->top + list->y, list->w, ROW, 0xFFFFFFFFu);
    }
    text_in(s, list->x + 6.0f, list->top + list->y, list->w - 12.0f, ROW, label, p->section);
    list->y += ROW + 3.0f;
}

// What EDIT MAPPING's pads light: while a SET waits, the core's button and
// the control being held; else the focused row's (last frame's) every input on
// the controller (TURBO's dedicated rows: their turbo one, MAPPING: the
// others) and its button on the core's pad, a combo's buttons for its row.
static void edit_pads_lit(const CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* c,
                          uint32_t tab, PadPictureLit* physical, PadPictureLit* emulated)
{
    if (capture->active)
    {
        RemapPadLit shown = remap_pad_lit(config, capture, c);
        bool minus = false;
        pad_picture_lit_add(emulated, pad_picture_control(shown.action, &minus), minus);
        pad_picture_lit_add(physical, shown.physical, shown.minus);
        return;
    }
    const InputSource* sources = nullptr;
    if (!config->pad_combo.empty())
    {
        const InputComboBinding* binding = binding_of(c->remap_active, config->pad_combo);
        sources = binding != nullptr ? binding->sources : nullptr;
        for (size_t k = 0; k < c->input->combos.size(); k++)
        {
            if (c->input->combos[k].id == config->pad_combo)
            {
                buttons_lit(c->input->combos[k].buttons, emulated);
            }
        }
    }
    else if (static_cast<uint32_t>(config->pad_action) < INPUT_ACTION_COUNT)
    {
        sources = c->remap_effective.sources[static_cast<uint32_t>(config->pad_action)];
        bool minus = false;
        pad_picture_lit_add(emulated, pad_picture_control(config->pad_action, &minus), minus);
    }
    bool turbo_rows = tab == 1 && config->pad_action != InputAction::pad_turbo && config->pad_combo.empty();
    for (uint32_t k = 0; sources != nullptr && k < INPUT_SOURCES_PER_ACTION; k++)
    {
        if (sources[k].type == InputSourceType::none || (sources[k].turbo > 0) != turbo_rows)
        {
            continue;
        }
        pad_picture_lit_add(physical, input_map_control_for_source(sources[k]), sources[k].type == InputSourceType::axis_minus);
    }
}

static void draw_edit(Remapper* remapper, const RemapperWidgetParts* parts, const Screen* s, const RemapperWidgetState* state,
                      bool appeared, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    const CoreConfigWindowState* c = state->config_state;
    CoreConfigWindow* config = parts->config;
    help_line(s, "", "", p->text, false);
    if (config == nullptr || c == nullptr || !c->remap_valid)
    {
        return;
    }
    std::vector<RemapControl> controls;
    remap_view_controls(config, c->host, strings, &controls);
    // The controller in the hands (the focused row's input lit) over the
    // core's pad (its button); while a SET waits only the core's.
    float x = SIDE;
    if (s->split)
    {
        PadPictureLit physical;
        PadPictureLit emulated;
        edit_pads_lit(config, parts->capture, c, remapper->edit_tab, &physical, &emulated);
        float px = SIDE + (EDIT_LEFT - EDIT_PAD) * 0.5f;
        float y = s->top;
        float two = 2.0f * pad_height(EDIT_PAD) + 8.0f;
        if (state->physical_pad)
        {
            pad_set_at(s, state->physical, &physical, px, y, EDIT_PAD);
            y += pad_height(EDIT_PAD) + 8.0f;
        }
        if (!state->physical_pad || s->bottom - s->top >= two)
        {
            pad_set_at(s, state->emulated, &emulated, px, y, EDIT_PAD);
        }
        x = SIDE + EDIT_LEFT + 8.0f;
    }
    config->pad_action = InputAction::count;
    config->pad_combo.clear();
    // The panel: tabs LB [MAPPING | TURBO | COMBOS | MACROS] RB, then the rows.
    float w = s->width - SIDE - x;
    float y = s->top;
    float h = s->bottom - s->top;
    rect(s, x, y, w, h, alpha(p->panel_dark, 0xF0));
    outline(s, x, y, w, h, p->panel_light);
    unsigned base = c->host->port_devices[config->remap_port] & RETRO_DEVICE_MASK;
    bool pointer_device = base == RETRO_DEVICE_MOUSE || base == RETRO_DEVICE_LIGHTGUN || base == RETRO_DEVICE_POINTER;
    float ix = x + 8.0f;
    float iw = w - 16.0f;
    float iy = y + 6.0f;
    if (!pointer_device)
    {
        int target = retro_ui_tab_switch(static_cast<int>(remapper->edit_tab), 4);
        if (target >= 0)
        {
            remapper->edit_tab = static_cast<uint32_t>(target);
        }
        // The keys that change tabs, as the guide names them (LB / RB, a key); arrows when there are none.
        // (A long key name, PAGEUP, would squeeze the tabs: arrows then.)
        bool named = state->tab_left[0] != '\0' && state->tab_right[0] != '\0' && text_width(s, state->tab_left) <= 24.0f &&
                     text_width(s, state->tab_right) <= 24.0f;
        const char* left = named ? state->tab_left : PIXEL_FONT_UTF8_ARROW_LEFT;
        const char* right = named ? state->tab_right : PIXEL_FONT_UTF8_ARROW_RIGHT;
        float lkey = text_width(s, left) + 6.0f;
        float rkey = text_width(s, right) + 6.0f;
        float key = lkey > rkey ? lkey : rkey;
        key = key < 40.0f ? key : 40.0f;
        rect(s, ix, iy + 2.0f, key, 11.0f, p->button_dark);
        text_in(s, ix + 3.0f, iy + 2.0f, key - 4.0f, 11.0f, left, p->text_highlight);
        rect(s, ix + iw - key, iy + 2.0f, key, 11.0f, p->button_dark);
        text_in(s, ix + iw - key + 3.0f, iy + 2.0f, key - 4.0f, 11.0f, right, p->text_highlight);
        float tx = ix + key + 3.0f;
        float tw = std::floor((iw - 2.0f * key - 6.0f - 9.0f) / 4.0f);
        for (uint32_t t = 0; t < 4; t++)
        {
            bool on = remapper->edit_tab == t;
            float bx = tx + static_cast<float>(t) * (tw + 3.0f);
            char id[16] = {};
            std::snprintf(id, sizeof(id), "##tab%u", static_cast<unsigned>(t));
            bool held = false;
            if (touch_ui_area(&s->ui, id, bx, iy, tw, FIELD, &held, TouchNav::taps_only))
            {
                remapper->edit_tab = t;
            }
            rect(s, bx, iy, tw, FIELD, on ? p->highlight : p->panel_dark);
            if (on)
            {
                rect(s, bx, iy + FIELD - 2.0f, tw, 2.0f, p->button_dark);
            }
            const char* name = piccolo_text(strings, TAB_LABELS[t]);
            float nw = text_width(s, name);
            nw = nw < tw - 4.0f ? nw : tw - 4.0f;
            text_in(s, bx + (tw - nw) * 0.5f, iy, tw - 4.0f, FIELD - 1.0f, name, on ? p->text_highlight : p->text_disabled);
        }
        iy += FIELD + 4.0f;
    }
    List list;
    char list_id[16] = {};
    std::snprintf(list_id, sizeof(list_id), "##rows%u", static_cast<unsigned>(pointer_device ? 0 : remapper->edit_tab));
    list_begin(s, &list, list_id, ix, iy, iw, y + h - 6.0f - iy);
    if (appeared)
    {
        touch_ui_focus_next_quiet();   // the first row's first button
    }
    uint32_t tab = pointer_device ? 0 : remapper->edit_tab;
    switch (tab)
    {
        case 0:
            mapping_rows(s, &list, config, parts->capture, state, controls, true, action);
            break;
        case 1:
            turbo_rows(s, &list, config, parts->capture, state, controls, action);
            break;
        default:
            combo_rows(remapper, s, &list, config, parts->capture, state, controls, tab == 3, action);
            break;
    }
    list_end(s, &list);
}

// --- The creators --------------------------------------------------------------

// NAME: its label, then the field (FIELD tall). Returns the next row's y.
static float name_row(const Screen* s, char* buffer, size_t size, const Localization* strings, float x, float y, float w)
{
    float block = static_cast<float>(s->ui.scale);
    const char* name = piccolo_text(strings, Str::remap_combo_name);
    float label = text_width(s, name) + 8.0f;
    label = label > 40.0f ? label : 40.0f;
    text_in(s, x, y, label, FIELD, name, s->ui.palette.text_disabled);
    cursor_at(s, x + label, y);
    retro_ui_next_width((w - label) * block);
    float pad_y = std::floor((FIELD * block - ImGui::GetFontSize()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, pad_y > 0.0f ? pad_y : 0.0f));
    RetroUiEditField field = {};
    field.hint = piccolo_text(strings, Str::remap_combo_name_hint);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(retro_ui_color_imgui(s->ui.palette.panel_dark)));
    retro_ui_edit_field("##name", buffer, size, &field);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    // Its edge, over it (the field's face alone can be the backdrop's color).
    outline(s, x + label, y, w - label, FIELD, s->ui.palette.panel_light);
    return y + FIELD + 6.0f;
}

// A grid of the core's buttons (by its names), GRID_COLUMNS wide, CELL tall;
// a press turns one on or off. Returns the focused one's action (count: none) and *y under it.
static InputAction button_grid(const Screen* s, const char* id, const std::vector<RemapControl>& controls, uint16_t* buttons,
                               float x, float* y, float w)
{
    const RetroUiPalette* p = &s->ui.palette;
    InputAction focused = InputAction::count;
    float cell = std::floor((w - 3.0f * static_cast<float>(GRID_COLUMNS - 1)) / static_cast<float>(GRID_COLUMNS));
    uint32_t n = 0;
    retro_ui_push_id(id);
    for (size_t i = 0; i < controls.size(); i++)
    {
        uint32_t b = static_cast<uint32_t>(controls[i].action);
        if (b >= INPUT_PAD_BUTTON_COUNT)
        {
            continue;
        }
        float cx = x + static_cast<float>(n % GRID_COLUMNS) * (cell + 3.0f);
        float cy = *y + static_cast<float>(n / GRID_COLUMNS) * (CELL + 3.0f);
        bool on = (*buttons & (1u << b)) != 0;
        char bid[16] = {};
        std::snprintf(bid, sizeof(bid), "##b%u", static_cast<unsigned>(b));
        Pressed pressed = area(s, bid, cx, cy, cell, CELL, true);
        if (pressed.tapped)
        {
            *buttons = static_cast<uint16_t>(on ? (*buttons & ~(1u << b)) : (*buttons | (1u << b)));
            on = !on;
        }
        rect(s, cx, cy, cell, CELL, on ? p->highlight : p->panel_face);
        if (on)
        {
            rect(s, cx, cy + CELL - 2.0f, cell, 2.0f, p->button_dark);
        }
        if (pressed.focused)
        {
            outline(s, cx, cy, cell, CELL, 0xFFFFFFFFu);
            focused = controls[i].action;
        }
        const char* name = short_label(s, controls[i].label.c_str(), cell - 4.0f);
        float tw = text_width(s, name);
        tw = tw < cell - 4.0f ? tw : cell - 4.0f;
        text_in(s, cx + (cell - tw) * 0.5f, cy, cell - 4.0f, CELL - 1.0f, name, on ? p->text_highlight : p->text_disabled);
        n++;
    }
    retro_ui_pop_id();
    *y += static_cast<float>((n + GRID_COLUMNS - 1) / GRID_COLUMNS) * (CELL + 3.0f);
    return focused;
}

// The creators' right side: the core's pad (the focused button lit), and its buttons under it.
static float creator_pad(const Screen* s, const RemapperWidgetState* state, uint16_t buttons, InputAction focused)
{
    PadPictureLit set;
    buttons_lit(buttons, &set);
    bool minus = false;
    pad_picture_done_add(&set, pad_picture_control(focused, &minus));   // the focused cell, when off
    float px = s->width - SIDE - EDIT_PAD;
    pad_set_at(s, state->emulated, &set, px, s->top + PAD_TOP, EDIT_PAD);
    return px;
}

// COMBO CREATOR: NAME, the core's buttons pressed together (a grid), SAVE.
static void draw_combo_creator(const Screen* s, CoreConfigWindow* config, const std::vector<RemapControl>& controls,
                               const RemapperWidgetState* state, bool appeared, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    float w = (s->split ? s->width - SIDE - EDIT_PAD - 8.0f : s->width - SIDE) - SIDE;
    float y = s->top;
    y = name_row(s, config->combo_edit_name, sizeof(config->combo_edit_name), strings, SIDE, y, w);
    if (appeared)
    {
        touch_ui_focus_next_quiet();   // the grid's first button
    }
    InputAction lit = button_grid(s, "together", controls, &config->combo_edit_buttons, SIDE, &y, w);
    if (s->split)
    {
        creator_pad(s, state, config->combo_edit_buttons, lit);   // the combo's buttons lit
    }
    // SAVE (and DELETE, editing one) in the right column under the drawing, as the menu's buttons.
    float bx = s->split ? s->width - SIDE - EDIT_PAD : SIDE;
    float bw = s->split ? EDIT_PAD : 120.0f;
    float by = s->split ? s->top + PAD_TOP + pad_height(EDIT_PAD) + 10.0f : y + 4.0f;
    if (big_button(s, "##save", bx, by, bw, 22.0f, piccolo_text(strings, Str::remap_combo_save), config->combo_edit_buttons != 0).tapped)
    {
        action->config.press = CoreConfigPress::combo_save;
        config->combo_editing = false;
    }
    if (!config->combo_edit_id.empty() &&
        big_button(s, "##delete", bx, by + 28.0f, bw, 22.0f, piccolo_text(strings, Str::remap_combo_delete), true).tapped)
    {
        action->config.press = CoreConfigPress::combo_delete;
        config->combo_editing = false;
    }
    help_line(s, piccolo_text(strings, Str::remapper_combo_creator), piccolo_text(strings, Str::remap_combos_help),
              s->ui.palette.text, false);
}

// MACRO CREATOR: NAME, REPEAT WHILE HELD, the steps (number, buttons as text,
// < frames >, + STEP, + PAUSE, DELETE; a step's row opens its buttons as a
// grid), RECORD at the right, SAVE. While it records: what it does, STOP.
static void draw_macro_creator(const Screen* s, CoreConfigWindow* config, const MacroRecorder* recorder,
                               const std::vector<RemapControl>& controls, const RemapperWidgetState* state, bool appeared,
                               RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    help_line(s, piccolo_text(strings, Str::remapper_macro_creator), piccolo_text(strings, Str::remap_macros_help), p->text, false);
    float w = (s->split ? s->width - SIDE - EDIT_PAD - 8.0f : s->width - SIDE) - SIDE;
    float y = s->top;
    InputAction lit = InputAction::count;
    if (recorder->state != MacroRecording::off)
    {
        char line[96] = {};
        if (recorder->state == MacroRecording::getting_ready)
        {
            std::snprintf(line, sizeof(line), "%s %u", piccolo_text(strings, Str::remap_macro_get_ready),
                          static_cast<unsigned>(macro_recorder_seconds_left(recorder, state->config_state->now_ms)));
        }
        else
        {
            std::snprintf(line, sizeof(line), "%s", piccolo_text(strings, Str::remap_macro_recording));
        }
        text(s, SIDE, s->top + PAD_TOP, line, YELLOW);
        if (big_button(s, "##stop", SIDE, s->top + PAD_TOP + 14.0f, 100.0f, 22.0f, piccolo_text(strings, Str::remap_macro_stop), true).tapped)
        {
            action->config.press = CoreConfigPress::macro_stop;
        }
        if (s->split)
        {
            creator_pad(s, state, 0, lit);
        }
        return;
    }
    y = name_row(s, config->macro_edit_name, sizeof(config->macro_edit_name), strings, SIDE, y, w);
    // REPEAT WHILE HELD: a switch.
    const char* repeat = piccolo_text(strings, Str::remap_macro_repeat);
    float rw = text_width(s, repeat);
    Pressed toggle = area(s, "##repeat", SIDE, y, rw + 30.0f, 12.0f, true);
    if (toggle.tapped)
    {
        config->macro_edit_repeat = !config->macro_edit_repeat;
    }
    text_in(s, SIDE, y, rw, 12.0f, repeat, toggle.focused ? p->text_highlight : p->text_disabled);
    float sx = SIDE + rw + 8.0f;
    rect(s, sx, y + 1.0f, 20.0f, 10.0f, config->macro_edit_repeat ? p->highlight : p->panel_dark);
    outline(s, sx, y + 1.0f, 20.0f, 10.0f, toggle.focused ? 0xFFFFFFFFu : p->panel_light);
    rect(s, sx + (config->macro_edit_repeat ? 12.0f : 2.0f), y + 3.0f, 6.0f, 6.0f, config->macro_edit_repeat ? 0xFFFFFFFFu : p->panel_light);
    y += 16.0f;
    // The steps.
    std::vector<InputMacroStep>* steps = &config->macro_edit_steps;
    const char* add_step = piccolo_text(strings, Str::remap_macro_add_step);
    const char* add_pause = piccolo_text(strings, Str::remap_macro_add_pause);
    const char* remove = piccolo_text(strings, Str::remap_macro_delete_step);
    List list;
    float save_room = s->split ? 0.0f : 28.0f;
    list_begin(s, &list, "##steps", SIDE, y, w + 6.0f, s->bottom - y - save_room);
    if (appeared)
    {
        touch_ui_focus_next_quiet();
    }
    int32_t act_on = -1;
    int32_t act = 0;   // 1 + STEP, 2 + PAUSE, 3 DELETE
    uint16_t shown_buttons = 0;
    for (size_t i = 0; i < steps->size(); i++)
    {
        InputMacroStep* step = &(*steps)[i];
        float ry = list.top + list.y;
        bool pause = step->buttons == 0;
        bool selected = config->macro_edit_selected == static_cast<int32_t>(i);
        retro_ui_push_index(static_cast<uint32_t>(i));
        // The row itself: its buttons open (a grid under it).
        float right = small_width(s, add_step) + small_width(s, add_pause) + small_width(s, remove) + 3.0f * 2.0f;
        float frames_w = text_width(s, "9999") + 2.0f * text_width(s, PIXEL_FONT_UTF8_ARROW_LEFT) + 12.0f;
        float name_w = list.w - right - frames_w - 6.0f;
        Pressed row = area(s, "##row", list.x, ry, name_w, STEP, true);
        if (row.tapped)
        {
            config->macro_edit_selected = selected ? -1 : static_cast<int32_t>(i);
        }
        rect(s, list.x, ry, list.w, STEP, pause ? p->panel_dark : p->panel_face);
        char number[8] = {};
        std::snprintf(number, sizeof(number), "%u", static_cast<unsigned>(i + 1));
        text_in(s, list.x + 5.0f, ry, 12.0f, STEP, number, p->text_disabled);
        std::string named = buttons_named(step->buttons, controls, strings);   // (a pause: PAUSE)
        text_in(s, list.x + 19.0f, ry, name_w - 21.0f, STEP, named.c_str(), pause ? p->text_disabled : p->text_highlight);
        // < frames >: the arrows' small buttons.
        float fx = list.x + name_w + 3.0f;
        float aw = 0.0f;
        int32_t frames = step->frames;
        if (small_button(s, "##less", fx, ry + 2.0f, PIXEL_FONT_UTF8_ARROW_LEFT, true, &aw).tapped)
        {
            frames -= 1;
        }
        char count[8] = {};
        std::snprintf(count, sizeof(count), "%d", frames);
        float cw = text_width(s, "9999");
        float tw = text_width(s, count);
        text_in(s, fx + aw + 2.0f + (cw - tw) * 0.5f, ry, cw, STEP, count, p->text);
        if (small_button(s, "##more", fx + aw + cw + 4.0f, ry + 2.0f, PIXEL_FONT_UTF8_ARROW_RIGHT, true, &aw).tapped)
        {
            frames += 1;
        }
        macro_steps_set_frames(steps, static_cast<uint32_t>(i), frames, MACRO_FRAMES_MAX);
        float bx = list.x + list.w - right;
        float bw = 0.0f;
        if (small_button(s, "##add_step", bx, ry + 2.0f, add_step, true, &bw).tapped)
        {
            act_on = static_cast<int32_t>(i);
            act = 1;
        }
        bx += bw + 2.0f;
        if (small_button(s, "##add_pause", bx, ry + 2.0f, add_pause, true, &bw).tapped)
        {
            act_on = static_cast<int32_t>(i);
            act = 2;
        }
        bx += bw + 2.0f;
        if (small_button(s, "##delete", bx, ry + 2.0f, remove, true, &bw).tapped)
        {
            act_on = static_cast<int32_t>(i);
            act = 3;
        }
        if (row.focused || selected)
        {
            outline(s, list.x, ry, list.w, STEP, row.focused ? 0xFFFFFFFFu : p->highlight);
        }
        list.y += STEP + 2.0f;
        if (selected)
        {
            shown_buttons = step->buttons;
            // Its buttons, the core's.
            float gy = list.y + 1.0f;
            InputAction focused = button_grid(s, "step", controls, &step->buttons, list.x, &gy, list.w);
            lit = focused != InputAction::count ? focused : lit;
            gy -= list.top;
            list.y = gy + 2.0f;
        }
        retro_ui_pop_id();
    }
    if (steps->empty())
    {
        float bw = 0.0f;
        if (small_button(s, "##first_step", list.x, list.top + list.y, add_step, true, &bw).tapped)
        {
            config->macro_edit_selected = static_cast<int32_t>(macro_steps_add(steps, -1, static_cast<uint16_t>(config->macro_change_steps)));
        }
        list.y += SMALL + 2.0f;
    }
    list_end(s, &list);
    if (act_on >= 0)
    {
        uint32_t at = static_cast<uint32_t>(act_on);
        if (act == 1 || act == 2)
        {
            uint32_t added = macro_steps_add(steps, act_on, static_cast<uint16_t>(act == 1 ? config->macro_change_steps : config->macro_change_pauses));
            config->macro_edit_selected = act == 1 ? static_cast<int32_t>(added) : config->macro_edit_selected;
        }
        else
        {
            macro_steps_delete(steps, at);
            config->macro_edit_selected = macro_steps_after_delete(config->macro_edit_selected, at);
        }
    }
    bool playable = false;
    for (size_t i = 0; i < steps->size(); i++)
    {
        playable = playable || (*steps)[i].buttons != 0;
    }
    // RECORD, SAVE (and DELETE, editing one) in the right column under the drawing.
    float px = s->split ? creator_pad(s, state, shown_buttons, lit) : SIDE;   // the open step's buttons lit
    float bw = s->split ? EDIT_PAD : 120.0f;
    float by = s->split ? s->top + PAD_TOP + pad_height(EDIT_PAD) + 10.0f : s->bottom - 22.0f;
    if (big_button(s, "##record", px, by, bw, 22.0f, piccolo_text(strings, Str::remap_macro_record), true).tapped)
    {
        action->config.press = CoreConfigPress::macro_record;
    }
    if (s->split)
    {
        by += 28.0f;   // under RECORD
    }
    else
    {
        px += bw + 6.0f;   // beside it
    }
    if (big_button(s, "##save", px, by, bw, 22.0f, piccolo_text(strings, Str::remap_combo_save), playable).tapped)
    {
        action->config.press = CoreConfigPress::macro_save;
        config->macro_editing = false;
    }
    if (s->split && !config->macro_edit_id.empty() &&
        big_button(s, "##delete", px, by + 28.0f, bw, 22.0f, piccolo_text(strings, Str::remap_combo_delete), true).tapped)
    {
        action->config.press = CoreConfigPress::macro_delete;
        config->macro_editing = false;
    }
}

static void draw_creator(const Remapper* remapper, const RemapperWidgetParts* parts, const Screen* s,
                         const RemapperWidgetState* state, bool appeared, RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    CoreConfigWindow* config = parts->config;
    if (config == nullptr || c == nullptr || !c->remap_valid)
    {
        help_line(s, "", "", s->ui.palette.text, false);
        return;
    }
    std::vector<RemapControl> controls;
    remap_view_controls(config, c->host, state->strings, &controls);
    if (remapper->page == RemapperPage::combo)
    {
        draw_combo_creator(s, config, controls, state, appeared, action);
    }
    else
    {
        draw_macro_creator(s, config, parts->recorder, controls, state, appeared, action);
    }
}

// --- The widget ----------------------------------------------------------------

static Str page_title(const Remapper* remapper)
{
    switch (remapper->page)
    {
        case RemapperPage::wizard:
            return Str::remapper_remap_all;
        case RemapperPage::edit:
            return Str::remapper_edit_mapping;
        case RemapperPage::combo:
            return Str::remapper_combo_creator;
        case RemapperPage::macro:
            return Str::remapper_macro_creator;
        case RemapperPage::menu:
        case RemapperPage::closed:
            break;
    }
    return Str::remapper_title;
}

// The page (and the wizard's stage) drawn last frame: a page that just
// appeared puts the keys' focus on its first button.
static RemapperPage g_shown = RemapperPage::closed;
static uint32_t     g_shown_tab = 0;
static uint32_t     g_appear_frames = 0;

void remapper_widget_draw(Remapper* remapper, const RemapperWidgetParts* parts, const RemapperWidgetState* state,
                          RetroUiFont* pixel_font, int32_t scale, RemapperWidgetAction* action)
{
    if (!remapper_open_now(remapper))
    {
        g_shown = RemapperPage::closed;
        g_focused = false;
        return;
    }
    bool changed = g_shown != remapper->page || (remapper->page == RemapperPage::edit && g_shown_tab != remapper->edit_tab);
    g_appear_frames = changed ? 2 : (g_appear_frames > 0 ? g_appear_frames - 1 : 0);
    bool appeared = g_appear_frames > 0;   // (twice: a list's child window takes the focus from its second frame)
    g_shown = remapper->page;
    g_shown_tab = remapper->edit_tab;
    remapper->select_tab = false;
    retro_ui_push_theme(pixel_font, scale);
    char title[200] = {};
    std::snprintf(title, sizeof(title), piccolo_text(state->strings, Str::remapper_heading),
                  piccolo_text(state->strings, page_title(remapper)), static_cast<unsigned>(remapper->port + 1),
                  state->controller, state->device);
    Screen s;
    begin_screen(&s, title, pixel_font, scale);
    switch (remapper->page)
    {
        case RemapperPage::menu:
            draw_menu(remapper, &s, state, appeared, action);
            break;
        case RemapperPage::wizard:
            if (remapper->wizard.stage == RemapWizardStage::intro)
            {
                draw_intro(&s, state, action);
            }
            else if (remapper->wizard.stage == RemapWizardStage::step)
            {
                draw_step(remapper, &s, state);
            }
            break;
        case RemapperPage::edit:
            draw_edit(remapper, parts, &s, state, appeared, action);
            break;
        case RemapperPage::combo:
        case RemapperPage::macro:
            draw_creator(remapper, parts, &s, state, appeared, action);
            break;
        case RemapperPage::closed:
            break;
    }
    touch_ui_end_screen();
    retro_ui_pop_theme();
}
