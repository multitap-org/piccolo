#include "overlay_window.h"

#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

constexpr char NO_GLYPH[] = "none";
constexpr float ICON_SIDE = 16.0f;   // retro pixels, a button's own size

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

// A menu's glyph while the user picks none: its shape's.
static const char* shape_glyph(PadExtraShape shape)
{
    return shape == PadExtraShape::ring ? "menu_radial" : shape == PadExtraShape::list ? "menu_list" : "";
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
            face.button.glyph = !extra->action.glyph.empty() ? extra->action.glyph : shape_glyph(extra->shape);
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
    window->elements = false;
}

void overlay_window_open_elements(OverlayWindow* window)
{
    window->open = true;
    window->elements = true;
    window->element = 0;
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

// The picture of the glyph `id`; nullptr: there's none.
static const UiIconPicture* icon_picture(const OverlayWindowState* state, const char* id)
{
    const PadGlyph* glyph = pad_glyphs_find(state->glyphs, id);
    return glyph != nullptr ? &glyph->picture : nullptr;
}

// An icon before a row's control, on its line; an empty box where there is none.
static void draw_icon(const UiIconPicture* picture, int32_t scale)
{
    float block = static_cast<float>(scale);
    float side = ICON_SIDE * block;
    float height = retro_ui_line_height();
    float top = static_cast<float>(static_cast<int32_t>((height - side) * 0.5f));
    retro_ui_canvas(side, height);
    if (picture != nullptr)
    {
        retro_ui_canvas_picture(0.0f, top, side, picture, retro_ui_palette()->text);
    }
    else
    {
        retro_ui_canvas_outline(0.0f, top, side, side, retro_ui_palette()->text_disabled, block);
    }
    retro_ui_same_line();
}

// "fast_forward" as FAST FORWARD.
static void icon_name(const std::string* id, char* out, size_t out_size)
{
    std::snprintf(out, out_size, "%s", id->c_str());
    for (size_t i = 0; out[i] != '\0'; i++)
    {
        out[i] = out[i] == '_' ? ' ' : out[i];
    }
}

// ICON: its own (`own`, "" for none), only the text, or any of them. True when it changed.
static bool draw_icon_row(PadExtraAction* action, const char* own, const OverlayWindowState* state, int32_t scale, float label_width)
{
    const Localization* strings = state->strings;
    const std::vector<PadGlyph>* glyphs = &state->glyphs->glyphs;
    uint32_t count = static_cast<uint32_t>(glyphs->size()) + 2;
    uint32_t now = action->glyph == NO_GLYPH ? 1 : 0;
    for (uint32_t g = 2; g < count; g++)
    {
        now = (*glyphs)[g - 2].id == action->glyph ? g : now;
    }
    RetroUiRow row = begin_row(strings, "icon", Str::overlay_icon, label_width);
    draw_icon(icon_picture(state, action->glyph.empty() ? own : action->glyph.c_str()), scale);
    const char* names[2] = {piccolo_text(strings, Str::overlay_icon_auto), piccolo_text(strings, Str::overlay_icon_text)};
    char name[64] = {};
    if (now >= 2)
    {
        icon_name(&(*glyphs)[now - 2].id, name, sizeof(name));
    }
    retro_ui_next_choice_arrows(now > 0, now + 1 < count);
    uint32_t chosen = now;
    if (retro_ui_begin_choice("icon", now < 2 ? names[now] : name))
    {
        for (uint32_t g = 0; g < count; g++)
        {
            if (g >= 2)
            {
                icon_name(&(*glyphs)[g - 2].id, name, sizeof(name));
            }
            retro_ui_next_choice_picture(g == 0 ? icon_picture(state, own) : g == 1 ? nullptr : &(*glyphs)[g - 2].picture);
            chosen = retro_ui_choice_item(g, g < 2 ? names[g] : name, g == now) ? g : chosen;
        }
        retro_ui_end_choice();
    }
    chosen = static_cast<uint32_t>(static_cast<int32_t>(chosen) + retro_ui_choice_step());
    retro_ui_row_end(&row);
    if (chosen == now || chosen >= count)
    {
        return false;
    }
    action->glyph = chosen == 0 ? "" : chosen == 1 ? NO_GLYPH : (*glyphs)[chosen - 2].id;
    return true;
}

// LABEL, `own` while the user writes none. True when it changed.
static bool draw_label_row(PadExtraAction* action, const char* own, const Localization* strings, float label_width)
{
    RetroUiRow row = begin_row(strings, "label", Str::overlay_label, label_width);
    char edited[64] = {};
    bool changed = retro_ui_text_field_max("label", own, action->label.c_str(), edited, sizeof(edited), 16);
    if (changed)
    {
        action->label = edited;
    }
    retro_ui_row_end(&row);
    return changed;
}

// TYPE and ACTION: the kind of thing it plays, and which. True when something changed.
static bool draw_action_rows(PadExtraAction* action, const OverlayWindowState* state, float label_width)
{
    const Localization* strings = state->strings;
    const OverlayChoices* choices = state->choices;
    int32_t kind = static_cast<int32_t>(action->kind);
    RetroUiRow row = begin_row(strings, "type", Str::overlay_type, label_width);
    retro_ui_next_choice_arrows(kind > 0, kind + 1 < PAD_EXTRA_KIND_COUNT);
    int32_t picked = kind;
    if (retro_ui_begin_choice("type", piccolo_text(strings, KIND_LABELS[kind])))
    {
        for (int32_t k = 0; k < PAD_EXTRA_KIND_COUNT; k++)
        {
            picked = retro_ui_choice_item(static_cast<uint32_t>(k), piccolo_text(strings, KIND_LABELS[k]), k == kind) ? k : picked;
        }
        retro_ui_end_choice();
    }
    picked += retro_ui_choice_step();
    retro_ui_row_end(&row);
    bool changed = picked != kind && picked >= 0 && picked < PAD_EXTRA_KIND_COUNT;
    if (changed)
    {
        set_kind(choices, action, picked);
    }
    const std::vector<OverlayChoice>* list = &choices->kinds[static_cast<int32_t>(action->kind)];
    if (list->empty())
    {
        retro_ui_text_wrapped(piccolo_text(strings, action->kind == PadExtraKind::macro ? Str::overlay_no_macros : Str::overlay_no_combos));
        return changed;
    }
    size_t at = list->size();
    for (size_t i = 0; i < list->size(); i++)
    {
        at = (*list)[i].id == action->id ? i : at;
    }
    row = begin_row(strings, "action", Str::overlay_action, label_width);
    retro_ui_next_choice_arrows(at > 0 && at < list->size(), at + 1 < list->size());
    size_t chosen = at;
    if (retro_ui_begin_choice("action", at < list->size() ? (*list)[at].label.c_str() : "-"))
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
    return changed;
}

// ICON, TYPE, ACTION and LABEL: a button's, or a menu's entry's. True when something changed.
static bool draw_action(PadExtraAction* action, const OverlayWindowState* state, int32_t scale, float label_width)
{
    const OverlayChoice* own = find_choice(state->choices, action);
    bool changed = draw_icon_row(action, own != nullptr ? own->glyph.c_str() : "", state, scale, label_width);
    changed = draw_action_rows(action, state, label_width) || changed;
    own = find_choice(state->choices, action);
    return draw_label_row(action, own != nullptr ? own->label.c_str() : "", state->strings, label_width) || changed;
}

// A menu's TYPE: radial or linear.
static void draw_shape_row(const PadExtra* extra, const Localization* strings, float label_width, OverlayWindowAction* action)
{
    RetroUiRow row = begin_row(strings, "shape", Str::overlay_type, label_width);
    bool ring = extra->shape == PadExtraShape::ring;
    bool list_too_long = extra->entries.size() > PAD_EXTRA_RING_MAX;   // a radial one takes fewer
    retro_ui_next_choice_arrows(!ring && !list_too_long, ring);
    bool want_ring = ring;
    if (retro_ui_begin_choice("shape", piccolo_text(strings, ring ? Str::overlay_radial : Str::overlay_linear)))
    {
        want_ring = retro_ui_choice_item(0, piccolo_text(strings, Str::overlay_radial), ring) || want_ring;
        want_ring = !retro_ui_choice_item(1, piccolo_text(strings, Str::overlay_linear), !ring) && want_ring;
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
}

// ENTRY: which one is being changed, "2. SAVE STATE" (`at`; the count: none).
static void draw_entry_row(const PadExtra* extra, size_t at, const OverlayWindowState* state, int32_t scale, float label_width,
                           OverlayWindowAction* action)
{
    size_t count = extra->entries.size();
    RetroUiRow row = begin_row(state->strings, "entry", Str::overlay_entry, label_width);
    char name[128] = "-";
    const UiIconPicture* icon = nullptr;
    if (at < count)
    {
        PadExtraFace face = overlay_action_face(state->choices, &extra->entries[at]);
        std::snprintf(name, sizeof(name), "%u. %s", static_cast<uint32_t>(at) + 1, face.label.c_str());
        icon = icon_picture(state, face.glyph.c_str());
    }
    draw_icon(icon, scale);
    retro_ui_next_choice_arrows(at > 0 && at < count, at + 1 < count);
    if (retro_ui_begin_choice("entry", name))
    {
        for (size_t e = 0; e < count; e++)
        {
            PadExtraFace face = overlay_action_face(state->choices, &extra->entries[e]);
            std::snprintf(name, sizeof(name), "%u. %s", static_cast<uint32_t>(e) + 1, face.label.c_str());
            retro_ui_next_choice_picture(icon_picture(state, face.glyph.c_str()));
            if (retro_ui_choice_item(static_cast<uint32_t>(e), name, e == at))
            {
                action->entry_picked = static_cast<int32_t>(e);
            }
        }
        retro_ui_end_choice();
    }
    int32_t step = retro_ui_choice_step();
    if (step != 0 && at < count)
    {
        action->entry_picked = static_cast<int32_t>(at) + step;
    }
    retro_ui_row_end(&row);
}

// A menu's entries: which one, what is done to it, and its own rows.
static void draw_entries(const OverlayWindow* window, const PadExtra* extra, const OverlayWindowState* state, int32_t scale,
                         float label_width, OverlayWindowAction* action)
{
    const Localization* strings = state->strings;
    size_t count = extra->entries.size();
    size_t at = window->entry >= 0 && static_cast<size_t>(window->entry) < count ? static_cast<size_t>(window->entry) : count;
    retro_ui_separator_text(piccolo_text(strings, Str::overlay_entries));
    draw_entry_row(extra, at, state, scale, label_width, action);
    RetroUiRowButton buttons[4];
    buttons[0].id = "add";
    buttons[0].label = piccolo_text(strings, Str::overlay_add_entry);
    buttons[0].enabled = count < pad_extra_entries_max(extra->shape);
    buttons[1].id = "up";
    buttons[1].label = piccolo_text(strings, Str::overlay_up);
    buttons[1].enabled = at > 0 && at < count;
    buttons[2].id = "down";
    buttons[2].label = piccolo_text(strings, Str::overlay_down);
    buttons[2].enabled = at + 1 < count;
    buttons[3].id = "delete";
    buttons[3].label = piccolo_text(strings, Str::overlay_delete);
    buttons[3].enabled = at < count;
    int32_t pressed = retro_ui_fitting_buttons(buttons, 4);
    if (pressed >= 0)
    {
        static const OverlayEntryPress PRESSES[4] = {OverlayEntryPress::add, OverlayEntryPress::up, OverlayEntryPress::down,
                                                     OverlayEntryPress::remove};
        action->entry_press = PRESSES[pressed];
        set_kind(state->choices, &action->entry, static_cast<int32_t>(PadExtraKind::hotkey));   // a new one's (add)
        return;   // (the entries change: the picked one's rows from the next frame)
    }
    if (at < count)
    {
        action->entry = extra->entries[at];
        retro_ui_push_id("entry_rows");
        action->entry_set = draw_action(&action->entry, state, scale, label_width);
        retro_ui_pop_id();
    }
}

// The labels' column: as wide as the widest of them.
static float labels_width(const Localization* strings)
{
    const Str labels[] = {Str::overlay_icon,  Str::overlay_type,  Str::overlay_action,
                          Str::overlay_label, Str::overlay_entry, Str::overlay_element};
    float width = 0.0f;
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
    {
        float wide = retro_ui_text_width(piccolo_text(strings, labels[i])) + retro_ui_font_size();
        width = wide > width ? wide : width;
    }
    return width;
}

// A button's or a menu's rows; true when DONE was pressed.
static bool draw_extra(const OverlayWindow* window, const PadExtra* extra, const OverlayWindowState* state, int32_t scale,
                       OverlayWindowAction* action)
{
    const Localization* strings = state->strings;
    float label_width = labels_width(strings);
    action->button = extra->action;
    if (pad_extra_is_menu(extra))
    {
        action->button_set = draw_icon_row(&action->button, shape_glyph(extra->shape), state, scale, label_width);
        action->button_set = draw_label_row(&action->button, "", strings, label_width) || action->button_set;
        draw_shape_row(extra, strings, label_width, action);
        draw_entries(window, extra, state, scale, label_width, action);
    }
    else
    {
        action->button_set = draw_action(&action->button, state, scale, label_width);
    }
    retro_ui_text_wrapped(piccolo_text(strings, Str::overlay_icon_folder));
    size_t at = pad_extras_keep_index(state->elements, extra);
    bool saved = at < state->elements->extras.size() && pad_extra_same(&state->elements->extras[at], extra);
    // One under the other, the whole width each (Andrés, 2026-12-26).
    RetroUiRowButton save;
    save.id = "save_element";
    save.label = piccolo_text(strings, saved ? Str::overlay_element_saved : Str::overlay_save_element);
    save.enabled = !saved && at < PAD_EXTRAS_MAX;
    save.help = piccolo_text(strings, Str::overlay_save_element_help);
    action->save_element = retro_ui_equal_buttons(&save, 1, 0.0f) == 0;
    RetroUiRowButton done;
    done.id = "done";
    done.label = piccolo_text(strings, Str::pad_edit_done);
    return retro_ui_equal_buttons(&done, 1, 0.0f) == 0;
}

// A global element's name and icon in the list: a menu without a label has its entries' names.
static PadExtraFace element_face(const OverlayChoices* choices, const PadExtra* element)
{
    PadExtraFace face = overlay_action_face(choices, &element->action);
    if (!pad_extra_is_menu(element))
    {
        return face;
    }
    face.label = element->action.label;
    face.glyph = !element->action.glyph.empty() ? element->action.glyph : shape_glyph(element->shape);
    for (size_t e = 0; element->action.label.empty() && e < element->entries.size(); e++)
    {
        face.label += (e > 0 ? ", " : "") + overlay_action_face(choices, &element->entries[e]).label;
    }
    return face;
}

// GLOBAL ELEMENTS; true when DONE was pressed.
static bool draw_elements(const OverlayWindow* window, const PadExtras* extras, const OverlayWindowState* state, int32_t scale,
                          OverlayWindowAction* action)
{
    const Localization* strings = state->strings;
    const std::vector<PadExtra>* elements = &state->elements->extras;
    size_t count = elements->size();
    size_t at = static_cast<size_t>(window->element);
    if (at < count)
    {
        RetroUiRow row = begin_row(strings, "element", Str::overlay_element, labels_width(strings));
        PadExtraFace face = element_face(state->choices, &(*elements)[at]);
        draw_icon(icon_picture(state, face.glyph.c_str()), scale);
        retro_ui_next_choice_arrows(at > 0, at + 1 < count);
        if (retro_ui_begin_choice("element", face.label.c_str()))
        {
            for (size_t i = 0; i < count; i++)
            {
                face = element_face(state->choices, &(*elements)[i]);
                retro_ui_next_choice_picture(icon_picture(state, face.glyph.c_str()));
                if (retro_ui_choice_item(static_cast<uint32_t>(i), face.label.c_str(), i == at))
                {
                    action->element_picked = static_cast<int32_t>(i);
                }
            }
            retro_ui_end_choice();
        }
        int32_t step = retro_ui_choice_step();
        action->element_picked = step != 0 ? window->element + step : action->element_picked;
        retro_ui_row_end(&row);
    }
    else
    {
        retro_ui_text_wrapped(piccolo_text(strings, Str::overlay_elements_none));
    }
    RetroUiRowButton buttons[3];
    buttons[0].id = "add";
    buttons[0].label = piccolo_text(strings, Str::pad_edit_add);
    buttons[0].enabled = at < count && extras->extras.size() < PAD_EXTRAS_MAX;
    buttons[1].id = "delete";
    buttons[1].label = piccolo_text(strings, Str::overlay_delete);
    buttons[1].enabled = at < count;
    buttons[2].id = "done";
    buttons[2].label = piccolo_text(strings, Str::pad_edit_done);
    int32_t pressed = retro_ui_fitting_buttons(buttons, 3);
    action->element_press = pressed == 0   ? OverlayElementPress::add
                            : pressed == 1 ? OverlayElementPress::remove
                                           : OverlayElementPress::none;
    return pressed == 2;
}

void overlay_window_draw(OverlayWindow* window, const PadExtras* extras, const OverlayWindowState* state,
                         RetroUiFont* pixel_font, int32_t scale, OverlayWindowAction* action)
{
    if (!window->open)
    {
        return;
    }
    if (!window->elements && (window->extra < 0 || static_cast<size_t>(window->extra) >= extras->extras.size()))
    {
        window->open = false;
        return;
    }
    const PadExtra* extra = window->elements ? nullptr : &extras->extras[static_cast<size_t>(window->extra)];
    Str title = extra == nullptr             ? Str::overlay_elements_title
                : pad_extra_is_menu(extra) ? Str::overlay_menu_title
                                           : Str::overlay_button_title;
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame;
    frame.id = "overlay_button";
    frame.title = piccolo_text(state->strings, title);
    frame.width = retro_ui_font_size() * 40.0f;
    frame.centered = true;
    frame.focus_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        bool done = extra != nullptr ? draw_extra(window, extra, state, scale, action) : draw_elements(window, extras, state, scale, action);
        closed = done || closed;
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
    if (window->elements)
    {
        window->element = action->element_picked >= 0 ? action->element_picked : window->element;
        return;
    }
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
