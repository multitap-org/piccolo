#include "web_quick.h"

#include <cstdio>
#include <cstring>

#include "piccolo_text.h"

// One button of a tab. The ones the native menu wants held for a second ask
// first here: `confirms`.
struct QuickButton
{
    const char*    key;
    const char*    page;
    QuickMenuPress press;
    Str            label;
    Str            help;
    bool           confirms;
    bool           native;   // opens something drawn in the picture
};

static const QuickButton BUTTONS[] = {
    {"quick:resume", "game", QuickMenuPress::resume, Str::quick_menu_resume, Str::quick_menu_resume_help, false, false},
    {"quick:save", "game", QuickMenuPress::quick_save, Str::quick_menu_quick_save, Str::quick_menu_quick_save_help, false, false},
    {"quick:load", "game", QuickMenuPress::quick_load, Str::quick_menu_quick_load, Str::quick_menu_quick_load_help, false, false},
    {"quick:screenshot", "game", QuickMenuPress::screenshot, Str::quick_menu_screenshot, Str::quick_menu_screenshot_help, false, false},
    {"quick:reset", "game", QuickMenuPress::soft_reset, Str::quick_menu_reset, Str::quick_menu_reset_help, false, false},
    {"quick:reload", "game", QuickMenuPress::hard_reset, Str::quick_menu_hard_reset, Str::quick_menu_hard_reset_help, true, false},
    {"quick:close_game", "game", QuickMenuPress::close_game, Str::quick_menu_close_game, Str::quick_menu_close_game_help, true, false},
    {"quick:ports", "widgets", QuickMenuPress::port_manager, Str::ports_title, Str::quick_menu_port_manager_help, false, true},
    {"quick:screen_manager", "widgets", QuickMenuPress::screen_manager_widget, Str::screen_manager_title, Str::quick_menu_screen_manager_help, false, true},
    {"quick:dvr", "widgets", QuickMenuPress::dvr, Str::quick_menu_dvr, Str::quick_menu_dvr_help, false, true},
    {"state:save", "states", QuickMenuPress::save, Str::quick_menu_save, Str::quick_menu_save_help, false, false},
    {"state:load", "states", QuickMenuPress::load, Str::quick_menu_load, Str::quick_menu_load_help, false, false},
    {"state:undo_save", "states", QuickMenuPress::undo_save, Str::quick_menu_undo_save, Str::quick_menu_undo_save_help, false, false},
    {"state:undo_load", "states", QuickMenuPress::undo_load, Str::quick_menu_undo_load, Str::quick_menu_undo_load_help, false, false},
};

constexpr size_t BUTTON_COUNT = sizeof(BUTTONS) / sizeof(BUTTONS[0]);

// The tabs the page doesn't draw yet: it lists them, and a press opens the
// native menu there, so nothing is lost meanwhile.
struct QuickTab
{
    const char*   id;
    QuickMenuPage page;
    Str           label;
};

static const QuickTab NATIVE_TABS[] = {
    {"remote", QuickMenuPage::remote, Str::quick_menu_remote},
    {"controls", QuickMenuPage::controls, Str::quick_menu_tab_controls},
    {"picture", QuickMenuPage::picture, Str::quick_menu_tab_picture},
    {"options", QuickMenuPage::options, Str::quick_menu_tab_core_options},
};
constexpr size_t NATIVE_TAB_COUNT = sizeof(NATIVE_TABS) / sizeof(NATIVE_TABS[0]);

static bool uses_slot(QuickMenuPress press)
{
    return press == QuickMenuPress::save || press == QuickMenuPress::load || press == QuickMenuPress::undo_save;
}

// The widgets that refuse to open aren't listed, as in the native menu.
static bool button_shown(const WebQuickView* view, const QuickButton* button)
{
    if (button->press == QuickMenuPress::port_manager)
    {
        return view->state->ports;
    }
    if (button->press == QuickMenuPress::screen_manager_widget)
    {
        return view->state->views;
    }
    return true;
}

// `slot`: the one a SAVE STATES button acts on.
static bool button_enabled(const WebQuickView* view, const QuickButton* button, uint32_t slot)
{
    switch (button->press)
    {
    case QuickMenuPress::quick_load:
        return view->menu->slots[QUICK_SLOT].used;
    case QuickMenuPress::load:
        return view->menu->slots[slot].used;
    case QuickMenuPress::undo_save:
        return view->menu->undo[slot];
    case QuickMenuPress::undo_load:
        return view->state->undo_load;
    default:
        return true;
    }
}

static void write_page(WebDocument* document, const WebQuickView* view, const char* id, Str label)
{
    const Localization* strings = view->state->strings;
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", id);
    web_document_string(document, "label", piccolo_text(strings, label));
    web_document_open(document, "sections", '[');
    bool widgets = std::strcmp(id, "game") == 0;   // GAME has them under a line
    for (uint32_t section = 0; section < (widgets ? 2u : 1u); section++)
    {
        const char* listed = section == 0 ? id : "widgets";
        web_document_open(document, nullptr, '{');
        web_document_string(document, "id", section == 0 ? "" : listed);
        web_document_string(document, "label", section == 0 ? "" : piccolo_text(strings, Str::quick_menu_widgets));
        web_document_open(document, "rows", '[');
        for (size_t i = 0; i < BUTTON_COUNT; i++)
        {
            const QuickButton* button = &BUTTONS[i];
            if (std::strcmp(button->page, listed) != 0 || !button_shown(view, button))
            {
                continue;
            }
            web_document_open(document, nullptr, '{');
            web_document_string(document, "key", button->key);
            web_document_string(document, "type", "action");
            web_document_string(document, "label", piccolo_text(strings, button->label));
            web_document_string(document, "help", piccolo_text(strings, button->help));
            if (button->confirms)
            {
                web_document_string(document, "confirm", piccolo_text(strings, button->press == QuickMenuPress::close_game
                                                                                   ? Str::web_quick_close_question
                                                                                   : Str::web_quick_reload_question));
            }
            if (button->native)
            {
                web_document_bool(document, "native", true);
            }
            web_document_close(document, '}');
        }
        web_document_close(document, ']');
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

void web_quick_schema(WebDocument* document, const WebQuickView* view)
{
    web_document_open(document, "quick", '[');
    if (view->running)
    {
        write_page(document, view, "game", Str::quick_menu_tab_game);
        write_page(document, view, "states", Str::quick_menu_tab_states);
        for (size_t i = 0; i < NATIVE_TAB_COUNT; i++)
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", NATIVE_TABS[i].id);
            web_document_string(document, "label", piccolo_text(view->state->strings, NATIVE_TABS[i].label));
            web_document_bool(document, "native", true);
            web_document_close(document, '}');
        }
    }
    web_document_close(document, ']');
}

void web_quick_values(WebDocument* document, const WebQuickView* view)
{
    for (size_t i = 0; i < BUTTON_COUNT; i++)
    {
        const QuickButton* button = &BUTTONS[i];
        if (view->running && button_shown(view, button))
        {
            web_document_open(document, button->key, '{');
            web_document_bool(document, "enabled", button_enabled(view, button, view->menu->slot));
            web_document_close(document, '}');
        }
    }
}

void web_quick_live(WebDocument* document, const WebQuickView* view)
{
    web_document_bool(document, "running", view->running);
    if (!view->running)
    {
        return;
    }
    const Localization* strings = view->state->strings;
    web_document_string(document, "game", view->state->game_name);
    web_document_string(document, "core", view->state->core_name);
    web_document_bool(document, "open", view->menu->open && view->menu->page_draws);
    web_document_bool(document, "on_top", view->on_top);
    if (!view->menu->open)
    {
        return;   // the slots are read while it is open
    }
    web_document_int(document, "slot", view->menu->slot);
    web_document_string(document, "replace", piccolo_text(strings, Str::web_quick_replace_question));
    web_document_string(document, "empty", piccolo_text(strings, Str::quick_menu_empty));
    web_document_string(document, "latest", piccolo_text(strings, Str::quick_menu_latest));
    web_document_open(document, "slots", '[');
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        const StateSlotInfo* info = &view->menu->slots[slot];
        web_document_open(document, nullptr, '{');
        web_document_int(document, "id", slot);
        web_document_string(document, "label", view->state->labels[slot]);
        web_document_bool(document, "used", info->used);
        if (info->unreadable)
        {
            web_document_string(document, "error", piccolo_text(strings, Str::quick_menu_unreadable_long));
        }
        web_document_bool(document, "latest", slot == view->state->latest);
        if (info->used && info->has_thumbnail)
        {
            char modified[24];   // (too big for a number of JavaScript's)
            std::snprintf(modified, sizeof(modified), "%lld", static_cast<long long>(info->modified));
            web_document_string(document, "picture", info->thumbnail_path);
            web_document_string(document, "modified", modified);
        }
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
}

bool web_quick_run(const WebQuickView* view, const char* key, int32_t argument, const char* name, WebQuickAction* action)
{
    if (std::strncmp(key, "quick:", 6) != 0 && std::strncmp(key, "state:", 6) != 0)
    {
        return false;
    }
    if (!view->running)
    {
        return true;   // the game went away meanwhile
    }
    if (std::strcmp(key, "quick:open") == 0)
    {
        action->open = true;
        return true;
    }
    if (!view->menu->open || !view->menu->page_draws || !view->on_top)
    {
        return true;   // closed or covered meanwhile: the press was for what was there
    }
    if (std::strcmp(key, "quick:closed") == 0)
    {
        action->close = true;
        return true;
    }
    if (std::strcmp(key, "quick:tab") == 0)
    {
        for (size_t i = 0; i < NATIVE_TAB_COUNT; i++)
        {
            if (std::strcmp(NATIVE_TABS[i].id, name) == 0)
            {
                action->native_tab = true;
                action->page = NATIVE_TABS[i].page;
            }
        }
        return true;
    }
    bool slot_there = argument >= static_cast<int32_t>(QUICK_MENU_SLOT_FIRST) &&
                      argument <= static_cast<int32_t>(QUICK_MENU_SLOT_LAST);
    uint32_t slot = slot_there ? static_cast<uint32_t>(argument) : view->menu->slot;
    if (std::strcmp(key, "state:pick") == 0)
    {
        action->slot_picked = slot_there;
        action->slot = slot;
        return true;
    }
    for (size_t i = 0; i < BUTTON_COUNT; i++)
    {
        const QuickButton* button = &BUTTONS[i];
        if (std::strcmp(button->key, key) != 0 || !button_shown(view, button) || !button_enabled(view, button, slot))
        {
            continue;
        }
        if (uses_slot(button->press))
        {
            // Another state than the one shown there: nothing is loaded or replaced.
            if (!slot_there || std::strcmp(view->state->labels[slot], name) != 0)
            {
                return true;
            }
            action->slot_picked = true;
            action->slot = slot;
        }
        action->press = button->press;
    }
    return true;
}
