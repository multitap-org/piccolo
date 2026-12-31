#include "cores_window.h"

#include <cstdio>
#include <string>

#include "bytes_text.h"
#include "libretro_host.h"   // libretro_core_short_name
#include "net_caps_ui.h"     // NET_LIGHT_GOOD
#include "pad_picture.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_ARROW_RIGHT
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "ui_toolkit.h"

// ---------------------------------------------------------------------------
// State

CoresShow cores_window_show(const Settings* settings)
{
    CoresShow show = {};
    show.non_free = settings_get_bool(settings, PICCOLO_CORES_SHOW_NON_FREE);
    show.legacy = settings_get_bool(settings, PICCOLO_CORES_SHOW_LEGACY);
    show.experimental = settings_get_bool(settings, PICCOLO_CORES_SHOW_EXPERIMENTAL);
    return show;
}

void cores_window_update(CoresWindow* window, const CoreUpdater* updater)
{
    bool refreshing = updater->state == CoreUpdaterState::refreshing;
    if (window->was_refreshing && !refreshing && !updater->message_is_error)
    {
        window->focus_first = true;
    }
    window->was_refreshing = refreshing;
}

void cores_window_state(CoresWindowState* state, CoreUpdater* updater, const CoreCatalog* catalog,
                        const PadPictureTable* pictures, const InputLayouts* layouts, const Settings* settings,
                        const Localization* strings)
{
    state->strings = strings;
    state->updater = updater;
    state->catalog = catalog;
    state->pictures = pictures;
    state->layouts = layouts;
    state->available = core_updater_available();
    state->show = cores_window_show(settings);
    core_updater_progress(updater, &state->received, &state->total);
    state->unusable_count = core_update_all_unusable(catalog, state->unusable, CORE_CATALOG_MAX);
}

// ---------------------------------------------------------------------------
// Drawing

constexpr float PICTURE_WIDTH = 50.0f;   // retro pixels: the drawing is 100 units, so half a pixel each
constexpr float CARD_GAP      = 6.0f;    // between the picture, the text and the buttons
constexpr float TAG_PAD       = 2.0f;
// What a card holds is at least as tall as a Game Boy, the tallest drawing, so
// they are all as tall ("hacemos las tarjetas mas altas nada mas", Andrés, 2026-12-27).
constexpr float CARD_HEIGHT   = 42.0f;

// What the card says over its buttons; "" for a core that isn't installed (INSTALL says it).
static const char* status_text(const Localization* strings, CoreStatus status)
{
    switch (status)
    {
        case CoreStatus::not_installed:     return "";
        case CoreStatus::installed:         return piccolo_text(strings, Str::cores_status_installed);
        case CoreStatus::update:            return piccolo_text(strings, Str::cores_status_update);
        case CoreStatus::installed_by_hand: return piccolo_text(strings, Str::cores_status_by_hand);
    }
    return "";
}

// Green, the theme's accent, or plain where that can't be read on the card.
static uint32_t status_color(CoreStatus status)
{
    uint32_t card = retro_ui_palette()->panel_face;
    uint32_t color = status == CoreStatus::installed ? NET_LIGHT_GOOD : retro_ui_section_color();
    bool plain = status == CoreStatus::installed_by_hand || !retro_ui_color_reads_on(color, card);
    return plain ? retro_ui_text_on(card) : color;
}

// "Game Boy|Game Boy Color" with ", " between: "Game Boy, Game Boy Color".
static std::string joined(const char* list, const char* between)
{
    std::string text;
    for (size_t i = 0; list[i] != '\0'; i++)
    {
        if (list[i] == '|')
        {
            text += between;
        }
        else
        {
            text += list[i];
        }
    }
    return text;
}

static void press(CoresWindowAction* action, bool pressed, CoresWindowPress what)
{
    if (pressed)
    {
        action->press = what;
    }
}

// CAN'T BE USED: each file greyed, under its name, the reason wrapped: ours
// for each code (core_unusable_text), else the catalog's words (they can be
// long), else NOT A USABLE CORE.
static void draw_unusable(const CoresWindowState* state)
{
    if (state->unusable_count == 0)
    {
        return;
    }
    const Localization* strings = state->strings;
    retro_ui_separator_text(piccolo_text(strings, Str::cores_unusable_title));
    for (int32_t i = 0; i < state->unusable_count; i++)
    {
        const CoreUnusable* core = &state->unusable[i];
        Str text = Str::core_error_unknown;
        const char* reason = core->reason;
        if (core_unusable_text(core->code, &text) || reason[0] == '\0')
        {
            reason = piccolo_text(strings, text);
        }
        char line[600];
        std::snprintf(line, sizeof(line), "%s: %s", core->file_name, reason);
        retro_ui_dim_text_wrapped_at(line, 0.0f);
    }
}

// A small label on its own face, on the line of the name; `help` with the mouse on it.
static void draw_tag(const char* text, uint32_t face, const char* help, float block)
{
    float width = retro_ui_text_width(text) + 2.0f * TAG_PAD * block;
    float height = retro_ui_font_size();
    retro_ui_canvas(width, height);
    retro_ui_canvas_rect(0.0f, 0.0f, width, height, face);
    retro_ui_canvas_text(TAG_PAD * block, 0.0f, text, retro_ui_color_on(face));
    retro_ui_item_tooltip(help);
}

// The name and its tags: beside it, or on lines of their own on an upright phone.
static void draw_name(const Localization* strings, const CoreIndexEntry* entry, float wrap_x, float block)
{
    bool upright = retro_ui_page_upright();
    retro_ui_text_wrapped_at(entry->name.c_str(), wrap_x);
    uint32_t face = retro_ui_palette()->text_disabled;
    if (entry->type != CoreType::main)
    {
        bool older = entry->type == CoreType::legacy;
        if (!upright)
        {
            retro_ui_same_line();
        }
        draw_tag(piccolo_text(strings, older ? Str::cores_tag_older : Str::cores_tag_experimental), face,
                 piccolo_text(strings, older ? Str::cores_legacy_note : Str::cores_experimental_note), block);
    }
    if (!entry->free)
    {
        if (!upright)
        {
            retro_ui_same_line();
        }
        draw_tag(piccolo_text(strings, Str::cores_non_free), retro_ui_section_color(),
                 piccolo_text(strings, Str::cores_non_free_note), block);
    }
}

// What a card says under the name.
struct CardFacts
{
    std::string systems;
    std::string details;   // version (both, for an update), license and size
    std::string opens;     // the files an installed core opens ("" not installed, or it says none)
};

static CardFacts card_facts(const CoresWindowState* state, const CoreIndexEntry* entry, CoreStatus status)
{
    CardFacts facts;
    facts.systems = joined(entry->systems.c_str(), ", ");
    if (status == CoreStatus::update)
    {
        facts.details = core_updater_installed_version(state->updater, entry->file.c_str()) + " " + PIXEL_FONT_UTF8_ARROW_RIGHT + " ";
    }
    char size[32];
    bytes_text(static_cast<uint64_t>(entry->size), size, sizeof(size));
    facts.details += entry->version + "   " + entry->license + "   " + size;
    for (int32_t i = 0; status != CoreStatus::not_installed && i < state->catalog->count; i++)
    {
        const CoreCatalogEntry* core = &state->catalog->entries[i];
        if (entry->file == core->file_name && core->info.usable && core->info.extensions[0] != '\0')
        {
            facts.opens = std::string(piccolo_text(state->strings, Str::cores_opens)) + " " + joined(core->info.extensions, " ");
            size_t length = facts.opens.size();
            if (length > 2 && facts.opens.compare(length - 2, 2, " /") == 0)
            {
                facts.opens.resize(length - 2);   // the MS-DOS cores' last one: a folder
            }
            break;
        }
    }
    return facts;
}

static void draw_facts(const CardFacts* facts, float wrap_x)
{
    retro_ui_text_wrapped_at(facts->systems.c_str(), wrap_x);
    retro_ui_dim_text_wrapped_at(facts->details.c_str(), wrap_x);
    if (!facts->opens.empty())
    {
        retro_ui_dim_text_wrapped_at(facts->opens.c_str(), wrap_x);
    }
}

// Which controller its console has.
static PadPictureChoice core_picture(const CoresWindowState* state, const CoreIndexEntry* entry)
{
    char core[256] = {};
    libretro_core_short_name(entry->file.c_str(), core, sizeof(core));
    return pad_picture_of_core(state->pictures, state->layouts, core);
}

// It, as the remapper draws it.
static void draw_picture(const PadPictureChoice* picture, float block)
{
    float unit = PICTURE_WIDTH * block / 100.0f;
    if (picture->kind == PadPictureKind::ds)
    {
        pad_picture_draw_ds_on_card(unit);
    }
    else
    {
        pad_picture_draw_on_card(picture->layout, unit);
    }
}

static float picture_height(const PadPictureChoice* picture, float block)
{
    float units = picture->kind == PadPictureKind::ds ? PAD_PICTURE_DS_HEIGHT : pad_picture_height(picture->layout);
    return units * PICTURE_WIDTH * block / 100.0f;
}

// The download's progress where the card's buttons are.
static void draw_progress(const CoresWindowState* state, float width, float height)
{
    int percent = state->total > 0 ? static_cast<int>(state->received * 100 / state->total) : 0;
    const RetroUiPalette* palette = retro_ui_palette();
    float done = width * static_cast<float>(percent) / 100.0f;
    char text[16];
    std::snprintf(text, sizeof(text), "%d%%", percent);
    retro_ui_canvas(width, height);
    retro_ui_canvas_rect(0.0f, 0.0f, width, height, palette->field_face);
    retro_ui_canvas_rect(0.0f, 0.0f, done, height, palette->highlight);
    float text_width = retro_ui_text_width(text);
    // On the part done once the bar reaches the middle, where the text is.
    uint32_t under = percent > 50 ? palette->highlight : palette->field_face;
    retro_ui_canvas_text((width - text_width) * 0.5f, (height - retro_ui_font_size()) * 0.5f, text, retro_ui_text_on(under));
}

// What a card's button explains: the file it would replace, or why the core is set apart ("" nothing).
static const char* install_help(const Localization* strings, const CoreIndexEntry* entry, CoreStatus status)
{
    if (status == CoreStatus::installed_by_hand)
    {
        return piccolo_text(strings, Str::cores_by_hand_note);
    }
    if (!entry->free)
    {
        return piccolo_text(strings, Str::cores_non_free_note);
    }
    switch (entry->type)
    {
        case CoreType::main:         break;
        case CoreType::legacy:       return piccolo_text(strings, Str::cores_legacy_note);
        case CoreType::experimental: return piccolo_text(strings, Str::cores_experimental_note);
    }
    return "";
}

static Str install_label(CoreStatus status)
{
    switch (status)
    {
        case CoreStatus::update:            return Str::cores_update;
        case CoreStatus::installed_by_hand: return Str::cores_replace;
        case CoreStatus::not_installed:
        case CoreStatus::installed:         break;
    }
    return Str::cores_install;
}

// A page's are as tall as a finger needs.
static float button_height()
{
    return retro_ui_page_mode() ? retro_ui_item_height() : retro_ui_line_height();
}

// The card's buttons, one under the other in `width` or, on an upright phone,
// side by side across it. True while the keys' focus is on one of them.
static bool draw_buttons(const CoresWindowState* state, int32_t index, CoreStatus status, float width,
                         CoresWindowAction* action)
{
    const CoreUpdater* updater = state->updater;
    const Localization* strings = state->strings;
    const CoreIndexEntry* entry = &updater->index.entries[static_cast<size_t>(index)];
    float height = button_height();
    if (updater->state == CoreUpdaterState::installing && updater->task_entry.file == entry->file)
    {
        draw_progress(state, width, height);
        return false;
    }
    bool install = status != CoreStatus::installed;
    bool remove = status != CoreStatus::not_installed;
    bool side_by_side = retro_ui_page_upright();
    if (side_by_side && install && remove)
    {
        width = (width - retro_ui_item_spacing()) * 0.5f;
    }
    CoresWindowPress pressed = CoresWindowPress::none;
    bool focused = false;
    retro_ui_begin_disabled(updater->state != CoreUpdaterState::idle);
    if (install)
    {
        if (retro_ui_button_sized(piccolo_text(strings, install_label(status)), width, height))
        {
            pressed = CoresWindowPress::install;
        }
        focused = retro_ui_item_focused();
        const char* help = install_help(strings, entry, status);
        if (help[0] != '\0')
        {
            retro_ui_item_tooltip(help);
        }
        if (remove && side_by_side)
        {
            retro_ui_same_line();
        }
    }
    if (remove)
    {
        if (retro_ui_button_sized(piccolo_text(strings, Str::cores_remove), width, height))
        {
            pressed = CoresWindowPress::remove;
        }
        focused = focused || retro_ui_item_focused();
    }
    retro_ui_end_disabled();
    if (pressed != CoresWindowPress::none)
    {
        action->press = pressed;
        action->entry = index;
    }
    return focused;
}

// The width every card's buttons take: the widest label they or the status can have.
static float buttons_width(const Localization* strings)
{
    static const Str LABELS[] = {Str::cores_install, Str::cores_update, Str::cores_replace, Str::cores_remove,
                                 Str::cores_status_installed, Str::cores_status_by_hand};
    float widest = 0.0f;
    for (size_t i = 0; i < sizeof(LABELS) / sizeof(LABELS[0]); i++)
    {
        float width = retro_ui_button_width(piccolo_text(strings, LABELS[i]));
        widest = width > widest ? width : widest;
    }
    return widest;
}

// Between an item and the one under it.
static float space_under()
{
    return retro_ui_line_step() - retro_ui_line_height();
}

// The next item, `inside` tall, goes in the middle of a line `outside` tall.
static void middle_of(float outside, float inside)
{
    float room = (outside - inside) * 0.5f - space_under();   // the space is an item too
    if (room > 0.0f)
    {
        retro_ui_space(0.0f, room);
    }
}

// The name, the facts and the spaces between them, `width` wide.
static float text_height(const CoreIndexEntry* entry, const CardFacts* facts, float width)
{
    float height = retro_ui_text_height(entry->name.c_str(), width) + space_under() +
                   retro_ui_text_height(facts->systems.c_str(), width) + space_under() +
                   retro_ui_text_height(facts->details.c_str(), width);
    if (!facts->opens.empty())
    {
        height += space_under() + retro_ui_text_height(facts->opens.c_str(), width);
    }
    return height;
}

// Three columns, each in the middle of the card's height: the controller, the
// text, the buttons.
static bool draw_card_wide(const CoresWindowState* state, int32_t index, float block, CoresWindowAction* action)
{
    const CoreIndexEntry* entry = &state->updater->index.entries[static_cast<size_t>(index)];
    CoreStatus status = core_updater_status(state->updater, index);
    CardFacts facts = card_facts(state, entry, status);
    float left = retro_ui_cursor_x();
    float right = left + retro_ui_width_left();
    float gap = CARD_GAP * block;
    float buttons = buttons_width(state->strings);
    float text_x = left + PICTURE_WIDTH * block + gap;
    float text_right = right - buttons - gap;
    float text_tall = text_height(entry, &facts, text_right - text_x);
    float height = text_tall > CARD_HEIGHT * block ? text_tall : CARD_HEIGHT * block;

    PadPictureChoice picture = core_picture(state, entry);
    retro_ui_begin_group();
    middle_of(height, picture_height(&picture, block));
    draw_picture(&picture, block);
    retro_ui_end_group();

    retro_ui_same_line_at(text_x);
    retro_ui_begin_group();
    middle_of(height, text_tall);
    draw_name(state->strings, entry, text_right, block);
    draw_facts(&facts, text_right);
    retro_ui_end_group();

    retro_ui_same_line_at(right - buttons);
    retro_ui_begin_group();
    const char* text = status_text(state->strings, status);
    bool one_button = status == CoreStatus::not_installed || status == CoreStatus::installed;
    float buttons_height = one_button ? button_height() : 2.0f * button_height() + space_under();
    middle_of(height, buttons_height + (text[0] != '\0' ? retro_ui_text_line_step() : 0.0f));
    if (text[0] != '\0')
    {
        retro_ui_set_cursor_x(right - (buttons + retro_ui_text_width(text)) * 0.5f);
        retro_ui_text_colored(status_color(status), text);
    }
    bool focused = draw_buttons(state, index, status, buttons, action);
    retro_ui_end_group();
    // As tall as the others, whatever it holds.
    retro_ui_same_line_at(left);
    retro_ui_space(0.0f, height);
    return focused;
}

static bool draw_card_upright(const CoresWindowState* state, int32_t index, float block, CoresWindowAction* action)
{
    const CoreIndexEntry* entry = &state->updater->index.entries[static_cast<size_t>(index)];
    CoreStatus status = core_updater_status(state->updater, index);
    float left = retro_ui_cursor_x();
    float width = retro_ui_width_left();
    PadPictureChoice picture = core_picture(state, entry);
    draw_picture(&picture, block);
    retro_ui_same_line_at(left + (PICTURE_WIDTH + CARD_GAP) * block);
    retro_ui_begin_group();
    draw_name(state->strings, entry, left + width, block);
    const char* text = status_text(state->strings, status);
    if (text[0] != '\0')
    {
        retro_ui_text_colored(status_color(status), text);
    }
    retro_ui_end_group();
    CardFacts facts = card_facts(state, entry, status);
    draw_facts(&facts, left + width);
    return draw_buttons(state, index, status, width, action);
}

// Whether a listed core has the system picked.
static bool system_listed(const CoresWindow* window, const CoresWindowState* state)
{
    const std::vector<CoreIndexEntry>* entries = &state->updater->index.entries;
    for (size_t i = 0; i < entries->size(); i++)
    {
        if (core_update_all_has_system(&(*entries)[i], window->system.c_str()) &&
            core_update_all_listed(&state->show, state->updater, static_cast<int32_t>(i)))
        {
            return true;
        }
    }
    return entries->empty();   // (no list yet, or it is coming again: the pick stays)
}

// SYSTEM: ALL SYSTEMS, then the ones the listed cores have.
static void draw_system(CoresWindow* window, const CoresWindowState* state)
{
    const Localization* strings = state->strings;
    if (!window->system.empty() && !system_listed(window, state))
    {
        window->system.clear();   // a SHOW switch, or REMOVE, took its last core
    }
    const char* all = piccolo_text(strings, Str::cores_all_systems);
    retro_ui_label(piccolo_text(strings, Str::cores_system));
    retro_ui_same_line();
    retro_ui_next_width(retro_ui_width_left());
    if (!retro_ui_begin_choice("system", window->system.empty() ? all : window->system.c_str()))
    {
        return;
    }
    core_update_all_systems(&state->show, state->updater, &window->systems);
    if (retro_ui_choice_item(0, all, window->system.empty()))
    {
        window->system.clear();
    }
    for (size_t i = 0; i < window->systems.size(); i++)
    {
        const std::string* system = &window->systems[i];
        if (retro_ui_choice_item(static_cast<uint32_t>(i + 1), system->c_str(), window->system == *system))
        {
            window->system = *system;
        }
    }
    retro_ui_end_choice();
}

static void draw_list(CoresWindow* window, const CoresWindowState* state, float block, float height,
                      CoresWindowAction* action)
{
    const CoreUpdater* updater = state->updater;
    retro_ui_begin_list("cores", 0.0f, height);
    if (updater->index.entries.empty())
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(state->strings, Str::cores_empty), 0.0f);
    }
    for (size_t i = 0; i < updater->index.entries.size(); i++)
    {
        int32_t index = static_cast<int32_t>(i);
        if (!core_update_all_listed(&state->show, updater, index) ||
            !core_update_all_has_system(&updater->index.entries[i], window->system.c_str()))
        {
            continue;
        }
        if (window->focus_first && retro_ui_help_bar_on())   // the keys or a gamepad drive the UI
        {
            retro_ui_focus_next();
        }
        window->focus_first = false;
        retro_ui_push_id(updater->index.entries[i].file.c_str());
        retro_ui_begin_card();
        bool focused = retro_ui_page_upright() ? draw_card_upright(state, index, block, action)
                                               : draw_card_wide(state, index, block, action);
        retro_ui_end_card(focused);
        retro_ui_pop_id();
    }
    if (window->system.empty())
    {
        draw_unusable(state);
    }
    retro_ui_end_list();
}

// NON-FREE, and the confirmation turning it on asks for.
static void draw_non_free_switch(CoresWindow* window, const Localization* strings, CoresWindowAction* action)
{
    bool shown = action->show.non_free;
    if (retro_ui_check("non_free", piccolo_text(strings, Str::cores_non_free), &shown))
    {
        if (shown)
        {
            window->confirm_non_free = true;   // on only after YES
        }
        else
        {
            action->show.non_free = false;
            action->show_changed = true;
        }
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::cores_show_non_free_help));

    RetroUiQuestion question = {};
    question.id = "non_free_confirm";
    question.title = piccolo_text(strings, Str::cores_non_free_confirm_title);
    question.text = piccolo_text(strings, Str::cores_non_free_confirm_text);
    question.yes = piccolo_text(strings, Str::cores_non_free_confirm_yes);
    question.no = piccolo_text(strings, Str::cores_cancel);
    question.width_share = RETRO_UI_MODAL_SHARE;
    RetroUiAnswer answer = retro_ui_question(&question, window->confirm_non_free);
    if (answer == RetroUiAnswer::yes)
    {
        action->show.non_free = true;
        action->show_changed = true;
    }
    if (answer != RetroUiAnswer::none)
    {
        window->confirm_non_free = false;
    }
}

// One SHOW switch without a confirmation (OLDER VERSIONS, EXPERIMENTAL).
static void draw_show_switch(const Localization* strings, const char* id, Str label, Str help, bool* value,
                             CoresWindowAction* action)
{
    bool shown = *value;
    if (retro_ui_check(id, piccolo_text(strings, label), &shown))
    {
        *value = shown;
        action->show_changed = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, help));
}

// SHOW: NON-FREE (not in store builds), OLDER VERSIONS, EXPERIMENTAL.
static void draw_show_row(CoresWindow* window, const CoresWindowState* state, CoresWindowAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_label(piccolo_text(strings, Str::cores_show));
    bool upright = retro_ui_page_upright();   // one under the other: they don't fit on a line
    retro_ui_same_line();
    if (!state->updater->free_only)
    {
        draw_non_free_switch(window, strings, action);
        if (!upright)
        {
            retro_ui_same_line();
        }
    }
    draw_show_switch(strings, "legacy", Str::cores_show_legacy, Str::cores_show_legacy_help, &action->show.legacy,
                     action);
    if (!upright)
    {
        retro_ui_same_line();
    }
    draw_show_switch(strings, "experimental", Str::cores_show_experimental, Str::cores_show_experimental_help,
                     &action->show.experimental, action);
}

void cores_window_draw(CoresWindow* window, const CoresWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                       CoresWindowAction* action)
{
    *action = {};
    action->show = state->show;
    if (!window->open)
    {
        return;
    }
    const CoreUpdater* updater = state->updater;
    const Localization* strings = state->strings;

    float block = static_cast<float>(scale);
    retro_ui_push_theme(pixel_font, scale);
    // It doesn't scroll: the list does.
    RetroUiWindow frame = {};
    frame.id = "cores_window";
    frame.title = piccolo_text(strings, Str::cores_title);
    settings_ui_window_size(block, SETTINGS_UI_WINDOW_WIDTH, SETTINGS_UI_WINDOW_HEIGHT, &frame.width, &frame.height);
    frame.centered_on_open = true;
    frame.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (closed)
        {
            window->open = false;
        }
        if (!state->available)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::cores_unavailable), nullptr);
            draw_unusable(state);
        }
        else
        {
            draw_system(window, state);
            // The list takes what's left above the buttons and the status,
            // measured last frame (the first frame guesses 4 lines).
            float line = retro_ui_line_step();
            float bottom = window->bottom_height > 0.0f ? window->bottom_height : line * 4.0f;
            float list_height = retro_ui_height_left() - bottom;
            draw_list(window, state, block, list_height > line * 3.0f ? list_height : line * 3.0f, action);
            float bottom_start = retro_ui_cursor_y();
            bool busy = updater->state != CoreUpdaterState::idle;
            retro_ui_begin_disabled(busy);
            press(action, retro_ui_button(piccolo_text(strings, Str::cores_refresh)), CoresWindowPress::refresh);
            retro_ui_same_line();
            press(action, retro_ui_button(piccolo_text(strings, Str::cores_update_all)), CoresWindowPress::update_all);
            retro_ui_end_disabled();
            if (busy)
            {
                retro_ui_same_line();
                press(action, retro_ui_button(piccolo_text(strings, Str::cores_cancel)), CoresWindowPress::cancel);
            }
            draw_show_row(window, state, action);

            // Status: the download's progress, or what the downloader did last.
            if (updater->state == CoreUpdaterState::installing && state->total > 0)
            {
                retro_ui_text_format("%s %s %d%%", piccolo_text(strings, Str::cores_downloading),
                                     updater->task_entry.name.c_str(),
                                     static_cast<int>(state->received * 100 / state->total));
            }
            else if (updater->message_is_error)
            {
                retro_ui_push_section_text();   // the attention color
                retro_ui_text(updater->message.c_str());
                retro_ui_pop_section_text();
            }
            else
            {
                retro_ui_dim_text(updater->message.c_str(), nullptr);
            }
            window->bottom_height = retro_ui_cursor_y() - bottom_start;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

// ---------------------------------------------------------------------------
// Apply

void cores_window_open(CoresWindow* window, CoreUpdater* updater, CoreUpdateAll* job)
{
    window->open = true;
    core_update_all_stop(job);
    core_updater_refresh(updater);
}

bool cores_window_apply(const CoresWindowAction* action, CoreUpdater* updater, CoreUpdateAll* job,
                        Settings* settings, const char* running_file)
{
    switch (action->press)
    {
    case CoresWindowPress::none:
        break;
    case CoresWindowPress::install:
        core_updater_install(updater, action->entry, running_file);
        break;
    case CoresWindowPress::remove:
        core_updater_remove(updater, action->entry, running_file);
        break;
    case CoresWindowPress::refresh:
        core_update_all_stop(job);
        core_updater_refresh(updater);
        break;
    case CoresWindowPress::update_all:
        core_update_all_start(job, updater);
        break;
    case CoresWindowPress::cancel:
        core_update_all_stop(job);
        core_updater_cancel(updater);
        break;
    }
    if (!action->show_changed)
    {
        return false;
    }
    settings_set_bool(settings, SettingLayer::global, PICCOLO_CORES_SHOW_NON_FREE, action->show.non_free);
    settings_set_bool(settings, SettingLayer::global, PICCOLO_CORES_SHOW_LEGACY, action->show.legacy);
    settings_set_bool(settings, SettingLayer::global, PICCOLO_CORES_SHOW_EXPERIMENTAL, action->show.experimental);
    return true;
}
