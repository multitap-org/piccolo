#include "remapper_widget.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "core_config_editors.h"
#include "core_config_remap.h"
#include "pad_picture.h"
#include "pad_pictures.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

constexpr float WINDOW_WIDTH = 480.0f;    // retro pixels, at most (the screen's less a margin)
constexpr float WINDOW_HEIGHT = 270.0f;
constexpr float PAD_UNIT = 1.25f;         // the pad on the desktop (100 x 46 units)
constexpr float PAGE_PAD_UNIT = 1.75f;    // on a page (console, phone): at most
constexpr float PAGE_PAD_SHARE = 0.40f;   // ...its column's share of the width
constexpr float PADS_WIDTH = 132.0f;      // the pad's column on the desktop
constexpr float RIGHT_ROOM = 160.0f;      // the right column needs this much, else no pad column (a phone upright)
constexpr uint32_t YELLOW = 0xFFFFDC50u;  // like the lit pad
constexpr uint32_t ANSWER_ROWS = 12;      // the answers' list shows at most this many (a SNES pad's twelve)

static uint32_t title_color()
{
    return retro_ui_page_mode() ? YELLOW : retro_ui_section_color();
}

// Every page's two columns (mockup v4): the pad's at the left, in the same
// place on every page (console and phone pages too), the page's own at its
// right. Too narrow for both: no pad column.
struct Columns
{
    bool  split = false;
    float x = 0.0f;       // where the left one starts (from the window's left)
    float left = 0.0f;    // its width
    float right_x = 0.0f;
    float right = 0.0f;   // the right one's width
    float unit = 0.0f;    // the pad's (window pixels per unit)
};

static Columns columns(float block)
{
    Columns c;
    c.x = retro_ui_cursor_x();
    float width = retro_ui_width_left();
    float spacing = retro_ui_item_spacing() * 2.0f;
    float unit = PAD_UNIT;
    c.left = PADS_WIDTH * block;
    if (retro_ui_page_mode())
    {
        c.left = std::floor(width * PAGE_PAD_SHARE);
        unit = std::floor(c.left / block / 100.0f * 4.0f) * 0.25f;   // quarters of a block
        unit = unit < PAGE_PAD_UNIT ? unit : PAGE_PAD_UNIT;
    }
    c.unit = unit * block;
    c.split = unit >= 0.75f && width - c.left - spacing >= RIGHT_ROOM * block;
    c.right_x = c.split ? c.x + c.left + spacing : c.x;
    c.right = c.split ? width - c.left - spacing : width;
    return c;
}

// A pad at the cursor, its left edge there.
static void draw_pad(const InputLayout* layout, InputMapControl lit, bool minus, const Columns* c)
{
    if (retro_ui_page_mode())
    {
        pad_picture_draw_on_dark(layout, PadView::front, lit, minus, c->unit, 100.0f * c->unit);   // (centred in its own width)
    }
    else
    {
        pad_picture_draw_view_left(layout, PadView::front, lit, minus, c->unit);
    }
}

static void caption(const char* text, const Columns* c)
{
    retro_ui_label_fit(text, c->left - retro_ui_item_spacing());
}

// The left column (mockup v4's card, no box): the core's pad lit at
// `emulated_lit`, "MAPPING: <controller>" / "TO: <core device>" under it.
// `physical`: EDIT MAPPING's two pads, the controller in the hands on top
// (only a pad mapped onto a pad, and where there's height for both; else
// only the controller).
static void left_column(const RemapperWidgetState* state, const Columns* c, bool physical, InputMapControl physical_lit,
                        bool physical_minus, InputMapControl emulated_lit, bool emulated_minus)
{
    const Localization* strings = state->strings;
    if (!c->split)
    {
        return;
    }
    char text[160] = {};
    retro_ui_begin_group();
    float width = 0.0f;
    float height = 0.0f;
    retro_ui_window_size(&width, &height);
    float pad_height = 46.0f * c->unit + retro_ui_line_step();
    bool both = physical && state->physical_pad && height >= 3.0f * pad_height;
    if (physical && state->physical_pad)
    {
        draw_pad(state->physical, physical_lit, physical_minus, c);
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remapper_mapping_caption), state->controller);
        caption(text, c);
    }
    if (both || !physical || !state->physical_pad)
    {
        if (both)
        {
            retro_ui_spacing();
        }
        draw_pad(state->emulated, emulated_lit, emulated_minus, c);
        if (!both)
        {
            std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remapper_mapping_caption), state->controller);
            caption(text, c);
        }
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remapper_to_caption), state->device);
        caption(text, c);
    }
    retro_ui_end_group();
}

// The right column starts (beside the left one, at the same height).
static void begin_right(const Columns* c)
{
    if (c->split)
    {
        retro_ui_same_line_at(c->right_x);
    }
    retro_ui_begin_group();
}

// --- MENU --------------------------------------------------------------------

static const Str ITEM_LABELS[static_cast<uint32_t>(RemapperItem::count)] = {
    Str::remapper_remap_all, Str::remapper_edit_mapping, Str::remapper_combo_creator, Str::remapper_macro_creator};
static const Str ITEM_HELP[static_cast<uint32_t>(RemapperItem::count)] = {
    Str::remapper_remap_all_help, Str::remapper_edit_mapping_help, Str::remapper_combo_creator_help,
    Str::remapper_macro_creator_help};
static void draw_menu(Remapper* remapper, const RemapperWidgetState* state, float block, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    Columns c = columns(block);
    left_column(state, &c, false, InputMapControl::count, false, InputMapControl::count, false);
    begin_right(&c);
    // SCOPE (CORE or GAME, never GLOBAL; CORE at first), CORE DEVICE under
    // it (QUICK MENU > CONTROLLERS' value), each combo the column's width.
    float label_width = 0.0f;
    float scope_label = retro_ui_text_width(piccolo_text(strings, Str::remapper_scope));
    float device_label = retro_ui_text_width(piccolo_text(strings, Str::quick_menu_device));
    label_width = (scope_label > device_label ? scope_label : device_label) + retro_ui_item_spacing() * 2.0f;
    float combo_x = c.right_x + label_width;
    float combo_width = c.right_x + c.right - combo_x;
    retro_ui_label(piccolo_text(strings, Str::remapper_scope));
    retro_ui_same_line_at(combo_x);
    const char* core = piccolo_text(strings, Str::remapper_scope_core);
    const char* game = piccolo_text(strings, Str::remapper_scope_game);
    retro_ui_next_width(combo_width);
    if (retro_ui_begin_choice("scope", state->game_scope ? game : core))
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
    retro_ui_item_tooltip(piccolo_text(strings, Str::remap_scope_help));
    retro_ui_label(piccolo_text(strings, Str::quick_menu_device));
    retro_ui_same_line_at(combo_x);
    const LibretroPortControllers* devices = state->devices;
    if (devices == nullptr || devices->count < 2)
    {
        retro_ui_label_fit(state->device, combo_width);   // nothing to choose
    }
    else
    {
        retro_ui_next_width(combo_width);
        if (retro_ui_begin_choice("device", state->device))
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
    }
    retro_ui_spacing();
    // The four, stacked, the column's width (no texts: the help bar says what each is).
    for (uint32_t i = 0; i < static_cast<uint32_t>(RemapperItem::count); i++)
    {
        retro_ui_push_index(i);
        retro_ui_next_width(c.right);
        if (retro_ui_button(piccolo_text(strings, ITEM_LABELS[i])))
        {
            action->chosen = static_cast<RemapperItem>(i);
        }
        retro_ui_item_tooltip(piccolo_text(strings, ITEM_HELP[i]));
        if (retro_ui_item_focused() || retro_ui_item_pointed())
        {
            remapper->focused = static_cast<RemapperItem>(i);
        }
        retro_ui_pop_id();
    }
    retro_ui_end_group();
    if (state->driver == RemapperDriver::pointer)
    {
        // With the mouse or a finger, CLOSE (a pad's is in the button guide).
        retro_ui_down_to(retro_ui_bottom_line_y());
        if (retro_ui_button(piccolo_text(strings, Str::remap_wizard_close)))
        {
            action->close = true;
        }
    }
}

// --- WIZARD ------------------------------------------------------------------

// A small dot per step: done, the current one (lit), to do.
static void draw_dots(const RemapWizard* wizard)
{
    uint32_t total = static_cast<uint32_t>(wizard->actions.size());
    if (total == 0)
    {
        return;
    }
    float size = static_cast<float>(static_cast<int>(retro_ui_font_size() * 0.5f));
    float gap = size;
    float width = static_cast<float>(total) * size + static_cast<float>(total - 1) * gap;
    float spacing_below = retro_ui_line_step() - retro_ui_line_height();
    retro_ui_canvas(width, size + spacing_below);
    for (uint32_t s = 0; s < total; s++)
    {
        RemapWizardDot dot = remap_wizard_dot(wizard, s);
        uint32_t color = dot == RemapWizardDot::current ? YELLOW
                         : dot == RemapWizardDot::done  ? retro_ui_palette()->highlight
                                                        : retro_ui_palette()->text_disabled;
        retro_ui_canvas_rect(static_cast<float>(s) * (size + gap), 0.0f, size, size, color);
    }
}

// The answers so far: a row per button of the core's pad, its name and what
// it has, the current one marked and lit. Both columns fit the width left (a
// long value is cut, never past the edge: seen on the X1, 2026-12-04); at
// most ANSWER_ROWS, those around the current one.
static void draw_answers(const RemapWizard* wizard, const RemapperWidgetState* state)
{
    float start = retro_ui_cursor_x();
    float room = retro_ui_width_left();
    float marker = retro_ui_text_width("> ");
    float gap = retro_ui_text_width("  ");
    float label_width = 0.0f;
    float value_width = 0.0f;
    for (uint32_t r = 0; r < state->row_count; r++)
    {
        float width = retro_ui_text_width(state->row_label[r]);
        label_width = width > label_width ? width : label_width;
        width = retro_ui_text_width(state->row_value[r]);
        value_width = width > value_width ? width : value_width;
    }
    // The values keep what they need; the labels give way first, down to half.
    float labels_room = room - marker - gap - value_width;
    labels_room = labels_room < room * 0.5f ? room * 0.5f : labels_room;
    label_width = label_width < labels_room ? label_width : labels_room;
    float column = start + marker + label_width + gap;
    float values_room = start + room - column;
    bool steps = wizard->stage == RemapWizardStage::step;
    uint32_t first = 0;
    if (state->row_count > ANSWER_ROWS)
    {
        uint32_t at = steps ? wizard->at : state->row_count - 1;
        first = at > ANSWER_ROWS / 2 ? at - ANSWER_ROWS / 2 : 0;
        first = first + ANSWER_ROWS > state->row_count ? state->row_count - ANSWER_ROWS : first;
    }
    uint32_t last = first + ANSWER_ROWS < state->row_count ? first + ANSWER_ROWS : state->row_count;
    for (uint32_t r = first; r < last; r++)
    {
        bool current = steps && r == wizard->at;
        bool reached = state->row_value[r][0] != '\0';
        retro_ui_push_index(r);
        retro_ui_text_colored(YELLOW, current ? ">" : " ");
        retro_ui_same_line_at(start + marker);
        // The current one in the section's color, those not reached greyed.
        if (current)
        {
            retro_ui_push_section_text();
        }
        retro_ui_begin_disabled(!current && !reached);
        retro_ui_label_fit(state->row_label[r], label_width);
        retro_ui_same_line_at(column);
        retro_ui_label_fit(reached ? state->row_value[r] : "-", values_room);
        retro_ui_end_disabled();
        if (current)
        {
            retro_ui_pop_section_text();
        }
        retro_ui_pop_id();
    }
}

static void draw_intro(const RemapperWidgetState* state, float block, RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    Columns c = columns(block);
    left_column(state, &c, false, InputMapControl::count, false, InputMapControl::count, false);
    begin_right(&c);
    retro_ui_text_wrapped_colored(title_color(), piccolo_text(strings, Str::remapper_remap_all));
    retro_ui_text_wrapped(piccolo_text(strings, Str::remapper_intro));
    char text[96] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remapper_starting_in), static_cast<unsigned>(state->seconds_left));
    retro_ui_text_wrapped_before_ring(YELLOW, text);
    retro_ui_hold_ring(state->intro_progress, YELLOW);
    retro_ui_end_group();
    if (state->driver == RemapperDriver::pointer)
    {
        // START NOW and BACK for the mouse and a finger (a pad's are in the button guide).
        retro_ui_down_to(retro_ui_bottom_line_y());
        if (retro_ui_button(piccolo_text(strings, Str::remapper_start_now)))
        {
            action->wizard = RemapWizardPress::start;
        }
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::remap_wizard_back)))
        {
            action->wizard = RemapWizardPress::back;
        }
    }
}

// A step: the core's pad lit (in its place), the answers at its right, the
// dots, the prompt with the hold ring, the notice when the remapped pad is
// the menus'. No buttons (touch too): it moves on by itself.
static void draw_step(const Remapper* remapper, const RemapperWidgetState* state, float block)
{
    const Localization* strings = state->strings;
    const RemapWizard* wizard = &remapper->wizard;
    Columns c = columns(block);
    left_column(state, &c, false, InputMapControl::count, false, state->lit, state->minus);
    begin_right(&c);
    draw_answers(wizard, state);
    retro_ui_end_group();
    draw_dots(wizard);
    char text[256] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_press), wizard->labels[wizard->at].c_str());
    retro_ui_text_wrapped_before_ring(title_color(), text);
    retro_ui_hold_ring(state->bind_progress, YELLOW);
    if (state->driver == RemapperDriver::remapped)
    {
        retro_ui_text_wrapped_colored(retro_ui_palette()->highlight, piccolo_text(strings, Str::remapper_same_pad));
    }
}

// --- EDIT MAPPING and the creators -------------------------------------------

static const Str TAB_LABELS[4] = {Str::remap_mapping, Str::remap_turbo, Str::remap_combos, Str::remap_macros};
static const char* const TAB_IDS[4] = {"mapping", "turbo", "combos", "macros"};
static const RemapSection TAB_SECTIONS[4] = {RemapSection::mapping, RemapSection::turbo, RemapSection::combos,
                                             RemapSection::macros};

static void draw_edit(Remapper* remapper, const RemapperWidgetParts* parts, const RemapperWidgetState* state, float block,
                      RemapperWidgetAction* action)
{
    const Localization* strings = state->strings;
    const CoreConfigWindowState* config_state = state->config_state;
    CoreConfigWindow* config = parts->config;
    if (config == nullptr || config_state == nullptr || !config_state->remap_valid)
    {
        return;
    }
    std::vector<RemapControl> controls;
    remap_view_controls(config, config_state->host, strings, &controls);
    // The controller in the hands on top (the focused row's inputs) and the
    // core's pad under it (its button); while a SET waits only the core's,
    // until a button is held.
    Columns c = columns(block);
    RemapPadLit shown = remap_pad_lit(config, parts->capture, config_state);
    bool minus = false;
    InputMapControl emulated = pad_picture_control(shown.action, &minus);
    left_column(state, &c, true, shown.physical, shown.minus, emulated, minus);
    config->pad_action = InputAction::count;
    config->pad_combo.clear();
    begin_right(&c);
    float label_width = 90.0f * block;
    unsigned base = config_state->host->port_devices[config->remap_port] & RETRO_DEVICE_MASK;
    if (base == RETRO_DEVICE_MOUSE || base == RETRO_DEVICE_LIGHTGUN || base == RETRO_DEVICE_POINTER)
    {
        // A mouse, lightgun or pointer: only its own controls.
        retro_ui_begin_scroll_area("remapper_rows", 0.0f, 0.0f);
        draw_remap_section(config, parts->capture, config_state, controls, RemapSection::mapping, label_width, &action->config);
        retro_ui_end_scroll_area();
    }
    else if (retro_ui_begin_tabs("remapper_tabs"))
    {
        int target = retro_ui_tab_switch(static_cast<int>(remapper->edit_tab), 4);
        if (target >= 0)
        {
            remapper->edit_tab = static_cast<uint32_t>(target);
            remapper->select_tab = true;
        }
        for (uint32_t t = 0; t < 4; t++)
        {
            if (retro_ui_begin_tab(TAB_IDS[t], piccolo_text(strings, TAB_LABELS[t]), remapper->select_tab && remapper->edit_tab == t))
            {
                remapper->edit_tab = t;
                retro_ui_begin_scroll_area("remapper_rows", 0.0f, 0.0f);
                draw_remap_section(config, parts->capture, config_state, controls, TAB_SECTIONS[t], label_width, &action->config);
                retro_ui_end_scroll_area();
                retro_ui_end_tab();
            }
        }
        remapper->select_tab = false;
        retro_ui_end_tabs();
    }
    retro_ui_end_group();
    // A combo's or macro's EDIT (COMBOS, MACROS): CONTROLS' editors over it.
    draw_combo_modal(config, config_state, controls, 60.0f * block, &action->config);
    draw_macro_modal(config, parts->recorder, config_state, controls, 60.0f * block, &action->config);
}

static void draw_creator(const Remapper* remapper, const RemapperWidgetParts* parts, const RemapperWidgetState* state, float block,
                         RemapperWidgetAction* action)
{
    const CoreConfigWindowState* config_state = state->config_state;
    CoreConfigWindow* config = parts->config;
    if (config == nullptr || config_state == nullptr || !config_state->remap_valid)
    {
        return;
    }
    std::vector<RemapControl> controls;
    remap_view_controls(config, config_state->host, state->strings, &controls);
    // The core's pad in its place (the same as every page), the creator at its right.
    Columns c = columns(block);
    left_column(state, &c, false, InputMapControl::count, false, InputMapControl::count, false);
    begin_right(&c);
    retro_ui_begin_scroll_area("remapper_creator", 0.0f, 0.0f);
    if (remapper->page == RemapperPage::combo)
    {
        draw_combo_editor(config, config_state, controls, 60.0f * block, &action->config);
    }
    else
    {
        draw_macro_editor(config, parts->recorder, config_state, controls, 60.0f * block, &action->config);
    }
    retro_ui_end_scroll_area();
    retro_ui_end_group();
}

// --- The window ----------------------------------------------------------------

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

void remapper_widget_draw(Remapper* remapper, const RemapperWidgetParts* parts, const RemapperWidgetState* state,
                          RetroUiFont* pixel_font, int32_t scale, RemapperWidgetAction* action)
{
    if (!remapper_open_now(remapper))
    {
        return;
    }
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    retro_ui_push_theme(pixel_font, scale);
    float width = WINDOW_WIDTH * block;
    float height = WINDOW_HEIGHT * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    height = height < screen_height - 24.0f * block ? height : screen_height - 24.0f * block;
    char title[200] = {};
    std::snprintf(title, sizeof(title), piccolo_text(state->strings, Str::remapper_heading),
                  piccolo_text(state->strings, page_title(remapper)), static_cast<unsigned>(remapper->port + 1),
                  state->controller, state->device);
    RetroUiWindow frame = {};
    frame.id = "remapper";
    frame.title = title;
    frame.width = width;
    frame.height = height;
    frame.centered = true;
    frame.closable = false;   // CLOSE (HOLD), Escape, BACK
    frame.scrolls = false;
    frame.modal = true;
    frame.no_help_bar = remapper->page == RemapperPage::wizard;
    if (retro_ui_window_begin(&frame, scale, nullptr))
    {
        switch (remapper->page)
        {
            case RemapperPage::menu:
                draw_menu(remapper, state, block, action);
                break;
            case RemapperPage::wizard:
                if (remapper->wizard.stage == RemapWizardStage::intro)
                {
                    draw_intro(state, block, action);
                }
                else if (remapper->wizard.stage == RemapWizardStage::step)
                {
                    draw_step(remapper, state, block);
                }
                break;
            case RemapperPage::edit:
                draw_edit(remapper, parts, state, block, action);
                break;
            case RemapperPage::combo:
            case RemapperPage::macro:
                draw_creator(remapper, parts, state, block, action);
                break;
            case RemapperPage::closed:
                break;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}
