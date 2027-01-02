// The page's SETTINGS (app_web.h): what the documents tell from the App, and
// what the page's commands change.

#include "app_web.h"

#include "app.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL_timer.h>

#include "app_files.h"
#include "app_game.h"
#include "app_guest.h"
#include "app_help.h"
#include "app_menus.h"
#include "app_net.h"
#include "app_pair.h"
#include "app_settings.h"
#include "app_share.h"
#include "app_shaders.h"
#include "app_statistics.h"
#include "app_ui.h"
#include "app_ui_modes.h"
#include "game_mode.h"
#include "net_service.h"
#include "net_window.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "piccolo_window.h"
#include "platform.h"

void app_web_start(App* app)
{
    if (!PICCOLO_BROWSER)
    {
        return;
    }
    SettingsLayoutSystem system;
    system.browser = PICCOLO_BROWSER;
    system.game_mode = game_mode_supported();
    system.kms_drm = piccolo_window_kms_drm();
    system.network = true;
    system.input = true;
    system.run_ahead = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_RUN_AHEAD);   // (read once: the page asks again on a reload)
    web_shell_init(&app->web.shell, &system);
    web_shell_attach(&app->web.shell);
}

// The page's QUICK MENU opens and closes as the native one, the same layer.
static void follow_quick_menu(App* app, const WebQuickAction* action)
{
    QuickMenu* menu = &app->modes.quick_menu;
    if (action->open)
    {
        app_open_widget(app, UiLayer::quick_menu);
        menu->page_draws = quick_menu_up(app);
        menu->pick_latest = menu->page_draws;   // as SAVE STATES opened there
        menu->page = menu->page_draws && !web_quick_draws(menu->page) ? QuickMenuPage::list : menu->page;
    }
    if (action->close)
    {
        app_enter_game(app);
    }
    if (action->tab)
    {
        menu->page = action->page;
        menu->page_changed = true;
    }
    if ((action->open || action->tab) && menu->page == QuickMenuPage::picture)
    {
        settings_view_scope_quick_menu(&app->settings, &app->settings_state.scope);   // as in the native one
    }
    if (action->slot_picked)
    {
        menu->slot = action->slot;
    }
}

// What NETPLAY's tab shows; kept while the documents are written.
struct RemoteShown
{
    NetplayRoomState guest;
    std::string      qr;
};

// The link's QR as text: the page draws it.
static void link_qr(QrView* view, const GuestSession* session, std::string* out)
{
    if (!netplay_room_has_link(session) || !qr_view_set_text(view, session->link_text))
    {
        return;
    }
    int32_t size = qr_view_size(view);
    for (int32_t y = 0; y < size; y++)
    {
        *out += y > 0 ? "/" : "";
        for (int32_t x = 0; x < size; x++)
        {
            *out += qr_view_dark(view, x, y) ? '1' : '0';
        }
    }
}

static void remote_view(App* app, RemoteShown* shown, WebQuickRemote* remote)
{
    netplay_room_fill(app, &shown->guest);
    link_qr(&app->modes.quick_menu.link_qr, &app->guest.session, &shown->qr);
    remote->session = &app->guest.session;
    remote->guest = &shown->guest;
    remote->blocked = netplay_room_create_blocked(&app->guest.session, &shown->guest);
    remote->qr = shown->qr.c_str();
}

// CORE SETTINGS and CONTROLS: at once, so the documents written next have it.
// Saved when the menu closes, as from the native one (save_after_options_windows).
static void apply_core_rows(App* app, const WebQuickAction* action)
{
    if (action->option.set || action->option.clear >= 0)
    {
        core_options_ui_apply(&app->settings_state.core_options_ui, &action->option, &app->session);
        app->modes.quick_menu.config_used = true;
    }
    if (action->device_picked && app->session.host != nullptr)
    {
        core_config_set_port_device(app->session.host, &app->settings, action->port, action->device);
        app->modes.quick_menu.config_used = true;
    }
}

// RECENT, FOLDERS and the CORE SETTINGS MANAGER, as their windows do it.
static void apply_system(App* app, const WebSystemAction* action)
{
    if (action->recent >= 0)
    {
        apply_menu_pick(app, MENU_ID_RECENT + action->recent);
    }
    if (action->clear_recents)
    {
        handle_menu_action(app, MenuAction::clear_recents);
    }
    if (action->folders_changed)
    {
        apply_folders(app);
        save_settings(app);
    }
    if (action->manager.press != CoreOptionsManagerPress::none)
    {
        core_options_manager_apply(&app->settings_state.core_options_ui, &action->manager, &app->files.option_store, &app->session,
                                   game_running(app) ? app->game.core_name : "");
        save_core_options(app);
    }
}

// --- NETWORK's DEVICES and PAIR ---------------------------------------------------

static bool page_is(const App* app, const char* page)
{
    return std::strcmp(app->web.shell.page, page) == 0;
}

static void go_to(App* app, const char* page)
{
    app->web.go_page = page;
    app->web.go++;
}

// PAIR's page has the process while it is up; left, it ends as closing the window does.
static void follow_pair_page(App* app)
{
    PairWindow* window = &app->pair.window;
    bool up = page_is(app, WEB_PAGE_PAIR);
    if (up && !window->panel)
    {
        pair_window_open_panel(window, &app->pair.pairing, PairMode::device);
    }
    if (!up && app->web.pairing && window->panel)
    {
        PairWindowAction action;
        pair_window_back_action(window, &app->pair.pairing, &action);
        pair_apply(app, &action);
    }
    app->web.pairing = up;
}

// What the two pages show; kept while the documents are written.
struct NetworkShown
{
    NetWindowState  net;
    PairWindowState pair;
    char            off[160] = {};
    char            pair_off[160] = {};
};

static void network_view(App* app, NetworkShown* shown, WebNetworkView* view)
{
    view->strings = &app->strings;
    if (page_is(app, WEB_PAGE_DEVICES) && start_share_link(app))
    {
        net_share_link_status(&app->share.link, &app->share.status);
        net_share_link_set_beacon(&app->share.link, settings_get_text(&app->settings, PICCOLO_NET_BEACON));
    }
    if (page_is(app, WEB_PAGE_DEVICES))
    {
        if (app->net.running)
        {
            net_service_lock(&app->net_service);
        }
        net_shown(app, app->net.running ? &app->net_service.access : nullptr, share_link_status(app), &shown->net);
        if (app->net.running)
        {
            net_service_unlock(&app->net_service);
        }
        uint16_t port = net_listen_failed_port(app);
        net_window_off_text(&app->strings, port != 0, port, shown->off, sizeof(shown->off));
        view->net = &shown->net;
        view->off = shown->off;
    }
    if (app->web.pairing && app->pair.window.panel)
    {
        const NetShareLinkStatus* link = share_link_status(app);
        bool unreadable = link != nullptr && !link->trust_readable;
        if (app->net.running)
        {
            net_service_lock(&app->net_service);
            unreadable = !app->net_service.access.paired.readable;
            net_service_unlock(&app->net_service);
        }
        pair_window_state(&shown->pair, &app->strings, link, app->net.running, net_enabled_now(app), app->net.port,
                          net_internet_now(app), unreadable);
        net_window_off_text(&app->strings, net_enabled_now(app), app->net.port, shown->pair_off, sizeof(shown->pair_off));
        view->window = &app->pair.window;
        view->pairing = &app->pair.pairing;
        view->pair = &shown->pair;
        view->pair_off = shown->pair_off;
    }
}

static void apply_devices(App* app, const NetWindowAction* action)
{
    if (!action->set_grants && !action->forget && !action->connect && !action->disconnect && !action->disconnect_link)
    {
        return;
    }
    NetShareLink* link = net_share_link_started(&app->share.link) ? &app->share.link : nullptr;
    if (app->net.running)
    {
        net_service_lock(&app->net_service);
    }
    net_window_apply(action, &app->settings, app->net.running ? &app->net_service.access : nullptr, link, &app->share.status);
    if (app->net.running)
    {
        net_service_unlock(&app->net_service);
    }
    if (action->connect && link != nullptr)
    {
        share_connect_paired(app, action->key);
    }
}

static void apply_pair(App* app, WebNetworkAction* action)
{
    PairWindow* window = &app->pair.window;
    Pairing* pairing = &app->pair.pairing;
    if (!app->web.pairing || !window->panel)
    {
        return;
    }
    if (action->generate_code)
    {
        window->mode = PairMode::code;
    }
    if (action->typed)
    {
        std::snprintf(window->typed, sizeof(window->typed), "%s", action->code.c_str());
    }
    if (action->pair.press == PairWindowPress::pair)
    {
        window->enter_selected = action->enter_code;
    }
    if (action->pair.press == PairWindowPress::submit && !net_pair_code_valid(window->typed))
    {
        action->pair.press = PairWindowPress::none;
    }
    const NetPairOffer* offer = &pairing->offer;
    if (window->mode == PairMode::code && action->pair.press == PairWindowPress::none && app->net.running && !offer->request &&
        !offer->done && !offer->shown && pairing->shown_gone == NetPairNotice::none)
    {
        action->pair.press = PairWindowPress::show;   // as the window does while it is on GENERATE A CODE
    }
    action->pair.mode = window->mode;
    pair_apply(app, &action->pair);
}

// --- INPUT ------------------------------------------------------------------------

bool app_web_input_up(const App* app)
{
    return page_is(app, WEB_PAGE_INPUT_INTERFACE) || page_is(app, WEB_PAGE_INPUT_HOTKEYS) || page_is(app, WEB_PAGE_INPUT_DEVICES);
}

static void save_input_changes(App* app)
{
    const InputWindow* window = &app->input_state.input_window;
    if (!window->open && !app->input_state.bind_capture.active)
    {
        save_input_window_changes(app);
    }
}

// --- The windows the page has in their place --------------------------------------

static const char* const SETTINGS_PAGE_IDS[] = {"general", "interface", "picture", "display", "latency", "sound", "network",
                                                 "network"};   // (STREAMING is about the tray: not in the browser)

void app_web_take_windows(App* app)
{
    if (!PICCOLO_BROWSER || app->web.shell.revisions[0] == 0)   // (an older page never asks for them)
    {
        return;
    }
    SettingsWindow* settings = &app->settings_state.settings_window;
    if (settings->open)
    {
        settings->open = false;
        go_to(app, SETTINGS_PAGE_IDS[static_cast<size_t>(settings->page)]);
    }
    if (app->input_state.input_window.open)
    {
        // GENERAL and OVERLAY are one page there.
        static const char* const INPUT_PAGE_IDS[INPUT_WINDOW_PAGES] = {"input", WEB_PAGE_INPUT_INTERFACE, WEB_PAGE_INPUT_HOTKEYS,
                                                                       "input", WEB_PAGE_INPUT_DEVICES};   // (INPUT_TAB_*)
        int tab = app->input_state.input_window.open_tab;
        app->input_state.input_window.open = false;
        app->input_state.input_window.open_tab = -1;
        go_to(app, INPUT_PAGE_IDS[tab >= 0 && tab < INPUT_WINDOW_PAGES ? tab : 0]);
    }
    if (app->settings_state.core_options_manager)
    {
        app->settings_state.core_options_manager = false;
        go_to(app, "core_options");
    }
    if (app->debug.about_window.open)
    {
        app->debug.about_window.open = false;
        go_to(app, "about");
    }
    if (app->debug.help_window.open)
    {
        app->debug.help_window.open = false;
        go_to(app, "help");
    }
    // PAIR, from the menu or because a device asked. (While a request waits
    // the process opens its window each frame: the page is asked once.)
    PairWindow* pair = &app->pair.window;
    if (pair->open)
    {
        pair->open = false;
        pair->panel = true;
        if (!app->web.pairing || !page_is(app, WEB_PAGE_PAIR))
        {
            go_to(app, WEB_PAGE_PAIR);
            std::snprintf(app->web.shell.page, sizeof(app->web.shell.page), "%s", WEB_PAGE_PAIR);   // until the page says so
            app->web.pairing = true;
        }
    }
}

// --- The questions ----------------------------------------------------------------

static const char* const ASK_SAFE_START = "safe_start";
static const char* const ASK_SETTINGS = "settings_error";
static const char* const ASK_SHADER = "shader_check";
static const char* const ASK_TEXT = "text_input";
static const char* const ASK_SAVE = "newer_save";       // the two saves, then
static const char* const ASK_REPLACE = "replace_save";   // which one goes

static const SafeStartChoice SAFE_START_ANSWERS[] = {SafeStartChoice::stored, SafeStartChoice::defaults,
                                                     SafeStartChoice::delete_stored, SafeStartChoice::cancel};

// The one on top, with its window's words.
void app_web_question(App* app, const UiView* view)
{
    if (!PICCOLO_BROWSER)
    {
        return;
    }
    const Localization* strings = &app->strings;
    WebQuestion* question = &app->web.question;
    *question = WebQuestion{};
    if (view->text_input_shown)
    {
        question->id = std::string(ASK_TEXT) + std::to_string(view->text_input.serial);
        question->title = piccolo_text(strings, Str::text_input_title);
        question->text.push_back(view->text_input.prompt);
        question->buttons.push_back(piccolo_text(strings, Str::text_input_ok));
        question->buttons.push_back(piccolo_text(strings, Str::text_input_cancel));
        question->closed = 1;
        question->input = true;
        question->digits = view->text_input.digits_only;
        question->max_length = view->text_input.max_characters;
        question->initial = view->text_input.initial;
    }
    else if (view->shader_check_shown)
    {
        question->id = ASK_SHADER;
        question->title = view->shader_check_text.title;
        char line[256] = {};
        std::snprintf(line, sizeof(line), piccolo_text(strings, Str::shader_slow_text), view->shader_check_measured_fps,
                      view->shader_check_target_fps);
        question->text.push_back(view->shader_check_preset + " " + line);
        question->text.push_back(view->shader_check_text.question);
        uint64_t spent = view->shader_check_now_ms - view->shader_check_asked_ms;
        uint64_t left = spent < SHADER_CHECK_ANSWER_MS ? (SHADER_CHECK_ANSWER_MS - spent + 999) / 1000 : 0;
        std::snprintf(line, sizeof(line), piccolo_text(strings, Str::shader_slow_revert_n), static_cast<int>(left));
        question->buttons.push_back(view->shader_check_text.keep);
        question->buttons.push_back(line);
        question->closed = 1;
    }
    else if (view->settings_error_shown)
    {
        question->id = ASK_SETTINGS;
        question->title = piccolo_text(strings, Str::settings_error_title);
        question->text.push_back(piccolo_text(strings, Str::settings_error_text));
        question->text.push_back(view->settings_error.files);
        question->text.push_back(piccolo_text(strings, Str::settings_error_defaults));
        question->buttons.push_back(piccolo_text(strings, Str::settings_error_ok));
    }
    else if (view->safe_start_shown)
    {
        question->id = ASK_SAFE_START;
        question->title = piccolo_text(strings, Str::safe_start_title);
        question->text.push_back(std::string(view->safe_start.core) + " " + piccolo_text(strings, Str::safe_start_crashed));
        if (view->safe_start.options_changed)
        {
            question->text.push_back(piccolo_text(strings, Str::safe_start_after_options));
        }
        question->text.push_back(piccolo_text(strings, Str::safe_start_question));
        question->buttons.push_back(piccolo_text(strings, Str::safe_start_stored));
        question->buttons.push_back(piccolo_text(strings, Str::safe_start_defaults));
        question->buttons.push_back(piccolo_text(strings, Str::safe_start_delete));
        question->buttons.push_back(piccolo_text(strings, Str::safe_start_cancel));
        question->closed = 3;
    }
    else if (view->save_file_shown && app->save_file.asking)
    {
        // The cards' lines, a button for each, and CANCEL.
        bool replace = app->save_file.page == SaveFilePage::replace;
        question->id = replace ? ASK_REPLACE : ASK_SAVE;
        question->title = view->save_file.title;
        for (size_t i = 0; i < view->save_file.cards.size(); i++)
        {
            const SaveFileCard* card = &view->save_file.cards[i];
            question->text.push_back(card->name + " · " + card->when + (card->from.empty() ? "" : " · " + card->from));
            question->buttons.push_back(replace ? card->buttons[0].label + " " + card->name : card->buttons[0].label);
        }
        question->closed = static_cast<int32_t>(question->buttons.size());
        question->buttons.push_back(piccolo_text(strings, Str::safe_start_cancel));
    }
}

// The answer, as its window would have given it (the window isn't drawn: ui_draw).
static void answer_question(App* app, UiActions* actions)
{
    const WebAnswer* answer = &app->web.answer;
    // (Its time is the window's to count.)
    if (shader_check_asking(app) && SDL_GetTicks() - app->shaders.check_asked_ms >= SHADER_CHECK_ANSWER_MS)
    {
        actions->shader_check = ShaderCheckChoice::revert;
    }
    if (answer->id == ASK_SAFE_START)
    {
        actions->safe_start.choice = SAFE_START_ANSWERS[answer->button];
    }
    else if (answer->id == ASK_SAVE || answer->id == ASK_REPLACE)
    {
        uint32_t card = static_cast<uint32_t>(answer->button);
        bool cancel = card >= (answer->id == ASK_SAVE ? 2u : SAVE_FILES_COUNT);
        actions->save_file.pressed = !cancel;
        actions->save_file.card = card;
        actions->save_file.button = 0;
        actions->save_file.close = cancel;
    }
    else if (answer->id == ASK_SETTINGS)
    {
        actions->settings_error.ok = true;
    }
    else if (answer->id == ASK_SHADER)
    {
        actions->shader_check = answer->button == 0 ? ShaderCheckChoice::keep : ShaderCheckChoice::revert;
    }
    else if (!answer->id.empty() && text_input_pending(app))
    {
        TextInputWindow* window = &app->game.text_input_window;
        std::snprintf(window->buffer, sizeof(window->buffer), "%s", answer->text.c_str());
        actions->text_input.choice = answer->button == 0 ? TextInputChoice::ok : TextInputChoice::cancel;
    }
    app->web.answer = WebAnswer{};
}

void app_web_press(App* app, UiActions* actions)
{
    if (!PICCOLO_BROWSER)
    {
        return;
    }
    answer_question(app, actions);
    const WebQuickAction* web = &app->web.quick;
    if (app->modes.quick_menu.page_draws && (web->press != QuickMenuPress::none || web->slot_picked))
    {
        actions->quick.press = web->press;
        actions->quick.slot_picked = web->slot_picked;
    }
    app->web.quick = WebQuickAction{};
}

// The page's #join= link, given after its join panel's Join opened the game
// (web/page/piccolo-page.js): held until that game's start is over (the
// pending start, SAFE START), then joined with the game that runs
// (app_join_link_running: no second JOIN to press, no restart). No game
// running by then (it didn't start): the link is dropped, nothing connects.
// A link that doesn't parse goes to the links, which say so.
static void follow_join(App* app)
{
    WebShell* shell = &app->web.shell;
    if (shell->join_link.empty() || app->game.has_pending_start || app->devices.waiting || app_start_asks(app))
    {
        return;
    }
    NetGuestLink guest;
    char beacon[NET_GUEST_MAX_BEACON] = {};
    if (!game_running(app))
    {
        SDL_Log("Join: the page's game isn't running: the link is dropped");
    }
    else if (net_guest_link_parse(shell->join_link.c_str(), &guest, beacon, sizeof(beacon)))
    {
        app_join_link_running(app, &guest, beacon);
        net_guest_link_wipe(&guest);
    }
    else
    {
        app_links_push(&app->links, shell->join_link.c_str());
    }
    // The token held nowhere else.
    shell->join_link.assign(shell->join_link.size(), '\0');
    shell->join_link.clear();
}

// The page's ?invite (the home page's TRY NOW: piccoletto beside it joins
// as a guest, and a phone can scan the link's QR to join as the other).
// Once the game runs: the network on for this run (nothing saved), a link
// with two players and no spectators, its guests beside port 1; the page
// reads the link and its QR when they show (WebShell::invite_link, invite_qr).
static void follow_invite(App* app)
{
    WebShell* shell = &app->web.shell;
    GuestSession* session = &app->guest.session;
    bool shown = netplay_room_has_link(session);
    if (shown && app->web.invite_qr.empty() && app->guest.beside)
    {
        link_qr(&app->modes.quick_menu.link_qr, session, &app->web.invite_qr);
    }
    shell->invite_link = shown ? session->link_text : "";
    shell->invite_qr = shown ? app->web.invite_qr.c_str() : "";
    if (!shell->invite || !game_running(app) || session->live)
    {
        return;
    }
    if (!net_enabled_now(app))
    {
        net_enable_for_session(app);
    }
    if (!net_internet_now(app))
    {
        net_internet_for_session(app);
    }
    if (!app->net.running)
    {
        return;   // the network starts in this frame's net_update: the next one
    }
    NetplayRoomState state;
    netplay_room_fill(app, &state);
    if (!state.network || !state.game || !state.internet)
    {
        return;
    }
    guest_prepare(app);
    // A stream for the friend who gets the link, not on the public list. (Not saved: the room's options stay as picked.)
    guest_session_set_seats(session, nullptr, 2, 0);
    session->mode = GuestSessionMode::stream;
    session->want_public = false;
    app->guest.beside = true;
    NetplayRoomAction action;
    action.press = NetplayRoomPress::create;
    guest_apply(app, &action);
    app->guest.beside = session->live;   // (not made: no later room's guests on port 1)
    session->copy_when_ready = false;   // the page takes it, not the clipboard
    shell->invite = false;
    SDL_Log("Guest link: made for the page's invite");
}

void app_web_update(App* app)
{
    uint64_t now = SDL_GetTicks();
    if (PICCOLO_BROWSER)
    {
        follow_invite(app);
        follow_join(app);
    }
    if (!PICCOLO_BROWSER || !web_shell_busy(&app->web.shell, now))
    {
        return;
    }
    settings_rewind_notes(app);
    follow_pair_page(app);
    // The beacon's word is under the network lock: asked only when the
    // documents are about to be written again.
    if (now >= app->web.shell.next_ms)
    {
        app->web.beacon = NetBeaconStatus::off;
        if (app->net.running)
        {
            net_service_lock(&app->net_service);
            app->web.beacon = net_access_internet_status(&app->net_service.access);
            net_service_unlock(&app->net_service);
        }
    }
    WebShellView view;
    view.settings = &app->settings;
    view.strings = &app->strings;
    view.scope = &app->settings_state.scope;
    view.core_name = game_running(app) ? app->game.core_name : "";
    view.game_name = game_running(app) ? app->game.game_name : "";
    view.rewind_note = app->settings_state.rewind_note;
    view.rewind_memory = app->settings_state.rewind_memory;
    view.rewind_can_measure = rewind_measure_possible(app);
    char run_ahead[UI_NOTE_MAX] = {};
    char audio_latency[UI_NOTE_MAX] = {};
    settings_run_ahead_note(app, run_ahead, sizeof(run_ahead));
    settings_audio_latency_note(app, audio_latency, sizeof(audio_latency));
    view.run_ahead_note = run_ahead;
    view.audio_latency_note = audio_latency;
    view.ui_size = &app->ui_size_labels;
    if (app->shell.api == GpuApi::vulkan && !app->shaders.library.loaded)
    {
        view.shader_note = piccolo_text(&app->strings, Str::shader_unavailable);
    }
    view.audio_devices = &app->settings_state.audio_devices;
    view.themes = &app->files.themes;
    view.theme = &app->settings_state.settings_window.theme;
    view.device_id = app->net.fingerprint[0] != '\0' ? app->net.fingerprint : "-";
    view.beacon_status = piccolo_text(&app->strings, net_window_beacon_text(app->web.beacon));

    QuickMenuState quick_state;
    WebQuickView quick;
    quick.menu = &app->modes.quick_menu;
    quick.state = &quick_state;
    quick.running = game_running(app);
    quick.on_top = quick_menu_up(app);
    if (quick.running)
    {
        app_quick_menu_state(app, &quick_state);
        quick_state.params = shader_preset_params(app);
    }
    quick_state.strings = &app->strings;
    CoreOptionsUiState options;
    core_options_state(app, &options);
    quick.options_ui = &app->settings_state.core_options_ui;
    quick.options = &options;
    quick.host = quick.running ? app->session.host : nullptr;
    quick.ports = quick.host != nullptr ? piccolo_settings_ports(&app->settings, quick.host->input_info.port_count) : 0;
    quick.hud.meter = &app->picture.fps_meter;
    quick.hud.target_fps = quick.host != nullptr ? core_session_target_fps(&app->session) : 0.0;
    quick.hud.statistics = piccolo_settings_statistics(&app->settings);
    FpsMeterCard hud_card;
    if (quick.running && quick.hud.statistics != PICCOLO_STATISTICS_OFF)
    {
        app_statistics_card(app, quick.hud.statistics, &hud_card);
        quick.hud.card = &hud_card;
    }
    view.quick = &quick;

    WebSystemView system;
    system.strings = &app->strings;
    system.settings = &app->settings;
    system.recents = &app->menus.recent_labels;
    system.saves_folder = app->paths.saves.c_str();
    system.states_folder = app->paths.states.c_str();
    system.screenshots_folder = app->paths.screenshots.c_str();
    system.version = PICCOLO_VERSION;
    app_help_keys(app, &system.help_keys);
    system.options_ui = &app->settings_state.core_options_ui;
    system.options = &options;
    view.system = &system;

    NetworkShown network_shown;
    WebNetworkView network;
    network_view(app, &network_shown, &network);
    view.network = &network;
    InputWindowState input_state;
    input_window_state(&input_state, &app->input, &app->input_state.input_sdl, &app->strings, &app->settings, app->game.core_name,
                       app->game.game_name, &app->files.layouts, now);
    WebInputView input;
    input.page = app->web.shell.page;
    input.state = &input_state;
    input.window = &app->input_state.input_window;
    input.capture = &app->input_state.bind_capture;
    view.input = &input;
    view.question = &app->web.question;
    view.go = app->web.go;
    view.go_page = app->web.go_page;

    RemoteShown remote;
    const QuickMenu* menu = quick.menu;
    if (quick.running && menu->open && menu->page_draws && menu->page == QuickMenuPage::remote)
    {
        remote_view(app, &remote, &quick.remote);
    }

    char page[sizeof(app->web.shell.page)] = {};
    std::snprintf(page, sizeof(page), "%s", app->web.shell.page);
    input.page = page;
    WebShellAction action;
    web_shell_run(&app->web.shell, &view, &app->settings, &app->settings_state.scope, &action);
    follow_quick_menu(app, &action.quick);
    apply_core_rows(app, &action.quick);
    apply_system(app, &action.system);
    apply_devices(app, &action.network.net);
    apply_pair(app, &action.network);
    input_window_apply(&app->input_state.input_window, &app->input_state.bind_capture, &action.input, &app->input, &app->settings, now);
    save_input_changes(app);
    if (!action.answer.id.empty())
    {
        app->web.answer = action.answer;
    }
    if (quick.remote.session != nullptr)
    {
        guest_apply(app, &action.quick.guest);
        // The page's COPY LINK copies it: from here a browser refuses, and the native card would open.
        app->guest.session.copy_when_ready = false;
    }
    quick.on_top = quick_menu_up(app);
    app->web.quick = action.quick;
    if (action.rewind_measure_again)
    {
        rewind_measure_start(app);
    }
    if (!action.save_theme_name.empty())
    {
        settings_save_theme(app, action.save_theme_name.c_str());
    }
    if (std::strcmp(page, app->web.shell.page) == 0)   // (another page: what it shows is looked up in the next frame)
    {
        web_shell_write(&app->web.shell, &view, now);
    }
}
