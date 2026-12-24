#include "overlay_window.h"

#include <cstdio>
#include <cstring>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

constexpr char NO_GLYPH[] = "none";

static const Str KIND_LABELS[PAD_EXTRA_KIND_COUNT] = {Str::overlay_kind_combo,  Str::overlay_kind_macro,
                                                      Str::overlay_kind_turbo,  Str::overlay_kind_hotkey,
                                                      Str::overlay_kind_key,    Str::overlay_kind_mouse};

static const OverlayChoice* find_choice(const OverlayChoices* choices, const PadExtraAction* action)
{
    const std::vector<OverlayChoice>* list = &choices->kinds[static_cast<int32_t>(action->kind)];
    for (size_t i = 0; i < list->size(); i++)
    {
        if ((*list)[i].id == action->id)
        {
            return &(*list)[i];
        }
    }
    return nullptr;
}

PadExtraFace overlay_action_face(const OverlayChoices* choices, const PadExtraAction* action)
{
    const OverlayChoice* choice = find_choice(choices, action);
    PadExtraFace face;
    face.label = !action->label.empty() ? action->label : choice != nullptr ? choice->label : "-";
    face.glyph = !action->glyph.empty() ? action->glyph : choice != nullptr ? choice->glyph : "";
    return face;
}

// A menu's glyph: the user's, else its shape's.
static const char* menu_glyph(const PadExtra* extra)
{
    return !extra->action.glyph.empty() ? extra->action.glyph.c_str()
           : extra->shape == PadExtraShape::ring ? "menu_radial"
           : extra->shape == PadExtraShape::list ? "menu_list" : "";
}

void overlay_faces(const OverlayChoices* choices, const PadExtras* extras, std::vector<PadExtraFaces>* faces)
{
    faces->clear();
    for (size_t i = 0; i < extras->extras.size(); i++)
    {
        const PadExtra* extra = &extras->extras[i];
        PadExtraFaces face;
        face.button = overlay_action_face(choices, &extra->action);
        if (extra->shape != PadExtraShape::button)
        {
            face.button.label = extra->action.label;
            face.button.glyph = menu_glyph(extra);
        }
        for (size_t e = 0; e < extra->entries.size(); e++)
        {
            face.entries.push_back(overlay_action_face(choices, &extra->entries[e]));
        }
        faces->push_back(face);
    }
}

void overlay_window_open(OverlayWindow* window, int32_t extra)
{
    window->open = true;
    window->extra = extra;
    window->entry = 0;
}

// ---------------------------------------------------------------------------
// Drawing

static RetroUiRow begin_row(const Localization* strings, const char* id, Str label, float label_width)
{
    RetroUiRow row;
    row.id = id;
    row.label = piccolo_text(strings, label);
    row.label_width = label_width;
    retro_ui_row_begin(&row);
    return row;
}

static void set_kind(const OverlayChoices* choices, PadExtraAction* action, int32_t kind)
{
    action->kind = static_cast<PadExtraKind>(kind);
    action->id = choices->kinds[kind].empty() ? "" : choices->kinds[kind][0].id;
}

// PLAYS, what it plays of that kind, LABEL and GLYPH. True when something changed.
static bool draw_action(PadExtraAction* action, const OverlayWindowState* state, bool plays, float label_width)
{
    const Localization* strings = state->strings;
    const OverlayChoices* choices = state->choices;
    bool changed = false;
    if (plays)
    {
        int32_t kind = static_cast<int32_t>(action->kind);
        RetroUiRow row = begin_row(strings, "plays", Str::overlay_plays, label_width);
        retro_ui_next_choice_arrows(kind > 0, kind + 1 < PAD_EXTRA_KIND_COUNT);
        int32_t picked = kind;
        if (retro_ui_begin_choice("kind", piccolo_text(strings, KIND_LABELS[kind])))
        {
            for (int32_t k = 0; k < PAD_EXTRA_KIND_COUNT; k++)
            {
                picked = retro_ui_choice_item(static_cast<uint32_t>(k), piccolo_text(strings, KIND_LABELS[k]), k == kind) ? k : picked;
            }
            retro_ui_end_choice();
        }
        picked += retro_ui_choice_step();
        retro_ui_row_end(&row);
        if (picked != kind && picked >= 0 && picked < PAD_EXTRA_KIND_COUNT)
        {
            set_kind(choices, action, picked);
            changed = true;
        }
        const std::vector<OverlayChoice>* list = &choices->kinds[static_cast<int32_t>(action->kind)];
        if (list->empty())
        {
            retro_ui_text_wrapped(piccolo_text(strings, action->kind == PadExtraKind::macro ? Str::overlay_no_macros
                                                                                            : Str::overlay_no_combos));
        }
        else
        {
            size_t at = list->size();
            for (size_t i = 0; i < list->size(); i++)
            {
                at = (*list)[i].id == action->id ? i : at;
            }
            row = begin_row(strings, "which", Str::overlay_which, label_width);
            retro_ui_next_choice_arrows(at > 0 && at < list->size(), at + 1 < list->size());
            size_t chosen = at;
            if (retro_ui_begin_choice("which", at < list->size() ? (*list)[at].label.c_str() : "-"))
            {
                for (size_t i = 0; i < list->size(); i++)
                {
                    chosen = retro_ui_choice_item(static_cast<uint32_t>(i), (*list)[i].label.c_str(), i == at) ? i : chosen;
                }
                retro_ui_end_choice();
            }
            int32_t step = retro_ui_choice_step();
            chosen = step < 0 && at > 0 ? at - 1 : step > 0 ? at + 1 : chosen;
            retro_ui_row_end(&row);
            if (chosen != at && chosen < list->size())
            {
                action->id = (*list)[chosen].id;
                changed = true;
            }
        }
    }
    RetroUiRow row = begin_row(strings, "label", Str::overlay_label, label_width);
    char edited[64] = {};
    const OverlayChoice* own = plays ? find_choice(choices, action) : nullptr;
    if (retro_ui_text_field_max("label", own != nullptr ? own->label.c_str() : "", action->label.c_str(), edited, sizeof(edited), 16))
    {
        action->label = edited;
        changed = true;
    }
    retro_ui_row_end(&row);

    // GLYPH: its own, only the text, or any of them.
    row = begin_row(strings, "glyph", Str::overlay_glyph, label_width);
    const std::vector<PadGlyph>* glyphs = &state->glyphs->glyphs;
    uint32_t count = static_cast<uint32_t>(glyphs->size()) + 2;
    uint32_t now = action->glyph == NO_GLYPH ? 1 : 0;
    for (uint32_t g = 2; g < count; g++)
    {
        now = (*glyphs)[g - 2].id == action->glyph ? g : now;
    }
    const char* names[2] = {piccolo_text(strings, Str::overlay_glyph_own), piccolo_text(strings, Str::overlay_glyph_text)};
    retro_ui_next_choice_arrows(now > 0, now + 1 < count);
    uint32_t chosen = now;
    if (retro_ui_begin_choice("glyph", now < 2 ? names[now] : (*glyphs)[now - 2].id.c_str()))
    {
        for (uint32_t g = 0; g < count; g++)
        {
            chosen = retro_ui_choice_item(g, g < 2 ? names[g] : (*glyphs)[g - 2].id.c_str(), g == now) ? g : chosen;
        }
        retro_ui_end_choice();
    }
    chosen = static_cast<uint32_t>(static_cast<int32_t>(chosen) + retro_ui_choice_step());
    retro_ui_row_end(&row);
    if (chosen != now && chosen < count)
    {
        action->glyph = chosen == 0 ? "" : chosen == 1 ? NO_GLYPH : (*glyphs)[chosen - 2].id;
        changed = true;
    }
    return changed;
}

// A glyph big, in the theme's text color.
static void draw_glyph(const PadGlyph* glyph)
{
    float pixel = static_cast<float>(static_cast<int32_t>(retro_ui_font_size() * 2.0f / static_cast<float>(PAD_GLYPH_SIDE)) + 1);
    float side = pixel * static_cast<float>(PAD_GLYPH_SIDE);
    retro_ui_canvas(side, side);
    for (uint32_t y = 0; glyph != nullptr && y < PAD_GLYPH_SIDE; y++)
    {
        for (uint32_t x = 0; x < PAD_GLYPH_SIDE; x++)
        {
            if ((glyph->rows[y] & (0x80000000u >> x)) != 0)
            {
                retro_ui_canvas_rect(static_cast<float>(x) * pixel, static_cast<float>(y) * pixel, pixel, pixel,
                                     retro_ui_palette()->text);
            }
        }
    }
}

// A menu's SHAPE, its entries and the one being changed.
static void draw_menu(const OverlayWindow* window, const PadExtra* extra, const OverlayWindowState* state, float label_width,
                      OverlayWindowAction* action)
{
    const Localization* strings = state->strings;
    RetroUiRow row = begin_row(strings, "shape", Str::overlay_shape, label_width);
    bool ring = extra->shape == PadExtraShape::ring;
    bool list_too_long = extra->entries.size() > PAD_EXTRA_RING_MAX;   // a ring takes fewer
    retro_ui_next_choice_arrows(!ring && !list_too_long, ring);
    bool want_ring = ring;
    if (retro_ui_begin_choice("shape", piccolo_text(strings, ring ? Str::overlay_ring : Str::overlay_list)))
    {
        want_ring = retro_ui_choice_item(0, piccolo_text(strings, Str::overlay_ring), ring) || want_ring;
        want_ring = !retro_ui_choice_item(1, piccolo_text(strings, Str::overlay_list), !ring) && want_ring;
        retro_ui_end_choice();
    }
    int32_t step = retro_ui_choice_step();
    want_ring = step < 0 ? true : step > 0 ? false : want_ring;
    retro_ui_row_end(&row);
    if (want_ring != ring && !(want_ring && list_too_long))
    {
        action->shape_set = true;
        action->shape = want_ring ? PadExtraShape::ring : PadExtraShape::list;
    }
    retro_ui_separator_text(piccolo_text(strings, Str::overlay_entries));
    for (size_t e = 0; e < extra->entries.size(); e++)
    {
        PadExtraFace face = overlay_action_face(state->choices, &extra->entries[e]);
        if (retro_ui_list_item(static_cast<uint32_t>(e), face.label.c_str(), static_cast<int32_t>(e) == window->entry, nullptr))
        {
            action->entry_picked = static_cast<int32_t>(e);
        }
    }
    size_t count = extra->entries.size();
    size_t at = window->entry >= 0 && static_cast<size_t>(window->entry) < count ? static_cast<size_t>(window->entry) : count;
    RetroUiRowButton buttons[4];
    buttons[0].id = "add";
    buttons[0].label = piccolo_text(strings, Str::overlay_add_entry);
    buttons[0].enabled = count < pad_extra_entries_max(extra->shape);
    buttons[1].id = "up";
    buttons[1].label = piccolo_text(strings, Str::overlay_move_up);
    buttons[1].enabled = at > 0 && at < count;
    buttons[2].id = "down";
    buttons[2].label = piccolo_text(strings, Str::overlay_move_down);
    buttons[2].enabled = at + 1 < count;
    buttons[3].id = "delete";
    buttons[3].label = piccolo_text(strings, Str::overlay_delete);
    buttons[3].enabled = at < count;
    int32_t pressed = retro_ui_equal_buttons(buttons, 4, 0.0f);
    if (pressed >= 0)
    {
        static const OverlayEntryPress PRESSES[4] = {OverlayEntryPress::add, OverlayEntryPress::up, OverlayEntryPress::down,
                                                     OverlayEntryPress::remove};
        action->entry_press = PRESSES[pressed];
        set_kind(state->choices, &action->entry, static_cast<int32_t>(PadExtraKind::hotkey));   // a new one's (add)
        return;   // (the list changes: the picked one's rows from the next frame)
    }
    if (at < count)
    {
        action->entry = extra->entries[at];
        retro_ui_push_id("entry");
        action->entry_set = draw_action(&action->entry, state, true, label_width);
        retro_ui_pop_id();
    }
}

void overlay_window_draw(OverlayWindow* window, const PadExtras* extras, const OverlayWindowState* state,
                         RetroUiFont* pixel_font, int32_t scale, OverlayWindowAction* action)
{
    if (!window->open)
    {
        return;
    }
    if (window->extra < 0 || static_cast<size_t>(window->extra) >= extras->extras.size())
    {
        window->open = false;
        return;
    }
    const Localization* strings = state->strings;
    const PadExtra* extra = &extras->extras[static_cast<size_t>(window->extra)];
    bool menu = pad_extra_is_menu(extra);
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame;
    frame.id = "overlay_button";
    frame.title = piccolo_text(strings, menu ? Str::overlay_menu_title : Str::overlay_button_title);
    frame.width = retro_ui_font_size() * 40.0f;
    frame.centered = true;
    frame.focus_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        const Str labels[] = {Str::overlay_scope, Str::overlay_plays, Str::overlay_which,
                              Str::overlay_label, Str::overlay_glyph, Str::overlay_shape};
        float label_width = 0.0f;
        for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        {
            float wide = retro_ui_text_width(piccolo_text(strings, labels[i])) + retro_ui_font_size();
            label_width = wide > label_width ? wide : label_width;
        }
        if (state->game)
        {
            RetroUiRow row = begin_row(strings, "scope", Str::overlay_scope, label_width);
            bool game = state->game_scope;
            bool want = game;
            retro_ui_next_choice_arrows(game, !game);
            if (retro_ui_begin_choice("scope", piccolo_text(strings, game ? Str::scope_game : Str::scope_core)))
            {
                want = !retro_ui_choice_item(0, piccolo_text(strings, Str::scope_core), !game) && want;
                want = retro_ui_choice_item(1, piccolo_text(strings, Str::scope_game), game) || want;
                retro_ui_end_choice();
            }
            int32_t step = retro_ui_choice_step();
            want = step < 0 ? false : step > 0 ? true : want;
            retro_ui_row_end(&row);
            action->set_scope = want != game;
            action->game_scope = want;
        }
        PadExtraFace face = overlay_action_face(state->choices, &extra->action);
        draw_glyph(pad_glyphs_find(state->glyphs, menu ? menu_glyph(extra) : face.glyph.c_str()));
        action->button = extra->action;
        action->button_set = draw_action(&action->button, state, !menu, label_width);
        if (menu)
        {
            draw_menu(window, extra, state, label_width, action);
        }
        retro_ui_text_wrapped(piccolo_text(strings, Str::overlay_glyph_folder));
        RetroUiRowButton done;
        done.id = "done";
        done.label = piccolo_text(strings, Str::pad_edit_done);
        closed = retro_ui_equal_buttons(&done, 1, 0.0f) == 0 || closed;
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        window->open = false;
        action->close = true;
    }
}

// ---------------------------------------------------------------------------
// Apply

void overlay_window_apply(OverlayWindow* window, PadExtras* extras, const OverlayWindowAction* action)
{
    if (window->extra < 0 || static_cast<size_t>(window->extra) >= extras->extras.size())
    {
        return;
    }
    PadExtra* extra = &extras->extras[static_cast<size_t>(window->extra)];
    std::vector<PadExtraAction>* entries = &extra->entries;
    size_t count = entries->size();
    size_t at = window->entry >= 0 && static_cast<size_t>(window->entry) < count ? static_cast<size_t>(window->entry) : count;
    if (action->button_set)
    {
        extra->action = action->button;
    }
    if (action->shape_set)
    {
        extra->shape = action->shape;
    }
    if (action->entry_set && at < count)
    {
        (*entries)[at] = action->entry;
    }
    switch (action->entry_press)
    {
    case OverlayEntryPress::none:
        break;
    case OverlayEntryPress::add:
        entries->push_back(action->entry);
        window->entry = static_cast<int32_t>(count);
        break;
    case OverlayEntryPress::up:
    case OverlayEntryPress::down:
    {
        bool up = action->entry_press == OverlayEntryPress::up;
        if (up ? at == 0 || at == count : at + 1 >= count)
        {
            break;
        }
        size_t other = up ? at - 1 : at + 1;
        PadExtraAction moved = (*entries)[at];
        (*entries)[at] = (*entries)[other];
        (*entries)[other] = moved;
        window->entry = static_cast<int32_t>(other);
        break;
    }
    case OverlayEntryPress::remove:
        if (at < count)
        {
            entries->erase(entries->begin() + static_cast<long>(at));
            window->entry = at > 0 ? static_cast<int32_t>(at) - 1 : 0;
        }
        break;
    }
    if (action->entry_picked >= 0)
    {
        window->entry = action->entry_picked;
    }
}
