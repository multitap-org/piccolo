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
#include "remap_edit.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "side_panel.h"
#include "touch_ui.h"

// The widget is the full-screen GUI (Andrés, 2026-12-05: "los widgets son la
// fullscreen GUI, con botones grandes y mejor estética que las ventanas
// típicas"): its own drawing over the game, laid out in retro pixels after
// mockup v4 (the X1's 480 x 270) and Andrés's first test (round 2: EDIT
// MAPPING is the reference). CONTROLS' logic, not its drawing.
//
// Every screen: the game covered at 90 %; the title bar; the pad at the top
// of the left column, in the same place on every screen; under it the
// focused item's help, straight on the backdrop; the page at the right; the
// button guide's band at the bottom. Lit and picked buttons in the theme's
// LIT color, mapped ones in its MAPPED color (never a fixed yellow).

constexpr float TITLE = 22.0f;          // the title bar
constexpr float SIDE = 10.0f;           // the body's sides
constexpr float BODY_TOP = 8.0f;        // ...and its top, under the title bar
constexpr float LEFT = 166.0f;          // the pad's column (EDIT MAPPING's, r2a060)
constexpr float PAD = 150.0f;           // the pad, at the column's top on every screen
constexpr float PAD_EDGE = 12.0f;       // where its body starts (8 of its 100 units): captions, prompt and help line up there
constexpr float GAP = 12.0f;            // between the left column and the page
constexpr float RIGHT = 168.0f;         // the menu's buttons' column
constexpr float LABEL = 58.0f;          // SCOPE / CORE DEVICE's labels
constexpr float FIELD = 16.0f;          // a field, a tab
constexpr float SELECTOR = 20.0f;       // SCOPE / CORE DEVICE's < value > rows
constexpr float ITEM = 30.0f;           // a menu button (LOAD GAME's, thicker)
constexpr float ITEM_GAP = 6.0f;
constexpr float ANSWERS_MAX = 220.0f;   // a step's answers, at most
constexpr uint32_t ANSWER_ROWS = 8;
constexpr float ANSWER_ROW = 9.0f;
constexpr float DOT = 6.0f;
constexpr float ROW = 19.0f;            // EDIT MAPPING's rows
constexpr float ROW_NAME = 76.0f;   // a row's name, at least (names_width)
constexpr float ROW_INPUTS = 60.0f;   // ...what it leaves for the inputs beside it
constexpr float PRESET = 30.0f;         // a preset's card, at least: its name, then its line
constexpr float SMALL = 13.0f;          // a row's small buttons, a chip
constexpr float CELL = 20.0f;           // COMBO CREATOR's grid
constexpr uint32_t GRID_COLUMNS = 6;
constexpr float STEP = 17.0f;           // MACRO CREATOR's steps
constexpr float ACTION = 20.0f;         // the creators' buttons under their list
constexpr float NARROW = 400.0f;        // narrower than this: no pad column (a phone upright)

// --- The screen ----------------------------------------------------------------

struct Screen
{
    TouchUi ui;
    float   width = 0.0f;    // retro pixels
    float   height = 0.0f;   // down to the button guide's band
    float   top = 0.0f;      // the body's top
    float   bottom = 0.0f;   // ...and bottom
    bool    split = true;    // room for the pad's column
    float   help_room = 0.0f;   // narrow (no pad column): the help's space under `bottom`, kept whatever has the focus
    bool    touch = false;   // a finger drives (the phone UI): a first tap picks a card, the second acts
};

// The focused item's help this frame (the rows and buttons set it while
// drawn; the page draws it under the pad at the end).
static const char* g_help = nullptr;

static uint32_t alpha(uint32_t argb, uint32_t a)
{
    return (argb & 0x00FFFFFFu) | (a << 24);
}

static void rect(const Screen* s, float x, float y, float w, float h, uint32_t argb)
{
    touch_ui_rect(&s->ui, x, y, w, h, argb);
}

// A button's, card's or row's face: the theme's rounded corners (square at
// radius 0). The backdrop, title bar and guide band stay on rect().
static void face(const Screen* s, float x, float y, float w, float h, uint32_t argb)
{
    touch_ui_face(&s->ui, x, y, w, h, argb);
}

static void lipped(const Screen* s, float x, float y, float w, float h, float lip, uint32_t argb, uint32_t lip_argb)
{
    touch_ui_lipped_face(&s->ui, x, y, w, h, lip, argb, lip_argb);
}

// The focus outline of a face: rounded like it.
static void outline(const Screen* s, float x, float y, float w, float h, uint32_t argb)
{
    touch_ui_outline(&s->ui, x, y, w, h, 1.0f, argb);
}

// An edge that stays square (a dialog's panel, a text field).
static void outline_square(const Screen* s, float x, float y, float w, float h, uint32_t argb)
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

// Text broken at spaces into lines no wider than `w` from x (left aligned);
// from byte `lit_from` on in `lit` (the step's button). Returns the height,
// and the last line's right end through *end_x.
static float text_lines(const Screen* s, float x, float y, float w, const char* t, uint32_t argb, size_t lit_from, uint32_t lit,
                        float* end_x)
{
    float space = text_width(s, " ");
    float line_width = 0.0f;   // the words on this line so far
    float wx = x;
    float ly = y;
    bool any = false;
    *end_x = x;
    size_t at = 0;
    while (true)
    {
        while (t[at] == ' ')
        {
            at++;
        }
        if (t[at] == '\0')
        {
            break;
        }
        size_t start = at;
        while (t[at] != ' ' && t[at] != '\0')
        {
            at++;
        }
        char word[160] = {};
        std::snprintf(word, sizeof(word), "%.*s", static_cast<int>(at - start), t + start);
        float word_width = text_width(s, word);
        if (any && line_width + space + word_width > w)
        {
            wx = x;
            ly += 10.0f;
            line_width = word_width;
        }
        else
        {
            line_width += (any ? space : 0.0f) + word_width;
        }
        any = true;
        wx += text(s, wx, ly, word, start >= lit_from ? lit : argb);
        *end_x = wx;
        wx += space;
    }
    return any ? ly - y + 10.0f : 0.0f;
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

// Room for the pads' column beside the page.
static bool has_split(int32_t scale)
{
    TouchUi ui;
    ui.scale = scale;
    return touch_ui_width(&ui) >= NARROW;
}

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
    const RetroUiPalette* p = &s->ui.palette;
    // The game covered by every widget's own backdrop, whatever BACKGROUND
    // TRANSPARENCY says (that one is for menus and windows; the app draws none
    // under a full-screen widget): the title bar's color at 80 % (r2a073).
    rect(s, 0.0f, 0.0f, s->width + 1.0f, touch_ui_height(&s->ui) + 1.0f, retro_ui_widget_backdrop());
    if (retro_ui_bottom_reserved() <= 0.0f)
    {
        // Under the button guide: its room at the bottom (a phone's strip is reserved already), one
        // color across the whole width (the guide's own goes only behind its items).
        float guide = retro_ui_guide_height() > 0.0f ? retro_ui_guide_height() : SIDE_PANEL_GUIDE;   // (two lines upright)
        s->height -= guide;
        rect(s, 0.0f, s->height, s->width + 1.0f, guide + 1.0f, alpha(p->panel_dark, 0xFF));
    }
    rect(s, 0.0f, 0.0f, s->width + 1.0f, TITLE, alpha(p->panel_dark, 0xEB));
    rect(s, 0.0f, TITLE - 1.0f, s->width + 1.0f, 1.0f, p->panel_light);
    text_in(s, SIDE, 0.0f, s->width - 2.0f * SIDE, TITLE, title, p->text_highlight);
    s->top = TITLE + BODY_TOP;
    s->bottom = s->height - 6.0f;
    s->split = has_split(scale);
    g_help = nullptr;
}

// The pad's place: the left column's top (EDIT MAPPING's), the same on every screen.
static float pad_x()
{
    return SIDE + (LEFT - PAD) * 0.5f;
}

static float pad_height(float width)
{
    return std::ceil(width * 0.46f);
}

// Where the page at the right starts.
static float page_x(const Screen* s)
{
    return s->split ? SIDE + LEFT + GAP : SIDE;
}

constexpr size_t BUTTONS_NAME_MAX = 256;   // a combo's or a macro's buttons, as text
constexpr float HELP_INSET = 6.0f;   // narrow: the help inside its space at the bottom

// The help's space at the bottom of a narrow screen: as tall as the longest
// help the pages give, so nothing moves when the focus does.
static float help_room(const Screen* s, const Localization* strings)
{
    static const Str LONGEST[] = {Str::remap_scope_help,      Str::remap_turbo_help,         Str::remap_turbo_button_help,
                                  Str::remap_macro_record_help, Str::remapper_same_pad,      Str::remap_combos_help,
                                  Str::remap_macros_help,     Str::remapper_remap_all_help,  Str::remapper_set_help,
                                  Str::remap_turbo_frequency_help, Str::remap_controller_help, Str::remap_device_help};
    float w = s->width - 2.0f * (SIDE + HELP_INSET);
    float tallest = 0.0f;
    for (size_t i = 0; i < sizeof(LONGEST) / sizeof(LONGEST[0]); i++)
    {
        float h = touch_ui_text_wrapped_height(&s->ui, w, piccolo_text(strings, LONGEST[i]), TouchText::normal);
        tallest = h > tallest ? h : tallest;
    }
    return std::ceil(tallest) + 2.0f * HELP_INSET;
}

// The focused item's help (and the step's notice): in the left column from
// `y`, under the pad and its captions, no box; on a narrow screen in its own
// space at the bottom (help_room).
static void help_text(const Screen* s, float y, const char* line, uint32_t argb)
{
    if (line == nullptr || line[0] == '\0')
    {
        return;
    }
    float end_x = 0.0f;
    if (!s->split)
    {
        // Its own space under the page (help_room), never over it (Andrés, 2026-12-21).
        touch_ui_push_clip(&s->ui, SIDE, s->bottom, s->width - 2.0f * SIDE, s->help_room);
        text_lines(s, SIDE + HELP_INSET, s->bottom + HELP_INSET, s->width - 2.0f * (SIDE + HELP_INSET), line, argb,
                   std::strlen(line), argb, &end_x);
        touch_ui_pop_clip();
        return;
    }
    float x = pad_x() + PAD_EDGE;
    text_lines(s, x, y, SIDE + LEFT - x, line, argb, std::strlen(line), argb, &end_x);
}

// --- Buttons -------------------------------------------------------------------

struct Pressed
{
    bool tapped = false;
    bool focused = false;   // the keys' focus, or the mouse over it
};

// A button the keys reach. Nothing drawn here.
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

// A big button (LOAD GAME's, thicker): the label at the left, > at the end;
// `primary`: the highlight color, the page's main action (SAVE). Focused: the
// highlight and a 1r outline. `help`: what it does, under the pad while focused.
static Pressed big_button(const Screen* s, const char* id, float x, float y, float w, float h, const char* label, bool enabled,
                          bool primary, const char* help)
{
    const RetroUiPalette* p = &s->ui.palette;
    Pressed b = area(s, id, x, y, w, h, enabled);
    face(s, x, y + 3.0f, w, h, 0x59000000u);   // its shadow
    bool lit = b.focused || (primary && enabled);
    lipped(s, x, y, w, h, 2.0f, lit ? p->highlight : p->button_idle, p->button_dark);   // (at rest: the theme's second button color, r2a071)
    if (b.focused)
    {
        outline(s, x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, p->edge);
        g_help = help != nullptr ? help : g_help;
    }
    uint32_t color = !enabled ? p->text_disabled : (lit ? p->text_highlight : p->button_idle_text);
    text_in(s, x + 9.0f, y, w - 26.0f, h - 2.0f, label, color);
    text_in(s, x + w - 14.0f, y, 6.0f, h - 2.0f, ">", color);
    return b;
}

// A row's small button (+, SET, RESET, CLEAR): as wide as its label. Its width through *w.
static Pressed small_button(const Screen* s, const char* id, float x, float y, const char* label, bool enabled, float* w,
                            const char* help)
{
    const RetroUiPalette* p = &s->ui.palette;
    float width = text_width(s, label) + 7.0f;
    *w = width;
    Pressed b = area(s, id, x, y, width, SMALL, enabled);
    lipped(s, x, y, width, SMALL, 1.0f, b.focused ? p->highlight : p->button_idle, p->button_dark);
    if (b.focused)
    {
        outline(s, x, y, width, SMALL, p->edge);
        g_help = help != nullptr ? help : g_help;
    }
    text_in(s, x + 4.0f, y, width - 4.0f, SMALL - 1.0f, label,
            !enabled ? p->text_disabled : (b.focused ? p->text_highlight : p->button_idle_text));
    return b;
}

static float small_width(const Screen* s, const char* label)
{
    return text_width(s, label) + 7.0f;
}

// A < VALUE > selector in the big buttons' style (r2a050): its label in a
// column `label_w` wide, the row SELECTOR tall; left / right while focused,
// or a tap on an arrow, step it (a tap in the middle: the next one). Returns
// -1, +1 or 0.
// SCOPE's override boxes, left of the row, as the settings' (a remap has no
// folder's): the core's and the game's, filled where that remap exists
// (Andrés, 2026-12-17).
static void remap_boxes(const Screen* s, const RemapperWidgetState* state, float right, float y)
{
    bool lit[2] = {state->core_remap, state->game_remap};
    uint32_t colors[2] = {s->ui.palette.override_core, s->ui.palette.override_game};
    constexpr float SQUARE = 6.0f;   // the settings' squares
    float box = text_width(s, "W") + 4.0f;
    float top = y + std::floor((SELECTOR - box) * 0.5f);
    for (int i = 0; i < 2; i++)
    {
        float bx = right - static_cast<float>(2 - i) * (box + 2.0f);
        float inset = std::floor((box - SQUARE) * 0.5f);
        if (lit[i])
        {
            rect(s, bx + inset, top + inset, SQUARE, SQUARE, colors[i]);
        }
        else
        {
            outline_square(s, bx + inset, top + inset, SQUARE, SQUARE, colors[i]);
        }
    }
}

static int32_t selector_row(const Screen* s, const char* id, const char* label, float label_w, float x, float y, float w,
                            const char* value, bool can_step, const char* help)
{
    const RetroUiPalette* p = &s->ui.palette;
    text_in(s, x, y, label_w, SELECTOR, label, p->text);
    float bx = x + label_w;
    float bw = w - label_w;
    float arrow = 16.0f;
    int32_t step = 0;
    retro_ui_push_id(id);
    bool held = false;
    if (can_step && touch_ui_area(&s->ui, "##less", bx, y, arrow, SELECTOR, &held, TouchNav::taps_only))
    {
        step = -1;
    }
    if (can_step && touch_ui_area(&s->ui, "##more", bx + bw - arrow, y, arrow, SELECTOR, &held, TouchNav::taps_only))
    {
        step = 1;
    }
    // The middle is narrower than the face: ImGui's own focus frame around it
    // would peek out above and below our outline (a second widget behind it).
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    Pressed middle = area(s, "##value", bx + arrow, y, bw - 2.0f * arrow, SELECTOR, true);
    ImGui::PopStyleColor();
    retro_ui_pop_id();
    if (middle.tapped && can_step)
    {
        step = 1;
    }
    if (ImGui::IsItemFocused() && can_step)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft))
        {
            step = -1;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight))
        {
            step = 1;
        }
    }
    lipped(s, bx, y, bw, SELECTOR, 2.0f, middle.focused ? p->highlight : p->button_idle, p->button_dark);
    if (middle.focused)
    {
        outline(s, bx - 1.0f, y - 1.0f, bw + 2.0f, SELECTOR + 2.0f, p->edge);
        g_help = help;
    }
    uint32_t on_face = middle.focused ? p->text_highlight : p->button_idle_text;
    uint32_t arrows = can_step ? on_face : p->text_disabled;
    text_in(s, bx + 5.0f, y, arrow, SELECTOR - 2.0f, PIXEL_FONT_UTF8_ARROW_LEFT, arrows);
    text_in(s, bx + bw - arrow + 4.0f, y, arrow, SELECTOR - 2.0f, PIXEL_FONT_UTF8_ARROW_RIGHT, arrows);
    float vw = text_width(s, value);
    float room = bw - 2.0f * arrow - 4.0f;
    vw = vw < room ? vw : room;
    text_in(s, bx + arrow + 2.0f + std::floor((room - vw) * 0.5f), y, room, SELECTOR - 2.0f, value, on_face);
    return step;
}

// --- The pads ------------------------------------------------------------------

// A mouse's parts from a set built for pads: its actions rode on controls a mouse never has (pad_pictures.h).
static PadPictureMouseLit mouse_lit_of(const PadPictureLit* set)
{
    uint32_t left = static_cast<uint32_t>(pad_picture_mouse_control(PadPictureMousePart::left));
    uint32_t right = static_cast<uint32_t>(pad_picture_mouse_control(PadPictureMousePart::right));
    uint32_t move = static_cast<uint32_t>(pad_picture_mouse_control(PadPictureMousePart::movement));
    PadPictureMouseLit mouse;
    mouse.left_lit = set->lit[left];
    mouse.right_lit = set->lit[right];
    mouse.move_lit = set->lit[move];
    mouse.left_done = set->done[left];
    mouse.right_done = set->done[right];
    mouse.move_done = set->done[move];
    return mouse;
}

// Retro pixels per unit of a drawing `width` wide (100 units). One taller than
// the DS (an upright Game Boy) is drawn smaller: no taller than it.
static float picture_unit(const InputLayout* layout, float width)
{
    float height = pad_picture_height(layout);
    return width / 100.0f * (height > PAD_PICTURE_DS_HEIGHT ? PAD_PICTURE_DS_HEIGHT / height : 1.0f);
}

// The height of a drawing `width` retro pixels wide: a mouse's is a pad's.
static float picture_height(PadPictureKind kind, const InputLayout* layout, float width)
{
    if (kind == PadPictureKind::ds)
    {
        return std::floor(width * PAD_PICTURE_DS_HEIGHT / 100.0f);
    }
    return std::ceil(picture_unit(kind == PadPictureKind::pad ? layout : nullptr, width) *
                     pad_picture_height(kind == PadPictureKind::pad ? layout : nullptr));
}

// A pad `width` retro pixels wide with its top left at (x, y) (100 x 46 units);
// the core's console, mouse or DS (`kind`) is drawn in its place (picture_height).
static void pad_set_at(const Screen* s, PadPictureKind kind, const InputLayout* layout, const PadPictureLit* set, float x, float y,
                       float width)
{
    float block = static_cast<float>(s->ui.scale);
    cursor_at(s, x, y);
    if (kind == PadPictureKind::mouse)
    {
        PadPictureMouseLit mouse = mouse_lit_of(set);
        pad_picture_draw_mouse_on_dark(&mouse, width / 100.0f * block, width * block);
        return;
    }
    if (kind == PadPictureKind::ds)
    {
        pad_picture_draw_ds_on_dark(set, width / 100.0f * block, width * block);
        return;
    }
    pad_picture_draw_on_dark_set(layout, PadView::front, set, picture_unit(layout, width) * block, width * block);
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

// The core's pad at its place (nullptr: nothing lit). Returns where what goes under it starts.
static float core_pad(const Screen* s, const RemapperWidgetState* state, const PadPictureLit* set)
{
    if (!s->split)
    {
        return s->top;
    }
    PadPictureLit none;
    pad_set_at(s, state->picture_kind, state->emulated, set != nullptr ? set : &none, pad_x(), s->top, PAD);
    return s->top + picture_height(state->picture_kind, state->emulated, PAD) + 5.0f;
}

// "MAPPING: <controller>" / "TO: <core device>" under the pad, at its body's
// left edge (r2a052). Returns where the help goes.
static float captions(const Screen* s, const RemapperWidgetState* state, float y)
{
    if (!s->split)
    {
        return y;
    }
    const RetroUiPalette* p = &s->ui.palette;
    const char* lines[2] = {piccolo_text(state->strings, Str::remapper_mapping_caption),
                            piccolo_text(state->strings, Str::remapper_to_caption)};
    // The table's name for the drawing, else the core's own name for the device.
    const char* names[2] = {state->controller, state->picture_name[0] != '\0' ? state->picture_name : state->device};
    float x = pad_x() + PAD_EDGE;
    for (uint32_t i = 0; i < 2; i++)
    {
        char line[160] = {};
        std::snprintf(line, sizeof(line), lines[i], names[i]);
        touch_ui_text_fit(&s->ui, x, y + static_cast<float>(i) * 10.0f, SIDE + LEFT - x, line, p->text, TouchText::normal);
    }
    return y + 30.0f;
}

// --- MENU --------------------------------------------------------------------

static const Str ITEM_LABELS[static_cast<uint32_t>(RemapperItem::count)] = {
    Str::remapper_remap_all, Str::remapper_presets, Str::remapper_edit_mapping, Str::remapper_combo_creator,
    Str::remapper_macro_creator};
static const Str ITEM_HELP[static_cast<uint32_t>(RemapperItem::count)] = {
    Str::remapper_remap_all_help, Str::remapper_presets_help, Str::remapper_edit_mapping_help, Str::remapper_combo_creator_help,
    Str::remapper_macro_creator_help};

static void test_button(const Screen* s, const RemapperWidgetState* state, float right, RemapperWidgetAction* action);

static void draw_menu(Remapper* remapper, const Screen* s, const RemapperWidgetState* state, bool appeared,
                      RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    float help_y = captions(s, state, core_pad(s, state, nullptr));
    float w = s->split ? RIGHT : s->width - 2.0f * SIDE;
    float x = s->width - SIDE - w;
    float y = s->top;
    // SCOPE (CORE or GAME, never GLOBAL) and CORE DEVICE (QUICK MENU >
    // CONTROLLERS' value) as < VALUE > rows; the labels' column LABEL wide, or the longer label's.
    float label_w = text_width(s, piccolo_text(strings, Str::quick_menu_device)) + 6.0f;
    float scope_w = text_width(s, piccolo_text(strings, Str::remapper_scope)) + 6.0f;
    label_w = label_w > scope_w ? label_w : scope_w;
    float controller_w = text_width(s, piccolo_text(strings, Str::remapper_controller)) + 6.0f;
    label_w = label_w > controller_w ? label_w : controller_w;
    label_w = label_w > LABEL ? label_w : LABEL;
    const char* core = piccolo_text(strings, Str::remapper_scope_core);
    const char* game = piccolo_text(strings, Str::remapper_scope_game);
    // (The rows reach further left than the buttons: room for the values.)
    float sel_x = s->split ? x - 40.0f : x;
    float sel_w = s->split ? w + 40.0f : w;
    // CONTROLLER: the one mapped, another if it was opened for the wrong one (Andrés, 2026-12-17).
    action->controller_step = selector_row(s, "controller", piccolo_text(strings, Str::remapper_controller), label_w, sel_x, y,
                                           sel_w, state->controller, state->other_controllers,
                                           piccolo_text(strings, Str::remap_controller_help));
    y += SELECTOR + 4.0f;
    int32_t step = selector_row(s, "scope", piccolo_text(strings, Str::remapper_scope), label_w, sel_x, y, sel_w,
                                state->game_scope ? game : core, state->has_game, piccolo_text(strings, Str::remap_scope_help));
    remap_boxes(s, state, sel_x - 6.0f, y);
    if (step != 0)
    {
        action->set_scope = true;
        action->scope_game = !state->game_scope;
    }
    y += SELECTOR + 4.0f;
    const LibretroPortControllers* devices = state->devices;
    bool choices = devices != nullptr && devices->count >= 2;
    step = selector_row(s, "device", piccolo_text(strings, Str::quick_menu_device), label_w, sel_x, y, sel_w, state->device, choices,
                        piccolo_text(strings, Str::remap_device_help));
    if (step != 0 && choices)
    {
        uint32_t at = 0;
        for (uint32_t t = 0; t < devices->count; t++)
        {
            at = devices->types[t].id == state->device_id ? t : at;
        }
        at = step > 0 ? (at + 1) % devices->count : (at + devices->count - 1) % devices->count;
        action->set_device = true;
        action->device = devices->types[at].id;
    }
    y += SELECTOR + 4.0f + 6.0f;
    // The buttons, stacked, all as wide.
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
        char id[24] = {};
        std::snprintf(id, sizeof(id), "##item%u", static_cast<unsigned>(i));
        if (appeared && remapper->focused == static_cast<RemapperItem>(i))
        {
            retro_ui_focus_next();   // where it was (REMAP ALL at first)
        }
        // (A keyboard, or a device no preset fits: greyed.)
        bool enabled = static_cast<RemapperItem>(i) != RemapperItem::presets || !state->presets.empty();
        Pressed b = big_button(s, id, x, y, w, tall, piccolo_text(strings, ITEM_LABELS[i]), enabled, false,
                               piccolo_text(strings, ITEM_HELP[i]));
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
    help_text(s, help_y, g_help, s->ui.palette.text);
    if (state->driver == RemapperDriver::pointer)
    {
        // With the mouse or a finger, CLOSE (a pad's is in the button guide).
        float bw = 0.0f;
        const char* close = piccolo_text(strings, Str::remap_wizard_close);
        if (small_button(s, "##close", s->width - SIDE - small_width(s, close), (TITLE - SMALL) * 0.5f, close, true, &bw, nullptr).tapped)
        {
            action->close = true;
        }
        test_button(s, state, s->width - SIDE - small_width(s, close), action);
    }
}

// TEST, left of CLOSE / BACK (ending at `right`): to the game to try the
// remap; back with REMAP held (Andrés, 2026-12-17).
static void test_button(const Screen* s, const RemapperWidgetState* state, float right, RemapperWidgetAction* action)
{
    float bw = 0.0f;
    const char* test = piccolo_text(state->strings, Str::remapper_test);
    float x = right - 4.0f - small_width(s, test);
    if (small_button(s, "##test", x, (TITLE - SMALL) * 0.5f, test, true, &bw, nullptr).tapped)
    {
        action->test = true;
    }
}

// --- WIZARD ------------------------------------------------------------------

static void draw_intro(const Screen* s, const RemapperWidgetState* state, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    float help_y = captions(s, state, core_pad(s, state, nullptr));
    float x = page_x(s);
    float w = s->width - SIDE - x;
    float y = s->top + 10.0f;
    y += touch_ui_text_wrapped(&s->ui, x, y, w, piccolo_text(strings, Str::remapper_intro), p->text, TouchText::normal) + 10.0f;
    char line[96] = {};
    std::snprintf(line, sizeof(line), piccolo_text(strings, Str::remapper_starting_in), static_cast<unsigned>(state->seconds_left));
    float tw = text(s, x, y, line, p->text);
    ring(s, x + tw + 6.0f, y, state->intro_progress, p->lit);
    help_text(s, help_y, piccolo_text(strings, Str::remapper_remap_all_help), p->text);
    if (state->driver == RemapperDriver::pointer)
    {
        // START NOW and BACK for the mouse and a finger (a pad's are in the button guide).
        float by = y + 20.0f;
        float bw = (w - 6.0f) * 0.5f;
        bw = bw < 100.0f ? bw : 100.0f;
        if (big_button(s, "##start", x, by, bw, 22.0f, piccolo_text(strings, Str::remapper_start_now), true, true, nullptr).tapped)
        {
            action->wizard = RemapWizardPress::start;
        }
        if (big_button(s, "##back", x + bw + 6.0f, by, bw, 22.0f, piccolo_text(strings, Str::remap_wizard_back), true, false, nullptr).tapped)
        {
            action->wizard = RemapWizardPress::back;
        }
    }
}

// The answers so far, a row per button of the core's pad: what was held for
// it, the current one outlined in the LIT color; ANSWER_ROWS of them,
// scrolling by itself to keep the current one in view.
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
    // The names' column as wide as the widest (LEFT TRIGGER), at most 60 %.
    float label = 34.0f;
    for (uint32_t r = 0; r < state->row_count; r++)
    {
        float lw = text_width(s, short_label(s, state->row_label[r], w * 0.6f));
        label = lw > label ? lw : label;
    }
    label = label < w * 0.6f ? label : w * 0.6f;
    for (uint32_t r = first; r < last; r++)
    {
        float ry = y + static_cast<float>(r - first) * (ANSWER_ROW + 1.0f);
        bool current = r == wizard->at;
        bool reached = state->row_value[r][0] != '\0';
        uint32_t color = current ? p->lit : (reached ? p->text : p->text_disabled);
        if (current)
        {
            face(s, x, ry, w - 5.0f, ANSWER_ROW, p->button_face);
            outline(s, x, ry, w - 5.0f, ANSWER_ROW, p->lit);
        }
        text_in(s, x + 3.0f, ry, label, ANSWER_ROW, short_label(s, state->row_label[r], label),
                current ? p->lit : (reached ? p->text_highlight : color));
        text_in(s, x + 3.0f + label + 6.0f, ry, w - label - 17.0f, ANSWER_ROW, reached ? state->row_value[r] : "", color);
    }
    // Its scroll bar.
    if (state->row_count > ANSWER_ROWS)
    {
        float tall = static_cast<float>(ANSWER_ROWS) * (ANSWER_ROW + 1.0f) - 1.0f;
        rect(s, x + w - 2.0f, y, 2.0f, tall, alpha(p->button_dark, 0x80));
        float size = std::floor(tall * static_cast<float>(ANSWER_ROWS) / static_cast<float>(state->row_count));
        float at = std::floor(tall * static_cast<float>(first) / static_cast<float>(state->row_count));
        rect(s, x + w - 2.0f, y + at, 2.0f, size, p->lit_done);
    }
}

// A step: the core's pad lit, the prompt and the dots under it at its edge,
// the answers at the right. No step counter and no buttons (touch too): it
// moves on by itself.
static void draw_step(const Remapper* remapper, const Screen* s, const RemapperWidgetState* state)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    const RemapWizard* wizard = &remapper->wizard;
    // The asked button LIT, the ones answered (bound or reset) MAPPED.
    PadPictureLit set;
    pad_picture_lit_add(&set, state->lit, state->minus);
    for (uint32_t i = 0; i < wizard->actions.size() && i < wizard->answers.size(); i++)
    {
        if (wizard->answers[i] == RemapWizardAnswer::bound || wizard->answers[i] == RemapWizardAnswer::reset)
        {
            bool minus = false;
            pad_picture_done_add(&set, pad_picture_control_on(state->picture_kind, wizard->actions[i], &minus));
        }
    }
    float y = core_pad(s, state, &set);
    float x = s->split ? pad_x() + PAD_EDGE : SIDE;
    float column = s->split ? SIDE + LEFT - x : s->width * 0.4f;
    // HOLD THE BUTTON YOU WANT FOR <the button, LIT>; the hold ring once something is held.
    const char* format = piccolo_text(strings, Str::remap_wizard_press);
    const char* mark = std::strstr(format, "%s");
    size_t lit_from = mark != nullptr ? static_cast<size_t>(mark - format) : std::strlen(format);
    char line[256] = {};
    std::snprintf(line, sizeof(line), format, wizard->labels[wizard->at].c_str());
    float end_x = 0.0f;
    float h = text_lines(s, x, y, column - 10.0f, line, p->text_highlight, lit_from, p->lit, &end_x);
    if (state->bind_progress > 0.0f)
    {
        ring(s, end_x + 4.0f, y + h - 10.0f, state->bind_progress, p->lit);
    }
    y += h + 4.0f;
    // The dots: done MAPPED, UNCHANGED dim, the current one LIT.
    uint32_t total = static_cast<uint32_t>(wizard->actions.size());
    for (uint32_t i = 0; i < total; i++)
    {
        RemapWizardDot dot = remap_wizard_dot(wizard, i);
        bool skipped = i < wizard->answers.size() && wizard->answers[i] == RemapWizardAnswer::skipped;
        uint32_t color = dot == RemapWizardDot::current ? p->lit
                         : dot == RemapWizardDot::done ? (skipped ? p->text_disabled : p->lit_done)
                                                       : p->button_dark;
        rect(s, x + static_cast<float>(i) * (DOT + 3.0f), y, DOT, DOT, color);
    }
    y += DOT + 10.0f;
    // The answers: nearer the pad and wider (r2a057).
    float ax = s->split ? SIDE + LEFT + std::floor(s->width * 0.04f) : x + column;
    float aw = s->width - SIDE - ax;
    aw = aw < ANSWERS_MAX ? aw : ANSWERS_MAX;
    float answers_h = static_cast<float>(ANSWER_ROWS) * (ANSWER_ROW + 1.0f);
    float ay = s->top + std::floor((s->bottom - s->top - answers_h) * 0.5f);
    draw_answers(s, wizard, state, ax, ay, aw);
    if (state->driver == RemapperDriver::remapped)
    {
        help_text(s, y, piccolo_text(strings, Str::remapper_same_pad), p->lit);
    }
    else
    {
        help_text(s, y, piccolo_text(strings, Str::remapper_remap_all_help), p->text);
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
    float name_w = ROW_NAME;   // the names' column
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
    uint64_t left = bind_capture_seconds_left(capture, c->now_ms);
    input_window_draw_waiting(c->remap_pad != nullptr && c->remap_pad->kind == InputDeviceKind::keyboard, left, c->hold_progress,
                              state->strings);
}

struct RowButtons
{
    const char* labels[5] = {};
    bool        enabled[5] = {};
    const char* helps[5] = {};   // each one's help, under the pad while focused
    uint32_t    count = 0;
};

// A card's height: its name, inputs and buttons on one line beside the pad's
// column; on a narrow screen (a phone upright) the name and inputs, then its
// buttons on a second line (Andrés, 2026-12-21).
static float card_height(const Screen* s)
{
    return s->split ? ROW : 2.0f * ROW;
}

// The card a finger picked (its id; 0: none): on a phone a first tap picks
// a card, the second acts, as SETTINGS' cards (Andrés, 2026-12-21). The keys
// act at once. Another page or tab drops it.
static ImGuiID      g_picked_card = 0;
static RemapperPage g_shown_card_page = RemapperPage::closed;
static uint32_t     g_shown_card_tab = 0;

// The row's face and its small buttons (at its right, or on its second line);
// returns which was tapped (-1 none) and *focused.
static int32_t row_frame(const Screen* s, const List* list, const char* id, float y, const char* name, bool lit,
                         const RowButtons* buttons, bool* focused, float* chips_w)
{
    const RetroUiPalette* p = &s->ui.palette;
    float sy = list->top + y;
    float height = card_height(s);
    face(s, list->x, sy, list->w, height, p->panel_face);
    text_in(s, list->x + 6.0f, sy, list->name_w, ROW, short_label(s, name, list->name_w), lit ? p->lit : p->text_highlight);
    float bx = list->x + list->w - 4.0f;
    for (uint32_t b = 0; b < buttons->count; b++)
    {
        bx -= small_width(s, buttons->labels[b]) + 2.0f;
    }
    float chips_end = s->split ? bx : list->x + list->w - 4.0f;
    *chips_w = chips_end - (list->x + 6.0f + list->name_w + 5.0f) - 3.0f;
    float buttons_y = s->split ? sy : sy + ROW;
    ImGuiID card = ImGui::GetID(id);
    bool picked = g_picked_card == card;
    bool finger = s->touch && !ImGui::GetIO().NavVisible;
    int32_t tapped = -1;
    *focused = false;
    retro_ui_push_id(id);
    float x = bx + 2.0f;
    for (uint32_t b = 0; b < buttons->count; b++)
    {
        char bid[16] = {};
        std::snprintf(bid, sizeof(bid), "##%u", static_cast<unsigned>(b));
        float w = 0.0f;
        Pressed pressed = small_button(s, bid, x, buttons_y + (ROW - SMALL) * 0.5f, buttons->labels[b], buttons->enabled[b], &w,
                                       buttons->helps[b]);
        tapped = pressed.tapped ? static_cast<int32_t>(b) : tapped;
        *focused = *focused || pressed.focused;
        x += w + 2.0f;
    }
    if (s->touch)
    {
        // The rest of the card picks it too (after the buttons: they come first under a finger).
        bool held = false;
        if (touch_ui_area(&s->ui, "##card", list->x, sy, list->w, height, &held, TouchNav::taps_only))
        {
            g_picked_card = card;
        }
    }
    retro_ui_pop_id();
    if (tapped >= 0 && finger && !picked)
    {
        g_picked_card = card;   // the first tap picks the card, nothing acts
        tapped = -1;
    }
    if (*focused || g_picked_card == card)
    {
        outline(s, list->x, sy, list->w, height, p->edge);
    }
    return tapped;
}

// The names' column of MAPPING and TURBO: as wide as the widest name (a core's
// own can be long: melonDS DS's TOUCH JOYSTICK...; Andrés, 2026-12-25), while
// the inputs and MAPPING's buttons still fit beside it.
static float names_width(const Screen* s, const List* list, const std::vector<RemapControl>* controls, const Localization* strings)
{
    float widest = ROW_NAME;
    for (size_t i = 0; i < controls->size(); i++)
    {
        float w = text_width(s, short_label(s, (*controls)[i].label.c_str(), ROW_NAME));
        widest = w > widest ? w : widest;
    }
    float buttons = 0.0f;
    if (s->split)   // (else they're on the card's second line)
    {
        const char* labels[4] = {"+", piccolo_text(strings, Str::input_set), piccolo_text(strings, Str::remap_reset_row),
                                 piccolo_text(strings, Str::input_clear)};
        for (uint32_t b = 0; b < 4; b++)
        {
            buttons += small_width(s, labels[b]) + 2.0f;
        }
    }
    float most = std::floor(list->w - 6.0f - 5.0f - ROW_INPUTS - 3.0f - buttons - 4.0f);
    widest = widest < most ? std::ceil(widest) : most;
    return widest > ROW_NAME ? widest : ROW_NAME;
}

// MAPPING: a row per control, its own inputs (not the turbo ones) as chips, + / SET / RESET / CLEAR.
static void mapping_rows(const Screen* s, List* list, CoreConfigWindow* config, const BindCapture* capture,
                         const RemapperWidgetState* state, const std::vector<RemapControl>* controls, bool turbo_button,
                         RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    const Localization* strings = state->strings;
    for (size_t i = 0; i < controls->size(); i++)
    {
        InputAction input_action = (*controls)[i].action;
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
        buttons.enabled[0] = !capture->active && count > 0 && total < INPUT_SOURCES_PER_ACTION;   // (the turbo ones take places too)
        buttons.helps[0] = piccolo_text(strings, Str::remapper_add_help);
        buttons.labels[1] = piccolo_text(strings, Str::input_set);
        buttons.enabled[1] = !capture->active;
        buttons.helps[1] = piccolo_text(strings, turbo_button ? Str::remap_turbo_button_help : Str::remapper_set_help);
        buttons.labels[2] = piccolo_text(strings, Str::remap_reset_row);
        buttons.enabled[2] = !capture->active;
        buttons.helps[2] = piccolo_text(strings, Str::remap_reset_row_help);
        buttons.labels[3] = piccolo_text(strings, Str::input_clear);
        buttons.enabled[3] = !capture->active && count > 0;
        buttons.helps[3] = piccolo_text(strings, Str::remapper_clear_help);
        buttons.count = 4;
        char id[24] = {};
        std::snprintf(id, sizeof(id), "map%u", static_cast<unsigned>(index));
        bool focused = false;
        float chips_w = 0.0f;
        int32_t tapped = row_frame(s, list, id, list->y, (*controls)[i].label.c_str(), waits, &buttons, &focused, &chips_w);
        float cx = list->x + 6.0f + list->name_w + 5.0f;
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
        list->y += card_height(s) + 3.0f;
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
                       const RemapperWidgetState* state, const std::vector<RemapControl>* controls, RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    std::vector<RemapControl> turbo_button;
    RemapControl button = {InputAction::pad_turbo, piccolo_text(strings, Str::input_action_pad_turbo)};
    turbo_button.push_back(button);
    mapping_rows(s, list, config, capture, state, &turbo_button, true, action);   // (its SET's help: the TURBO BUTTON's)
    section(s, list, piccolo_text(strings, Str::remap_turbo_dedicated));
    for (size_t i = 0; i < controls->size(); i++)
    {
        InputAction input_action = (*controls)[i].action;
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
        buttons.helps[0] = piccolo_text(strings, Str::remap_turbo_frequency_help);
        buttons.labels[1] = piccolo_text(strings, Str::input_set);
        buttons.enabled[1] = !capture->active;
        buttons.helps[1] = piccolo_text(strings, Str::remap_turbo_help);
        buttons.labels[2] = piccolo_text(strings, Str::input_clear);
        buttons.enabled[2] = !capture->active && has;
        buttons.helps[2] = piccolo_text(strings, Str::remapper_clear_help);
        buttons.count = 3;
        char id[24] = {};
        std::snprintf(id, sizeof(id), "turbo%u", static_cast<unsigned>(index));
        bool focused = false;
        float chips_w = 0.0f;
        int32_t tapped = row_frame(s, list, id, list->y, (*controls)[i].label.c_str(), waits, &buttons, &focused, &chips_w);
        float cx = list->x + 6.0f + list->name_w + 5.0f;
        if (waits)
        {
            waiting(s, state, capture, cx, list->top + list->y);
        }
        else if (!has)
        {
            text_in(s, cx, list->top + list->y, chips_w, ROW, piccolo_text(strings, Str::remap_turbo_none), p->text);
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
        list->y += card_height(s) + 3.0f;
    }
}

static const InputComboBinding* binding_of(const InputCoreProfile* profile, const char* id)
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

// `name` at the end of a list of buttons ("Y + A").
static void add_button_name(char* list, size_t size, const char* name)
{
    size_t used = std::strlen(list);
    std::snprintf(list + used, size - used, "%s%s", used > 0 ? " + " : "", name);
}

// Buttons as the game names them ("Y + A"; none: PAUSE). With a screen, in
// `w`: D-pad directions without their "D-PAD " when the whole doesn't fit.
static void buttons_named(const Screen* s, uint16_t buttons, const std::vector<RemapControl>* controls,
                          const Localization* strings, float w, char* out, size_t size)
{
    char shortened[BUTTONS_NAME_MAX] = {};   // the D-pad's without "D-PAD "
    const char* pause = piccolo_text(strings, Str::remap_macro_pause);
    out[0] = '\0';
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        if ((buttons & (1u << b)) == 0)
        {
            continue;
        }
        const char* name = pause;
        for (size_t i = 0; i < controls->size(); i++)
        {
            name = static_cast<uint32_t>((*controls)[i].action) == b ? (*controls)[i].label.c_str() : name;
        }
        add_button_name(out, size, name);
        add_button_name(shortened, sizeof(shortened), s != nullptr ? short_label(s, name, 0.0f) : name);
    }
    if (out[0] == '\0')
    {
        std::snprintf(out, size, "%s", pause);
    }
    else if (s != nullptr && text_width(s, out) > w)
    {
        std::snprintf(out, size, "%s", shortened);
    }
}

// What a combo or a macro (the other nullptr) plays.
static void does_text(const InputCombo* combo, const InputMacro* macro, const std::vector<RemapControl>* controls,
                      const Localization* strings, char* out, size_t size)
{
    if (combo != nullptr)
    {
        buttons_named(nullptr, combo->buttons, controls, strings, 0.0f, out, size);
        return;
    }
    std::snprintf(out, size, "%s", core_config_macro_label(macro, strings).c_str());
}

// COMBOS / MACROS: a row per one of the core's, its bound input, SET / CLEAR,
// > opens the creator on it; + NEW.
static void combo_rows(Remapper* remapper, const Screen* s, List* list, CoreConfigWindow* config, const BindCapture* capture,
                       const RemapperWidgetState* state, const std::vector<RemapControl>* controls, bool macros,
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
        const std::string* core = macros ? &macro->core : &combo->core;
        if (*core != input->core_name)
        {
            continue;
        }
        const std::string* id = macros ? &macro->id : &combo->id;
        const InputComboBinding* binding = binding_of(c->remap_active, id->c_str());
        InputSource none[INPUT_SOURCES_PER_ACTION] = {};
        const InputSource* sources = binding != nullptr ? binding->sources : none;
        uint32_t count = input_sources_count(sources);
        bool waits = capture->active && config->capture_combo == *id;
        const std::string* own_name = macros ? &macro->name : &combo->name;
        const char* name = own_name->empty() ? id->c_str() : own_name->c_str();
        char does[BUTTONS_NAME_MAX] = {};
        does_text(combo, macro, controls, strings, does, sizeof(does));
        // Bound as MAPPING binds a button: + (one more input), SET, CLEAR; > opens the creator.
        RowButtons buttons;
        buttons.labels[0] = "+";
        buttons.enabled[0] = !capture->active && count > 0 && count < INPUT_SOURCES_PER_ACTION;
        buttons.helps[0] = piccolo_text(strings, Str::remapper_add_help);
        buttons.labels[1] = piccolo_text(strings, Str::input_set);
        buttons.enabled[1] = !capture->active;
        buttons.helps[1] = piccolo_text(strings, Str::remapper_set_help);
        buttons.labels[2] = piccolo_text(strings, Str::input_clear);
        buttons.enabled[2] = !capture->active && count > 0;
        buttons.helps[2] = piccolo_text(strings, Str::remapper_clear_help);
        buttons.labels[3] = ">";
        buttons.enabled[3] = !capture->active;
        buttons.helps[3] = piccolo_text(strings, Str::remapper_open_help);
        buttons.count = 4;
        bool focused = false;
        float chips_w = 0.0f;
        int32_t tapped = row_frame(s, list, id->c_str(), list->y, name, waits, &buttons, &focused, &chips_w);
        float cx = list->x + 6.0f + list->name_w + 5.0f;
        float does_w = std::floor(chips_w * 0.5f);
        text_in(s, cx, list->top + list->y, does_w - 4.0f, ROW, does, p->text);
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
            config->pad_combo = *id;
            config->pad_row = 0;
        }
        if (tapped == 0)
        {
            action->config.press = CoreConfigPress::combo_set;   // one more
            action->config.combo = *id;
            action->config.row = count;
        }
        else if (tapped == 1)
        {
            action->config.press = CoreConfigPress::combo_set;   // replaces the first
            action->config.combo = *id;
            action->config.row = 0;
        }
        else if (tapped == 2 && count > 0)
        {
            action->config.press = CoreConfigPress::combo_clear;   // the last one
            action->config.combo = *id;
            action->config.row = count - 1;
        }
        else if (tapped == 3)
        {
            if (combo != nullptr)
            {
                core_config_open_combo_editor(config, combo);
                remapper->page = RemapperPage::combo;
            }
            else
            {
                core_config_open_macro_editor(config, macro);
                remapper->page = RemapperPage::macro;
            }
            remapper->creator_list = false;
        }
        list->y += card_height(s) + 3.0f;
    }
    // + NEW: the creator on a new one.
    const char* label = piccolo_text(strings, macros ? Str::remap_macro_new : Str::remap_combo_new);
    Pressed add = area(s, macros ? "##new_macro" : "##new_combo", list->x, list->top + list->y, list->w, ROW, !capture->active);
    if (add.tapped)
    {
        // The creator on a new one (not its list).
        if (macros)
        {
            core_config_open_macro_editor(config, nullptr);
            remapper->page = RemapperPage::macro;
        }
        else
        {
            core_config_open_combo_editor(config, nullptr);
            remapper->page = RemapperPage::combo;
        }
        remapper->creator_list = false;
    }
    bool focused = add.focused;
    if (focused)
    {
        g_help = piccolo_text(strings, macros ? Str::remapper_macro_creator_help : Str::remapper_combo_creator_help);
    }
    face(s, list->x, list->top + list->y, list->w, ROW, focused ? p->button_face : alpha(p->panel_face, 0x80));
    if (focused)
    {
        outline(s, list->x, list->top + list->y, list->w, ROW, p->edge);
    }
    text_in(s, list->x + 6.0f, list->top + list->y, list->w - 12.0f, ROW, label, p->section);
    list->y += ROW + 3.0f;
}

// An action's inputs lit on the controller (`turbo`: its turbo ones, else the others).
static void sources_lit(const InputSource* sources, bool turbo, PadPictureLit* physical)
{
    for (uint32_t k = 0; k < INPUT_SOURCES_PER_ACTION; k++)
    {
        if (sources[k].type != InputSourceType::none && (sources[k].turbo > 0) == turbo)
        {
            pad_picture_lit_add(physical, input_map_control_for_source(sources[k]), sources[k].type == InputSourceType::axis_minus);
        }
    }
}

// The left column's two pads: the controller in the hands over the core's
// (only the first where both don't fit). Returns the y under them.
static float two_pads(const Screen* s, const RemapperWidgetState* state, const PadPictureLit* physical,
                      const PadPictureLit* emulated)
{
    float y = s->top;
    float two = pad_height(PAD) + 8.0f + picture_height(state->picture_kind, state->emulated, PAD);
    if (state->physical_pad)
    {
        pad_set_at(s, PadPictureKind::pad, state->physical, physical, pad_x(), y, PAD);
        y += pad_height(PAD) + 8.0f;
    }
    if (!state->physical_pad || s->bottom - s->top >= two)
    {
        pad_set_at(s, state->picture_kind, state->emulated, emulated, pad_x(), y, PAD);
        y += picture_height(state->picture_kind, state->emulated, PAD) + 8.0f;
    }
    return y;
}

// What EDIT MAPPING's pads light: while a SET waits, the core's button and
// the control being held; else the focused row's (last frame's) every input on
// the controller (TURBO's dedicated rows: their turbo one, MAPPING: the
// others) and its button on the core's pad, a combo's buttons for its row.
static void edit_pads_lit(const CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* c,
                          uint32_t tab, PadPictureKind kind, PadPictureLit* physical, PadPictureLit* emulated)
{
    if (capture->active)
    {
        CoreConfigPadLit shown = core_config_remap_pad_lit(config, capture, c);
        bool minus = false;
        pad_picture_lit_add(emulated, pad_picture_control_on(kind, shown.action, &minus), minus);
        pad_picture_lit_add(physical, shown.physical, shown.minus);
        return;
    }
    const InputSource* sources = nullptr;
    if (!config->pad_combo.empty())
    {
        const InputComboBinding* binding = binding_of(c->remap_active, config->pad_combo.c_str());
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
        pad_picture_lit_add(emulated, pad_picture_control_on(kind, config->pad_action, &minus), minus);
    }
    if (sources != nullptr)
    {
        sources_lit(sources, tab == 1 && config->pad_action != InputAction::pad_turbo && config->pad_combo.empty(), physical);
    }
}

// EDIT MAPPING's sections on a narrow screen (a phone upright; Andrés,
// 2026-12-21): MAPPING, TURBO, COMBOS and MACROS one under the other, the
// one shown lit, in place of the tabs that don't fit across. A tap picks one;
// L / R still walk them. Returns the y under them.
static float edit_sections(Remapper* remapper, const Screen* s, const RemapperWidgetState* state, float x, float w, float y)
{
    const RetroUiPalette* p = &s->ui.palette;
    for (uint32_t t = 0; t < 4; t++)
    {
        bool on = remapper->edit_tab == t;
        char id[16] = {};
        std::snprintf(id, sizeof(id), "##section%u", static_cast<unsigned>(t));
        bool held = false;
        if (touch_ui_area(&s->ui, id, x, y, w, FIELD, &held, TouchNav::taps_only))
        {
            remapper->edit_tab = t;
        }
        if (on)
        {
            lipped(s, x, y, w, FIELD, 2.0f, p->highlight, p->button_dark);
        }
        else
        {
            face(s, x, y, w, FIELD, p->panel_dark);
        }
        text_in(s, x + 6.0f, y, w - 12.0f, FIELD - 1.0f, piccolo_text(state->strings, TAB_LABELS[t]),
                on ? p->text_highlight : p->text);
        y += FIELD + 2.0f;
    }
    return y + 2.0f;
}

static void draw_edit(Remapper* remapper, const RemapperWidgetParts* parts, const Screen* s, const RemapperWidgetState* state,
                      bool appeared, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    const CoreConfigWindowState* c = state->config_state;
    CoreConfigWindow* config = parts->config;
    if (config == nullptr || c == nullptr || !c->remap_valid)
    {
        return;
    }
    std::vector<RemapControl> controls;
    core_config_remap_view_controls(config, c->host, strings, &controls);
    // The controller in the hands (the focused row's input lit) over the
    // core's pad (its button); while a SET waits only the core's.
    float x = SIDE;
    float help_y = s->top;
    if (s->split)
    {
        PadPictureLit physical;
        PadPictureLit emulated;
        edit_pads_lit(config, parts->capture, c, remapper->edit_tab, state->picture_kind, &physical, &emulated);
        float px = pad_x();
        float y = two_pads(s, state, &physical, &emulated);
        // SCOPE, the menu's own (one scope, drawn in both; Andrés, 2026-12-17).
        float box = text_width(s, "W") + 4.0f;
        float row_x = px + 2.0f * (box + 2.0f) + 4.0f;
        float row_w = page_x(s) - 8.0f - row_x;
        const char* scope = piccolo_text(strings, state->game_scope ? Str::remapper_scope_game : Str::remapper_scope_core);
        float label_w = text_width(s, piccolo_text(strings, Str::remapper_scope)) + 6.0f;
        int32_t step = selector_row(s, "edit_scope", piccolo_text(strings, Str::remapper_scope), label_w, row_x, y, row_w, scope,
                                    state->has_game, piccolo_text(strings, Str::remap_scope_help));
        remap_boxes(s, state, row_x - 4.0f, y);
        if (step != 0)
        {
            action->set_scope = true;
            action->scope_game = !state->game_scope;
        }
        y += SELECTOR + 8.0f;
        help_y = y;
        x = page_x(s);
    }
    config->pad_action = InputAction::count;
    config->pad_combo.clear();
    // The panel: tabs LB [MAPPING | TURBO | COMBOS | MACROS] RB, then the rows.
    float w = s->width - SIDE - x;
    float y = s->top;
    float h = s->bottom - s->top;
    // Narrow: the help's space inside the panel, at its bottom (Andrés, 2026-12-21).
    float frame_h = h + s->help_room;
    rect(s, x, y, w, frame_h, alpha(p->panel_dark, 0xF0));
    outline_square(s, x, y, w, frame_h, p->panel_light);
    if (s->help_room > 0.0f)
    {
        rect(s, x + 1.0f, s->bottom, w - 2.0f, 1.0f, p->panel_light);
    }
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
    }
    if (!pointer_device && !s->split)
    {
        iy = edit_sections(remapper, s, state, ix, iw, iy);
    }
    else if (!pointer_device)
    {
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
            if (on)
            {
                lipped(s, bx, iy, tw, FIELD, 2.0f, p->highlight, p->button_dark);
            }
            else
            {
                face(s, bx, iy, tw, FIELD, p->panel_dark);
            }
            const char* name = piccolo_text(strings, TAB_LABELS[t]);
            float nw = text_width(s, name);
            nw = nw < tw - 4.0f ? nw : tw - 4.0f;
            text_in(s, bx + (tw - nw) * 0.5f, iy, tw - 4.0f, FIELD - 1.0f, name, on ? p->text_highlight : p->text);
        }
        iy += FIELD + 4.0f;
    }
    List list;
    char list_id[24] = {};
    std::snprintf(list_id, sizeof(list_id), "##rows%u", static_cast<unsigned>(pointer_device ? 0 : remapper->edit_tab));
    list_begin(s, &list, list_id, ix, iy, iw, y + h - 6.0f - iy);
    if (appeared)
    {
        retro_ui_focus_next();   // the first row's first button
    }
    uint32_t tab = pointer_device ? 0 : remapper->edit_tab;
    if (tab < 2)
    {
        list.name_w = names_width(s, &list, &controls, strings);
    }
    switch (tab)
    {
        case 0:
            mapping_rows(s, &list, config, parts->capture, state, &controls, false, action);
            break;
        case 1:
            turbo_rows(s, &list, config, parts->capture, state, &controls, action);
            break;
        default:
            combo_rows(remapper, s, &list, config, parts->capture, state, &controls, tab == 3, action);
            break;
    }
    list_end(s, &list);
    help_text(s, help_y, g_help, p->text);   // what the focused button or row does (r2a061)
}

// --- The creators --------------------------------------------------------------
//
// Mirrored (r2a062 / r2a063): the core's pad at the left in its place, the
// creator at the right with its actions under it. With saved ones of the
// core, a creator opens on their list (r2a064).

// NAME: its label, then the field (FIELD tall). Returns the next row's y.
static float name_row(const Screen* s, char* buffer, size_t size, const Localization* strings, float x, float y, float w)
{
    float block = static_cast<float>(s->ui.scale);
    const char* name = piccolo_text(strings, Str::remap_combo_name);
    float label = text_width(s, name) + 8.0f;
    label = label > 40.0f ? label : 40.0f;
    text_in(s, x, y, label, FIELD, name, s->ui.palette.text);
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
    outline_square(s, x + label, y, w - label, FIELD, s->ui.palette.panel_light);
    return y + FIELD + 6.0f;
}

// A grid of the core's buttons (by its names), GRID_COLUMNS wide, CELL tall;
// a press turns one on or off; on: the theme's LIT color. Returns the
// focused one's action (count: none) and *y under it.
static InputAction button_grid(const Screen* s, const char* id, const std::vector<RemapControl>* controls, uint16_t* buttons,
                               float x, float* y, float w)
{
    const RetroUiPalette* p = &s->ui.palette;
    InputAction focused = InputAction::count;
    float cell = std::floor((w - 3.0f * static_cast<float>(GRID_COLUMNS - 1)) / static_cast<float>(GRID_COLUMNS));
    uint32_t n = 0;
    retro_ui_push_id(id);
    for (size_t i = 0; i < controls->size(); i++)
    {
        uint32_t b = static_cast<uint32_t>((*controls)[i].action);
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
        if (on)
        {
            lipped(s, cx, cy, cell, CELL, 2.0f, p->lit, alpha(p->panel_dark, 0x80));
        }
        else
        {
            face(s, cx, cy, cell, CELL, p->panel_face);
        }
        if (pressed.focused)
        {
            outline(s, cx, cy, cell, CELL, p->edge);
            focused = (*controls)[i].action;
        }
        const char* name = short_label(s, (*controls)[i].label.c_str(), cell - 4.0f);
        float tw = text_width(s, name);
        tw = tw < cell - 4.0f ? tw : cell - 4.0f;
        text_in(s, cx + (cell - tw) * 0.5f, cy, cell - 4.0f, CELL - 1.0f, name, on ? retro_ui_color_on(p->lit) : p->text);
        n++;
    }
    retro_ui_pop_id();
    *y += static_cast<float>((n + GRID_COLUMNS - 1) / GRID_COLUMNS) * (CELL + 3.0f);
    return focused;
}

// The creators' pad at its place: `buttons` LIT, the focused cell MAPPED while off.
static float creator_pad(const Screen* s, const RemapperWidgetState* state, uint16_t buttons, InputAction focused)
{
    PadPictureLit set;
    buttons_lit(buttons, &set);
    bool minus = false;
    pad_picture_done_add(&set, pad_picture_control(focused, &minus));
    return core_pad(s, state, &set);
}

// A creator's list of the core's saved ones (r2a064): each opens its editor,
// + NEW a new one.
static void saved_list(const Screen* s, CoreConfigWindow* config, const std::vector<RemapControl>* controls,
                       const RemapperWidgetState* state, bool macros, bool appeared)
{
    const RetroUiPalette* p = &s->ui.palette;
    const Localization* strings = state->strings;
    const InputSystem* input = state->config_state->input;
    float help_y = core_pad(s, state, nullptr);
    float x = page_x(s);
    float w = s->width - SIDE - x;
    float y = s->top;
    text(s, x, y + 2.0f, piccolo_text(strings, macros ? Str::remapper_saved_macros : Str::remapper_saved_combos), p->section);
    y += 14.0f;
    List list;
    list_begin(s, &list, macros ? "##saved_macros" : "##saved_combos", x, y, w + 6.0f, s->bottom - y);
    if (appeared)
    {
        retro_ui_focus_next();
    }
    // + NEW first.
    const char* label = piccolo_text(strings, macros ? Str::remap_macro_new : Str::remap_combo_new);
    Pressed add = area(s, "##new", list.x, list.top + list.y, list.w, ROW, true);
    face(s, list.x, list.top + list.y, list.w, ROW, add.focused ? p->button_face : alpha(p->panel_face, 0x80));
    if (add.focused)
    {
        outline(s, list.x, list.top + list.y, list.w, ROW, p->edge);
        g_help = piccolo_text(strings, macros ? Str::remapper_macro_creator_help : Str::remapper_combo_creator_help);
    }
    text_in(s, list.x + 6.0f, list.top + list.y, list.w - 12.0f, ROW, label, p->section);
    if (add.tapped)
    {
        if (macros)
        {
            core_config_open_macro_editor(config, nullptr);
        }
        else
        {
            core_config_open_combo_editor(config, nullptr);
        }
    }
    list.y += ROW + 3.0f;
    size_t total = macros ? input->macros.size() : input->combos.size();
    for (size_t k = 0; k < total; k++)
    {
        const InputCombo* combo = macros ? nullptr : &input->combos[k];
        const InputMacro* macro = macros ? &input->macros[k] : nullptr;
        if ((macros ? macro->core : combo->core) != input->core_name)
        {
            continue;
        }
        const std::string* id = macros ? &macro->id : &combo->id;
        const std::string* own_name = macros ? &macro->name : &combo->name;
        const char* name = own_name->empty() ? id->c_str() : own_name->c_str();
        char does[BUTTONS_NAME_MAX] = {};
        does_text(combo, macro, controls, strings, does, sizeof(does));
        Pressed row = area(s, id->c_str(), list.x, list.top + list.y, list.w, ROW, true);
        face(s, list.x, list.top + list.y, list.w, ROW, row.focused ? p->button_face : p->panel_face);
        if (row.focused)
        {
            outline(s, list.x, list.top + list.y, list.w, ROW, p->edge);
            g_help = piccolo_text(strings, Str::remapper_edit_saved_help);
        }
        text_in(s, list.x + 6.0f, list.top + list.y, ROW_NAME, ROW, name, p->text_highlight);
        text_in(s, list.x + 6.0f + ROW_NAME + 5.0f, list.top + list.y, list.w - ROW_NAME - 30.0f, ROW, does, p->text);
        text_in(s, list.x + list.w - 12.0f, list.top + list.y, 6.0f, ROW, ">", p->text_highlight);
        if (row.tapped)
        {
            if (macros)
            {
                core_config_open_macro_editor(config, macro);
            }
            else
            {
                core_config_open_combo_editor(config, combo);
            }
        }
        list.y += ROW + 3.0f;
    }
    list_end(s, &list);
    help_text(s, help_y, g_help, p->text);
}

// COMBO CREATOR: the pad at the left (the picked buttons LIT), NAME and the
// core's buttons pressed together (a grid) at the right, SAVE (and DELETE,
// editing one) under it.
static void draw_combo_creator(const Screen* s, CoreConfigWindow* config, const std::vector<RemapControl>* controls,
                               const RemapperWidgetState* state, bool appeared, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    float x = page_x(s);
    float w = s->width - SIDE - x;
    float y = s->top;
    y = name_row(s, config->combo_edit_name, sizeof(config->combo_edit_name), strings, x, y, w);
    if (appeared)
    {
        retro_ui_focus_next();   // the grid's first button
    }
    InputAction focused = button_grid(s, "together", controls, &config->combo_edit_buttons, x, &y, w);
    float help_y = creator_pad(s, state, config->combo_edit_buttons, focused);
    y += 6.0f;
    float bw = std::floor((w - 6.0f) * 0.5f);
    if (big_button(s, "##save", x, y, bw, ACTION + 2.0f, piccolo_text(strings, Str::remap_combo_save),
                   config->combo_edit_buttons != 0, true, nullptr).tapped)
    {
        action->config.press = CoreConfigPress::combo_save;
        config->combo_editing = false;
    }
    if (!config->combo_edit_id.empty() &&
        big_button(s, "##delete", x + bw + 6.0f, y, bw, ACTION + 2.0f, piccolo_text(strings, Str::remap_combo_delete), true, false,
                   piccolo_text(strings, Str::remap_combo_delete_help)).tapped)
    {
        action->config.press = CoreConfigPress::combo_delete;
        config->combo_editing = false;
    }
    help_text(s, help_y, g_help != nullptr ? g_help : piccolo_text(strings, Str::remap_combos_help), s->ui.palette.text);
}

// MACRO CREATOR: the pad at the left (the open step's buttons LIT), NAME,
// REPEAT WHILE HELD and the steps at the right (number, buttons as text,
// < frames >, + STEP, + PAUSE, DELETE; a step's row opens its buttons as a
// grid), then ALL STEPS / ALL PAUSES: 1 FRAME, RECORD, SAVE (DELETE, editing
// one). While it records: what it does, STOP.
static void draw_macro_creator(const Screen* s, CoreConfigWindow* config, const MacroRecorder* recorder,
                               const std::vector<RemapControl>* controls, const RemapperWidgetState* state, bool appeared,
                               RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* p = &s->ui.palette;
    float x = page_x(s);
    float w = s->width - SIDE - x;
    float y = s->top;
    if (recorder->state != MacroRecording::off)
    {
        float help_y = creator_pad(s, state, 0, InputAction::count);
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
        text(s, x, y + 10.0f, line, p->lit);
        if (big_button(s, "##stop", x, y + 24.0f, 100.0f, ACTION + 2.0f, piccolo_text(strings, Str::remap_macro_stop), true, true,
                       nullptr).tapped)
        {
            action->config.press = CoreConfigPress::macro_stop;
        }
        help_text(s, help_y, piccolo_text(strings, Str::remap_macro_record_help), p->text);
        return;
    }
    y = name_row(s, config->macro_edit_name, sizeof(config->macro_edit_name), strings, x, y, w);
    // REPEAT WHILE HELD: a switch.
    const char* repeat = piccolo_text(strings, Str::remap_macro_repeat);
    float rw = text_width(s, repeat);
    Pressed toggle = area(s, "##repeat", x, y, rw + 30.0f, 12.0f, true);
    if (toggle.tapped)
    {
        config->macro_edit_repeat = !config->macro_edit_repeat;
    }
    if (toggle.focused)
    {
        g_help = piccolo_text(strings, Str::remap_macro_repeat_help);
    }
    text_in(s, x, y, rw, 12.0f, repeat, toggle.focused ? p->text_highlight : p->text);
    float sx = x + rw + 8.0f;
    face(s, sx, y + 1.0f, 20.0f, 10.0f, config->macro_edit_repeat ? p->highlight : p->panel_dark);
    outline(s, sx, y + 1.0f, 20.0f, 10.0f, toggle.focused ? p->edge : p->panel_light);
    rect(s, sx + (config->macro_edit_repeat ? 12.0f : 2.0f), y + 3.0f, 6.0f, 6.0f, config->macro_edit_repeat ? 0xFFFFFFFFu : p->panel_light);
    y += 16.0f;
    // The steps, over the actions' two rows.
    std::vector<InputMacroStep>* steps = &config->macro_edit_steps;
    const char* add_step = piccolo_text(strings, Str::remap_macro_add_step);
    const char* add_pause = piccolo_text(strings, Str::remap_macro_add_pause);
    const char* remove = piccolo_text(strings, Str::remap_macro_delete_step);
    float actions_h = 2.0f * (ACTION + 4.0f) + 4.0f;
    List list;
    list_begin(s, &list, "##steps", x, y, w + 6.0f, s->bottom - y - actions_h);
    if (appeared)
    {
        retro_ui_focus_next();
    }
    int32_t act_on = -1;
    int32_t act = 0;   // 1 + STEP, 2 + PAUSE, 3 DELETE
    uint16_t shown_buttons = 0;
    InputAction lit = InputAction::count;
    for (size_t i = 0; i < steps->size(); i++)
    {
        InputMacroStep* step = &(*steps)[i];
        float ry = list.top + list.y;
        bool pause = step->buttons == 0;
        bool selected = config->macro_edit_selected == static_cast<int32_t>(i);
        retro_ui_push_index(static_cast<uint32_t>(i));
        // The row itself: its buttons open (a grid under it).
        float right = small_width(s, add_step) + small_width(s, add_pause) + small_width(s, remove) + 3.0f * 2.0f;
        float frames_w = text_width(s, "9999") + 2.0f * small_width(s, PIXEL_FONT_UTF8_ARROW_LEFT) + 6.0f;
        float name_w = list.w - right - frames_w - 6.0f;
        Pressed row = area(s, "##row", list.x, ry, name_w, STEP, true);
        if (row.tapped)
        {
            config->macro_edit_selected = selected ? -1 : static_cast<int32_t>(i);
        }
        if (row.focused)
        {
            g_help = piccolo_text(strings, Str::remapper_step_help);
        }
        face(s, list.x, ry, list.w, STEP, pause ? p->panel_dark : p->panel_face);
        char number[12] = {};
        std::snprintf(number, sizeof(number), "%u", static_cast<unsigned>(i + 1));
        text_in(s, list.x + 5.0f, ry, 12.0f, STEP, number, p->text);
        char named[BUTTONS_NAME_MAX] = {};   // (a pause: PAUSE)
        buttons_named(s, step->buttons, controls, strings, name_w - 21.0f, named, sizeof(named));
        text_in(s, list.x + 19.0f, ry, name_w - 21.0f, STEP, named, pause ? p->text : p->text_highlight);
        // < frames >: the arrows' small buttons.
        float fx = list.x + name_w + 3.0f;
        float aw = 0.0f;
        int32_t frames = step->frames;
        const char* frames_help = piccolo_text(strings, Str::remap_macro_frames_help);
        if (small_button(s, "##less", fx, ry + 2.0f, PIXEL_FONT_UTF8_ARROW_LEFT, true, &aw, frames_help).tapped)
        {
            frames -= 1;
        }
        char count[12] = {};
        std::snprintf(count, sizeof(count), "%d", frames);
        float cw = text_width(s, "9999");
        float tw = text_width(s, count);
        text_in(s, fx + aw + 2.0f + (cw - tw) * 0.5f, ry, cw, STEP, count, p->text);
        if (small_button(s, "##more", fx + aw + cw + 4.0f, ry + 2.0f, PIXEL_FONT_UTF8_ARROW_RIGHT, true, &aw, frames_help).tapped)
        {
            frames += 1;
        }
        macro_steps_set_frames(steps, static_cast<uint32_t>(i), frames, MACRO_FRAMES_MAX);
        float bx = list.x + list.w - right;
        float bw = 0.0f;
        if (small_button(s, "##add_step", bx, ry + 2.0f, add_step, true, &bw, nullptr).tapped)
        {
            act_on = static_cast<int32_t>(i);
            act = 1;
        }
        bx += bw + 2.0f;
        if (small_button(s, "##add_pause", bx, ry + 2.0f, add_pause, true, &bw, nullptr).tapped)
        {
            act_on = static_cast<int32_t>(i);
            act = 2;
        }
        bx += bw + 2.0f;
        if (small_button(s, "##delete", bx, ry + 2.0f, remove, true, &bw, nullptr).tapped)
        {
            act_on = static_cast<int32_t>(i);
            act = 3;
        }
        if (row.focused || selected)
        {
            outline(s, list.x, ry, list.w, STEP, row.focused ? p->edge : p->highlight);
        }
        list.y += STEP + 2.0f;
        if (selected)
        {
            shown_buttons = step->buttons;
            // Its buttons, the core's.
            float gy = list.top + list.y + 1.0f;
            InputAction focused = button_grid(s, "step", controls, &step->buttons, list.x, &gy, list.w);
            lit = focused != InputAction::count ? focused : lit;
            list.y = gy - list.top + 2.0f;
        }
        retro_ui_pop_id();
    }
    if (steps->empty())
    {
        float bw = 0.0f;
        if (small_button(s, "##first_step", list.x, list.top + list.y, add_step, true, &bw, nullptr).tapped)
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
    // The actions under the steps: ALL STEPS / ALL PAUSES: 1 FRAME, then
    // RECORD, SAVE (the main one) and DELETE (editing one).
    float help_y = creator_pad(s, state, shown_buttons, lit);
    float ay = s->bottom - actions_h + 4.0f;
    float half = std::floor((w - 6.0f) * 0.5f);
    if (big_button(s, "##steps_one", x, ay, half, ACTION, piccolo_text(strings, Str::remapper_steps_to_one), !steps->empty(), false,
                   piccolo_text(strings, Str::remapper_steps_to_one_help)).tapped)
    {
        macro_steps_set_lengths(steps, false, 1);
    }
    if (big_button(s, "##pauses_one", x + half + 6.0f, ay, half, ACTION, piccolo_text(strings, Str::remapper_pauses_to_one),
                   !steps->empty(), false, piccolo_text(strings, Str::remapper_pauses_to_one_help)).tapped)
    {
        macro_steps_set_lengths(steps, true, 1);
    }
    ay += ACTION + 4.0f;
    bool editing = !config->macro_edit_id.empty();
    float third = editing ? std::floor((w - 12.0f) / 3.0f) : half;
    if (big_button(s, "##record", x, ay, third, ACTION, piccolo_text(strings, Str::remap_macro_record), true, false,
                   piccolo_text(strings, Str::remap_macro_record_help)).tapped)
    {
        action->config.press = CoreConfigPress::macro_record;
    }
    if (big_button(s, "##save", x + third + 6.0f, ay, third, ACTION, piccolo_text(strings, Str::remap_combo_save), playable, true,
                   nullptr).tapped)
    {
        action->config.press = CoreConfigPress::macro_save;
        config->macro_editing = false;
    }
    if (editing && big_button(s, "##delete", x + 2.0f * (third + 6.0f), ay, third, ACTION, piccolo_text(strings, Str::remap_combo_delete),
                              true, false, piccolo_text(strings, Str::remap_macro_delete_help)).tapped)
    {
        action->config.press = CoreConfigPress::macro_delete;
        config->macro_editing = false;
    }
    help_text(s, help_y, g_help != nullptr ? g_help : piccolo_text(strings, Str::remap_macros_help), p->text);
}

static void draw_creator(Remapper* remapper, const RemapperWidgetParts* parts, const Screen* s,
                         const RemapperWidgetState* state, bool appeared, RemapperWidgetAction* action)
{
    const CoreConfigWindowState* c = state->config_state;
    CoreConfigWindow* config = parts->config;
    if (config == nullptr || c == nullptr || !c->remap_valid)
    {
        return;
    }
    std::vector<RemapControl> controls;
    core_config_remap_view_controls(config, c->host, state->strings, &controls);
    bool macros = remapper->page == RemapperPage::macro;
    bool editing = macros ? config->macro_editing : config->combo_editing;
    if (!editing)
    {
        saved_list(s, config, &controls, state, macros, appeared);   // (only with saved ones: else the editor is open)
    }
    else if (!macros)
    {
        draw_combo_creator(s, config, &controls, state, appeared, action);
    }
    else
    {
        draw_macro_creator(s, config, parts->recorder, &controls, state, appeared, action);
    }
}

// --- PRESETS -------------------------------------------------------------------

// What a preset reads on the controller and moves on the core's pad (not what it only unbinds).
static void preset_lit(const RemapPreset* preset, PadPictureKind kind, PadPictureLit* physical, PadPictureLit* emulated)
{
    for (size_t c = 0; c < preset->changes.size(); c++)
    {
        const InputBindingOverride* change = &preset->changes[c];
        if (input_sources_count(change->sources) > 0)
        {
            bool minus = false;
            sources_lit(change->sources, false, physical);
            pad_picture_lit_add(emulated, pad_picture_control_on(kind, change->action, &minus), minus);
        }
    }
}

// A card per preset (remap_presets.h), the whole card its button: APPLY at its
// right, or on a line of its own on a narrow screen (a phone upright).
static void draw_presets(const Screen* s, const RemapperWidgetState* state, bool appeared, RemapperWidgetAction* action)
{
    const RetroUiPalette* p = &s->ui.palette;
    float x = page_x(s);
    List list;
    list_begin(s, &list, "##presets", x, s->top, s->width - SIDE - x + 6.0f, s->bottom - s->top);
    if (appeared)
    {
        retro_ui_focus_next();
    }
    const RemapPreset* focused = nullptr;
    for (size_t i = 0; i < state->presets.size(); i++)
    {
        const RemapperPresetRow* row = &state->presets[i];
        float y = list.top + list.y;
        const char* mark = piccolo_text(state->strings, row->in_use ? Str::remapper_preset_in_use : Str::remapper_preset_apply);
        float mark_w = small_width(s, mark);
        float text_w = list.w - 12.0f - (s->split ? mark_w + 6.0f : 0.0f);
        float name_h = touch_ui_text_wrapped_height(&s->ui, text_w, row->name, TouchText::normal);
        float text_h = std::ceil(name_h + 3.0f + touch_ui_text_wrapped_height(&s->ui, text_w, row->help, TouchText::normal));
        float height = text_h + 10.0f + (s->split ? 0.0f : SMALL + 4.0f);
        height = height > PRESET ? height : PRESET;
        char id[24] = {};
        std::snprintf(id, sizeof(id), "##preset%u", static_cast<unsigned>(i));
        Pressed card = area(s, id, list.x, y, list.w, height, true);
        face(s, list.x, y, list.w, height, card.focused ? p->button_face : p->panel_face);
        if (card.focused)
        {
            outline(s, list.x, y, list.w, height, p->edge);
            focused = row->preset;
        }
        touch_ui_text_wrapped(&s->ui, list.x + 6.0f, y + 5.0f, text_w, row->name, p->text_highlight, TouchText::normal);
        touch_ui_text_wrapped(&s->ui, list.x + 6.0f, y + 5.0f + name_h + 3.0f, text_w, row->help, p->text, TouchText::normal);
        float mark_x = list.x + list.w - mark_w - 6.0f;
        float mark_y = s->split ? y + std::floor((height - SMALL) * 0.5f) : y + height - SMALL - 5.0f;
        if (!row->in_use)
        {
            lipped(s, mark_x, mark_y, mark_w, SMALL, 1.0f, card.focused ? p->highlight : p->button_idle, p->button_dark);
        }
        text_in(s, mark_x + 4.0f, mark_y, mark_w - 4.0f, SMALL - 1.0f, mark,
                row->in_use ? p->lit : (card.focused ? p->text_highlight : p->button_idle_text));
        if (card.tapped)
        {
            action->preset = row->preset;
        }
        list.y += height + 4.0f;
    }
    list_end(s, &list);
    if (s->split)
    {
        PadPictureLit physical;
        PadPictureLit emulated;
        if (focused != nullptr)
        {
            preset_lit(focused, state->picture_kind, &physical, &emulated);
        }
        captions(s, state, two_pads(s, state, &physical, &emulated));
    }
}

// --- The widget ----------------------------------------------------------------

// The title (r2a051): INPUT REMAPPING (menu, REMAP ALL, EDIT MAPPING); a
// creator's name and the core's device. No port. A page with no SCOPE row of
// its own (a creator, and EDIT MAPPING where there is no room for the pads'
// column, `split`) has the scope being edited at its end (Andrés, 2026-12-17).
static void title_of(const Remapper* remapper, const RemapperWidgetState* state, bool split, char* out, size_t size)
{
    const Localization* strings = state->strings;
    char base[160] = {};
    if (remapper->page == RemapperPage::combo || remapper->page == RemapperPage::macro)
    {
        Str name = remapper->page == RemapperPage::combo ? Str::remapper_combo_creator : Str::remapper_macro_creator;
        std::snprintf(base, sizeof(base), piccolo_text(strings, Str::remapper_heading_creator), piccolo_text(strings, name),
                      state->device);
    }
    else if (remapper->page == RemapperPage::presets)
    {
        std::snprintf(base, sizeof(base), piccolo_text(strings, Str::remapper_heading_creator),
                      piccolo_text(strings, Str::remapper_heading), piccolo_text(strings, Str::remapper_presets));
    }
    else
    {
        // INPUT REMAPPING alone (Andrés, 2026-12-21): the controller is in the page's CONTROLLER row.
        std::snprintf(base, sizeof(base), "%s", piccolo_text(strings, Str::remapper_heading));
    }
    if (remapper->page == RemapperPage::menu || (remapper->page == RemapperPage::edit && split))
    {
        std::snprintf(out, size, "%s", base);   // (SCOPE is on the page)
        return;
    }
    const char* scope = piccolo_text(strings, state->game_scope ? Str::remapper_scope_game : Str::remapper_scope_core);
    std::snprintf(out, size, "%s - %s", base, scope);
}

// The page (and EDIT MAPPING's tab, a creator's list or editor) drawn last
// frame: a page that just appeared puts the keys' focus on its first button.
static RemapperPage g_shown = RemapperPage::closed;
static uint32_t     g_shown_tab = 0;
static bool         g_shown_editing = false;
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
    bool editing = parts->config != nullptr && (parts->config->combo_editing || parts->config->macro_editing);
    bool changed = g_shown != remapper->page || (remapper->page == RemapperPage::edit && g_shown_tab != remapper->edit_tab) ||
                   g_shown_editing != editing;
    g_appear_frames = changed ? 2 : (g_appear_frames > 0 ? g_appear_frames - 1 : 0);
    bool appeared = g_appear_frames > 0;   // (twice: a list's child window takes the focus from its second frame)
    g_shown = remapper->page;
    g_shown_tab = remapper->edit_tab;
    g_shown_editing = editing;
    remapper->select_tab = false;
    retro_ui_push_theme(pixel_font, scale);
    char title[200] = {};
    title_of(remapper, state, has_split(scale), title, sizeof(title));
    Screen s;
    begin_screen(&s, title, pixel_font, scale);
    s.touch = state->touch;
    if (!s.split)
    {
        s.help_room = help_room(&s, state->strings);
        s.bottom -= s.help_room;
    }
    if (g_shown_card_page != remapper->page || g_shown_card_tab != remapper->edit_tab)
    {
        g_picked_card = 0;   // another page or tab: no card picked
    }
    g_shown_card_page = remapper->page;
    g_shown_card_tab = remapper->edit_tab;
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
        case RemapperPage::presets:
            draw_presets(&s, state, appeared, action);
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
    // PRESETS, EDIT MAPPING and the creators: BACK in the title with the mouse or a finger,
    // where the menu has CLOSE (a pad's CANCEL is in the button guide) (Andrés, 2026-12-17).
    bool sub_page = remapper->page == RemapperPage::presets || remapper->page == RemapperPage::edit ||
                    remapper->page == RemapperPage::combo || remapper->page == RemapperPage::macro;
    if (sub_page && state->driver == RemapperDriver::pointer)
    {
        float bw = 0.0f;
        const char* back = piccolo_text(state->strings, Str::remap_wizard_back);
        if (small_button(&s, "##page_back", s.width - SIDE - small_width(&s, back), (TITLE - SMALL) * 0.5f, back, true, &bw,
                         nullptr)
                .tapped)
        {
            action->back = true;
        }
        test_button(&s, state, s.width - SIDE - small_width(&s, back), action);
    }
    touch_ui_end_screen();
    retro_ui_pop_theme();
}
