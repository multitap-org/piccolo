// The menu bar: its data (the menus in the current language, RECENT) and
// what picking an item does.

#include "app_menus.h"

#include "app.h"

#include <cstdio>

#include <SDL3/SDL.h>

#include "about_window.h"
#include "help_window.h"
#include "bundled_files.h"
#include "continue_window.h"
#include "content_archive.h"
#include "content_cache_source.h"
#include "core_catalog.h"
#include "device_address.h"
#include "core_options_ui.h"
#include "file_picker.h"
#include "input_window.h"
#include "pair_window.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "platform.h"
#include "pixel_font_imgui.h"
#include "settings_window.h"

#include "app_devices.h"
#include "app_files.h"
#include "app_game.h"
#include "app_screenshots.h"
#include "app_settings.h"
#include "app_share.h"
#include "app_tour.h"
#include "app_states.h"
#include "app_statistics.h"
#include "app_ui_modes.h"
#include "app_views.h"

// --- The menu bar's data and RECENT -----------------------------------------

// VIDEO > DISPLAY's full screen rows (and WINDOW). The browser's page owns
// the window. A phone is always full screen: only FULLSCREEN TYPE there, a
// choice only when the panel's size and Android's differ (NATIVE PANEL), else
// none. KMS/DRM is always full screen at the display's mode: nothing to
// choose (piccolo_window_kms_drm). DISPLAY itself is always listed: SYNC's
// rows are in it.
bool display_screen_rows(bool panel_differs)
{
    return !PICCOLO_BROWSER && (!PICCOLO_MOBILE || panel_differs) && !piccolo_window_kms_drm();
}

// `desktop`: the desktop's menu bar (not the phone's ☰, a console's or a TV's).
static bool menu_item_listed(int32_t menu, int32_t item, bool running, bool desktop)
{
    MenuShown shown = menus_item_shown(menu, item);
    if (shown == MenuShown::desktop)
    {
        return desktop;
    }
    if (shown == MenuShown::pages)
    {
        return !desktop;
    }
    if (shown == MenuShown::with_core_manager)
    {
        return PICCOLO_HAS_CORE_MANAGER;
    }
    return running || (shown != MenuShown::with_game && shown != MenuShown::with_game_rotate);
}

// An item listed is enabled unless what it needs isn't there: a game, the
// core's ports (PORT MANAGER), the game's views laid out (SCREEN MANAGER),
// as the QUICK MENU's rows (which hide instead), a screen that turns (ROTATE).
static bool menu_item_enabled(MenuShown shown, bool running, bool ports, bool views, bool rotates)
{
    switch (shown)
    {
    case MenuShown::greyed_no_game:
        return running;
    case MenuShown::greyed_no_ports:
        return running && ports;
    case MenuShown::greyed_no_views:
        return running && views;
    case MenuShown::with_game_rotate:
        return rotates;
    default:
        return true;
    }
}

// The bar has this item and it does something now (HELP's buttons).
bool menu_action_usable(const App* app, MenuAction action)
{
    for (int32_t menu = 0; menu < menus_total(); menu++)
    {
        for (int32_t item = 0; item < menus_item_count(menu); item++)
        {
            MenuShown shown = menus_item_shown(menu, item);
            if (menus_item_action(menu, item) == action)
            {
                return (shown != MenuShown::with_core_manager || PICCOLO_HAS_CORE_MANAGER) &&
                       menu_item_enabled(shown, game_running(app), app->input_state.ports_widget.port_count > 0,
                                         app_views_relevant(app), app_screen_rotates(app));
            }
        }
    }
    return true;   // not on the bar
}

static MenuFacts menu_facts(const App* app)
{
    MenuFacts facts;
    facts.running = game_running(app);
    facts.touch_shown = touch_device_visible(&app->input_state.touch_device);
    facts.statistics = piccolo_settings_statistics(&app->settings);
    facts.rotates = app_screen_rotates(app);
    facts.ports = app->input_state.ports_widget.port_count > 0;
    facts.views = app_views_relevant(app);
    facts.quick_used = app->savestates.quick_slot_used;
    facts.undo_save = app->savestates.undo_save_ready;
    facts.undo_load = app->savestates.undo_load_size > 0;
    return facts;
}

// Every fact of MenuFacts is compared here: one left out leaves the menus out of date.
static bool menu_facts_same(const MenuFacts* a, const MenuFacts* b)
{
    return a->running == b->running && a->touch_shown == b->touch_shown && a->statistics == b->statistics &&
           a->rotates == b->rotates && a->ports == b->ports && a->views == b->views && a->quick_used == b->quick_used &&
           a->undo_save == b->undo_save && a->undo_load == b->undo_load;
}

// piccolo's menus (menus.h) as retroui's menu bar takes them: RECENT first
// (the hamburger glyph: on the desktop with no game SHOW RECENTS, the
// CONTINUE card; the games; then CLEAR ALL), then the menus in the
// current language, with the items that show while a game runs (or not).
// Built when the labels change and whether a game runs, never per frame.
static void build_menus(App* app, const MenuFacts* facts)
{
    app->menus.texts.clear();
    app->menus.items.clear();
    app->menus.bar.clear();
    app->menus.built = *facts;
    bool desktop = app_desktop_ui(app);
    // The labels first: the items point into them (push_back may move them).
    for (int32_t menu = 0; menu < menus_total(); menu++)
    {
        app->menus.texts.push_back(piccolo_text(&app->strings, menus_label(menu)));
        for (int32_t item = 0; item < menus_item_count(menu); item++)
        {
            if (!menu_item_listed(menu, item, facts->running, desktop))
            {
                continue;
            }
            Str label = menus_item_label(menu, item);
            if (menus_item_action(menu, item) == MenuAction::touch_controls && facts->touch_shown)
            {
                label = Str::quick_menu_hide_touch;
            }
            app->menus.texts.push_back(piccolo_text(&app->strings, label));
        }
    }
    // The items, every menu's back to back (the menus point into them).
    // SHOW RECENTS first (Andrés, 2026-11-30: the desktop's CONTINUE card
    // opens from the menu, never by itself); the phone's HOME has the card.
    if (!app->menus.recent_label_pointers.empty() && !facts->running && !app->phone_ui)
    {
        app->menus.items.push_back(RetroUiMenuItem{piccolo_text(&app->strings, Str::menu_show_recents),
                                                  static_cast<int32_t>(MenuAction::show_recents)});
        app->menus.items.push_back(RetroUiMenuItem{"", RETRO_UI_MENU_SEPARATOR});
    }
    for (size_t i = 0; i < app->menus.recent_label_pointers.size(); i++)
    {
        RetroUiMenuItem item = {app->menus.recent_label_pointers[i], MENU_ID_RECENT + static_cast<int32_t>(i)};
        item.dim = !app->menus.recent.games[app->menus.recent_shown[i]].missing.empty();
        app->menus.items.push_back(item);
    }
    if (!app->menus.recent_label_pointers.empty())
    {
        app->menus.items.push_back(RetroUiMenuItem{"", RETRO_UI_MENU_SEPARATOR});
        app->menus.items.push_back(RetroUiMenuItem{piccolo_text(&app->strings, Str::menu_clear_recents),
                                                  static_cast<int32_t>(MenuAction::clear_recents)});
    }
    int32_t recent_count = static_cast<int32_t>(app->menus.items.size());
    std::vector<int32_t> counts;
    size_t text = 0;
    for (int32_t menu = 0; menu < menus_total(); menu++)
    {
        text++;   // (the menu's own label)
        int32_t count = 0;
        for (int32_t item = 0; item < menus_item_count(menu); item++)
        {
            if (!menu_item_listed(menu, item, facts->running, desktop))
            {
                continue;
            }
            MenuAction action = menus_item_action(menu, item);
            int32_t id = action == MenuAction::separator ? RETRO_UI_MENU_SEPARATOR : static_cast<int32_t>(action);
            bool enabled = menu_item_enabled(menus_item_shown(menu, item), facts->running, facts->ports, facts->views, facts->rotates);
            if (action == MenuAction::quick_load && !facts->quick_used)
            {
                enabled = false;   // as QUICK MENU's QUICK LOAD and LOAD: an empty slot has nothing to load
            }
            if ((action == MenuAction::undo_save_state && !facts->undo_save) ||
                (action == MenuAction::undo_load_state && !facts->undo_load))
            {
                enabled = false;   // nothing to undo
            }
            int32_t submenu = menus_item_submenu(menu, item);
            bool checked = id == static_cast<int32_t>(MenuAction::statistics_off) + static_cast<int32_t>(facts->statistics);
            app->menus.items.push_back(RetroUiMenuItem{app->menus.texts[text].c_str(), id, enabled, submenu + 1, checked});   // (RECENT is 0 in the bar)
            text++;
            count++;
        }
        counts.push_back(count);
    }
    app->menus.bar.push_back(RetroUiMenu{PIXEL_FONT_UTF8_MENU, app->menus.items.data(), recent_count,
                                     piccolo_text(&app->strings, Str::menu_recent_empty)});
    size_t first_item = static_cast<size_t>(recent_count);
    text = 0;
    for (int32_t menu = 0; menu < menus_total(); menu++)
    {
        int32_t count = counts[static_cast<size_t>(menu)];
        app->menus.bar.push_back(RetroUiMenu{app->menus.texts[text].c_str(), app->menus.items.data() + first_item, count, nullptr});
        first_item += static_cast<size_t>(count);
        text += static_cast<size_t>(count) + 1;
    }
}

// The games of other devices whose copy left the cache: MISSING, and the
// device it was last taken from. (The cache is read only if there's one.)
static void mark_missing(App* app)
{
    std::vector<ContentCacheSource> copies;
    bool listed = false;
    for (size_t i = 0; i < app->menus.recent.games.size(); i++)
    {
        RecentGame* game = &app->menus.recent.games[i];
        game->missing.clear();
        if (!device_address_is(game->content_path.c_str()))
        {
            continue;
        }
        if (!listed)
        {
            content_cache_source_list(app->session.cache_directory, "device:", &copies);
            listed = true;
        }
        std::string file = content_file(game->content_path.c_str());
        bool here = false;
        for (size_t c = 0; c < copies.size(); c++)
        {
            here = here || copies[c].origin == file;
        }
        if (!here)
        {
            game->missing = piccolo_text(&app->strings, Str::recent_missing);
            game->missing += game->device.empty() ? std::string() : " · " + game->device;
        }
    }
}

// RECENT's texts again: after a start, a change in the cache, the language.
void refresh_recent_labels(App* app)
{
    mark_missing(app);
    app->menus.recent_labels.clear();
    app->menus.recent_label_pointers.clear();
    app->menus.recent_shown.clear();
    app->menus.recent_names.clear();
    app->menus.recent_cores.clear();
    app->menus.recent_rows.clear();
    const char* no_game = piccolo_text(&app->strings, Str::recent_no_game);
    // The browser: one page per core over one shared folder, so only the
    // games of the core this page has (the others can't start here).
    std::string linked_core = bundled_files_linked_core();
    for (size_t i = 0; i < app->menus.recent.games.size(); i++)
    {
        const std::string* core = &app->menus.recent.games[i].core_path;
        if (!linked_core.empty() &&
            (core->size() < linked_core.size() ||
             core->compare(core->size() - linked_core.size(), linked_core.size(), linked_core) != 0))
        {
            continue;
        }
        app->menus.recent_shown.push_back(i);
        char label[600] = {};
        recent_games_label(&app->menus.recent.games[i], no_game, label, sizeof(label));
        app->menus.recent_labels.push_back(label);
        char name[300] = {};
        char core_name[300] = {};
        recent_games_names(&app->menus.recent.games[i], no_game, name, sizeof(name), core_name, sizeof(core_name));
        app->menus.recent_names.push_back(name);
        app->menus.recent_cores.push_back(core_name);
    }
    // Pointers after all the strings exist (push_back may move them).
    for (size_t i = 0; i < app->menus.recent_labels.size(); i++)
    {
        app->menus.recent_label_pointers.push_back(app->menus.recent_labels[i].c_str());
        bool missing = !app->menus.recent.games[app->menus.recent_shown[i]].missing.empty();
        app->menus.recent_rows.push_back(MobileGameRow{app->menus.recent_names[i].c_str(), app->menus.recent_cores[i].c_str(), missing});
    }
    MenuFacts facts = menu_facts(app);
    build_menus(app, &facts);
}

void remember_recent(App* app, const char* core_path, const char* content_path)
{
    const char* device = device_address_is(content_path) ? app->devices.here_device_name.c_str() : "";
    recent_games_add(&app->menus.recent, core_path, content_path, device);
    // recent.cfg unreadable at start: the list is empty, saving it would replace the user's.
    if (!app->menus.recent_path.empty() && !app->files.recent_unreadable)
    {
        recent_games_save(&app->menus.recent, app->menus.recent_path.c_str());
    }
    refresh_recent_labels(app);
}

// --- What a pick does -------------------------------------------------------

// SETTINGS and INPUT are two windows, but one at a time: opening one closes
// the other (Andrés, 2026-12-20), as walking past their ends does.
static void one_settings_window(App* app, MenuAction action)
{
    bool settings = action == MenuAction::general || action == MenuAction::interface || action == MenuAction::picture ||
                    action == MenuAction::display || action == MenuAction::latency || action == MenuAction::sound ||
                    action == MenuAction::network;
    bool input = action == MenuAction::input || action == MenuAction::input_interface || action == MenuAction::input_hotkeys ||
                 action == MenuAction::input_devices || action == MenuAction::input_overlay;
    if (settings && app->input_state.input_window.open)
    {
        // Closed here, so saved here (as INPUT's own closing does: app_ui.cpp).
        app->input_state.input_window.open = false;
        save_settings(app);
        save_input_window_changes(app);
    }
    if (input)
    {
        app->settings_state.settings_window.open = false;   // saved on its next frame (settings_apply)
    }
}

void handle_menu_action(App* app, MenuAction action)
{
    one_settings_window(app, action);
    switch (action)
    {
        case MenuAction::none:
            return;
        case MenuAction::load_game:
        {
            core_catalog_scan(&app->game.catalog, game_running(app) ? app->session.host : nullptr);
            std::vector<std::string> game_folders;
            piccolo_settings_game_folders(&app->settings, &game_folders);
            std::string folder = app_devices_open_folder(app, app->files.last_folder);
            file_picker_open(&app->settings_state.picker, &app->game.catalog, folder.c_str(), app->files.last_core, &game_folders);
            if (app->phone_ui)
            {
                file_picker_on_page(&app->settings_state.picker);
            }
            file_picker_offer_devices(&app->settings_state.picker, folder.c_str());
            break;
        }
        case MenuAction::resume:
            // Back to the game, running: the player's pause is lifted,
            // everything closes and any input grab is cancelled (the way out
            // when something holds the input).
            if (app->ui.user_paused)
            {
                toggle_user_pause(app);
            }
            resume_game(app);
            break;
        case MenuAction::start_core:
            // STANDALONE CORES (the desktop): a core started without a game.
            core_catalog_scan(&app->game.catalog, game_running(app) ? app->session.host : nullptr);
            file_picker_open_start_core(&app->settings_state.picker, &app->game.catalog);
            break;
        case MenuAction::close_game:
            close_game(app);
            break;
        case MenuAction::reset:
            if (soft_reset(app))
            {
                app_leave_main_menu(app);
            }
            break;
        case MenuAction::hard_reset:
            hard_reset(app);   // the game starts again straight into play
            break;
        case MenuAction::quick_save:
            if (quick_save(app))
            {
                app_leave_main_menu(app);
            }
            break;
        case MenuAction::quick_load:
            if (quick_load(app))
            {
                app_leave_main_menu(app);
            }
            break;
        case MenuAction::game_dvr:
            app_open_widget(app, UiLayer::dvr);
            break;
        case MenuAction::port_manager:
            open_controllers(app);   // as its hotkey
            break;
        case MenuAction::screen_manager:
            app_toggle_widget(app, UiLayer::screen_manager);   // as its hotkey (the menu bar is on top: it opens)
            break;
        case MenuAction::show_recents:
            // The RECENT GAMES window (only the desktop has SHOW RECENTS: the phone's HOME has the card).
            if (!game_running(app))
            {
                continue_window_open(&app->continue_card.window);
            }
            break;
        case MenuAction::clear_recents:
            app->menus.recent.games.clear();
            if (!app->menus.recent_path.empty() && !app->files.recent_unreadable)   // see remember_recent
            {
                recent_games_save(&app->menus.recent, app->menus.recent_path.c_str());
            }
            refresh_recent_labels(app);
            break;
        case MenuAction::help:
            help_window_open(&app->debug.help_window);
            break;
        case MenuAction::tour:
            app_tour_again(app);
            break;
        case MenuAction::about:
            about_window_open(&app->debug.about_window);
            break;
        case MenuAction::save_state:
            save_state_from(app);
            break;
        case MenuAction::screenshot:
            if (game_running(app))
            {
                app_leave_main_menu(app);   // back to the game: the shutter plays on it
            }
            take_screenshot(app);
            break;
        case MenuAction::load_state:
            load_state_from(app);
            break;
        case MenuAction::save_slots:
            app_open_widget(app, UiLayer::slots);
            break;
        case MenuAction::undo_save_state:
            undo_save_from(app);
            break;
        case MenuAction::undo_load_state:
            undo_load_from(app);
            break;
        case MenuAction::quit:
            app->running = false;
            break;
        case MenuAction::recent_game:
            break;   // apply_menu_pick's, below (it needs the index)
        case MenuAction::general:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::general);
            break;
        case MenuAction::input:
            input_window_open(&app->input_state.input_window);
            break;
        case MenuAction::input_interface:
            input_window_open(&app->input_state.input_window);
            app->input_state.input_window.open_tab = INPUT_TAB_INTERFACE;
            break;
        case MenuAction::input_hotkeys:
            input_window_open(&app->input_state.input_window);
            app->input_state.input_window.open_tab = INPUT_TAB_HOTKEYS;
            break;
        case MenuAction::input_devices:
            input_window_open(&app->input_state.input_window);
            app->input_state.input_window.open_tab = INPUT_TAB_DEVICES;
            break;
        case MenuAction::input_overlay:
            input_window_open(&app->input_state.input_window);
            app->input_state.input_window.open_tab = INPUT_TAB_OVERLAY;
            break;
        case MenuAction::interface:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::interface);
            break;
        case MenuAction::picture:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::picture);
            break;
        case MenuAction::display:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::display);
            break;
        case MenuAction::latency:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::latency);
            break;
        case MenuAction::sound:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::sound);
            break;
        case MenuAction::options_manager:
            core_options_manager_open(&app->settings_state.core_options_manager, &app->settings_state.core_options_ui);
            break;
        case MenuAction::game_core_settings:
            app_open_quick_page(app, QuickMenuPage::options);
            break;
        case MenuAction::game_controls:
            app_open_quick_page(app, QuickMenuPage::controls);
            break;
        case MenuAction::game_picture:
            app_open_quick_page(app, QuickMenuPage::picture);
            break;
        case MenuAction::touch_controls:
            app_show_touch_controls(app, !touch_device_visible(&app->input_state.touch_device), false);
            app_enter_game(app);
            break;
        case MenuAction::edit_layout:
            app_enter_game(app);
            onscreen_pad_edit(&app->input_state.onscreen_pad, &app->input_state.touch_device, &app->settings);   // (its DONE: the game)
            break;
        case MenuAction::rotate:
            piccolo_window_rotate(&app->window, app->shell.window);   // as HOME's
            break;
        case MenuAction::statistics_off:
        case MenuAction::statistics_fps:
        case MenuAction::statistics_detailed:
        case MenuAction::statistics_timing:
            statistics_set(app, static_cast<uint32_t>(action) - static_cast<uint32_t>(MenuAction::statistics_off));
            app_enter_game(app);
            break;
        case MenuAction::cores:
            open_cores_window(app);
            break;
        case MenuAction::share:
            open_file_manager_window(app);
            break;
        case MenuAction::pair:
            pair_window_open(&app->pair.window, &app->pair.pairing);   // app_ui_update starts FILE MANAGER's connection
            break;
        case MenuAction::guests:
            if (app->phone_ui && !PICCOLO_BROWSER && game_running(app))
            {
                app_open_quick_page(app, QuickMenuPage::remote);   // its NETPLAY tab: HOST THIS GAME is there too
                break;
            }
            open_netplay_window(app);
            break;
        case MenuAction::devices:
            app->settings_state.devices_window.open = true;
            break;
        case MenuAction::network:
            settings_window_open(&app->settings_state.settings_window, SettingsPage::network);
            break;
        case MenuAction::debug_window:
            app->debug.show_debug_window = !app->debug.show_debug_window;
            break;
        default:
            SDL_Log("Menu: action %d isn't there yet", static_cast<int>(action));
            break;
    }
}

// A pick on the menu bar, or the phone's HOME / ☰ (the same ids): a recent
// game starts, any other item is its MenuAction. RETRO_UI_MENU_NONE: nothing.
void apply_menu_pick(App* app, int32_t picked)
{
    int32_t recent_picked = -1;
    MenuAction action = MenuAction::none;
    if (picked >= MENU_ID_RECENT)
    {
        action = MenuAction::recent_game;
        recent_picked = picked - MENU_ID_RECENT;
    }
    else if (picked >= 0)
    {
        action = static_cast<MenuAction>(picked);
    }
    if (action == MenuAction::recent_game && recent_picked >= 0)
    {
        const RecentGame* game = &app->menus.recent.games[app->menus.recent_shown[static_cast<size_t>(recent_picked)]];
        request_start(app, game->core_path.c_str(), game->content_path.c_str());
    }
    handle_menu_action(app, action);
}

// Every loop: the menus built again when something they show changed.
void menus_update(App* app)
{
    MenuFacts facts = menu_facts(app);
    if (!menu_facts_same(&facts, &app->menus.built))
    {
        build_menus(app, &facts);   // what shows with a game, GAME's SHOW or HIDE, TOOLS' widgets
    }
}
