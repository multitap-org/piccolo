// FILE TRANSFER and TOOLS > PAIR: what this device shares and says about
// itself, the connection both windows use, and their glue.

#include "app_share.h"

#include "app.h"

#include <cstddef>
#include <cstdio>
#include <string>

#include <SDL3/SDL.h>

#include "build_target.h"
#include "device_pick.h"
#include "host_fs.h"
#include "input_bindings.h"
#include "input_devices.h"
#include "net_build.h"
#include "net_caps_ui.h"
#include "net_service.h"
#include "net_share.h"
#include "net_share_engine.h"
#include "net_share_host.h"
#include "net_trust.h"
#include "pairing.h"
#include "share_browser.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "settings.h"

#include "app_files.h"
#include "app_net.h"
#include "app_ui_modes.h"

// --- This device, and the connection both windows use -----------------------

// What this piccolo shares with devices granted FILE TRANSFER (and lists
// on FILE TRANSFER's own side): the game folders, SAVES, STATES and
// SCREENSHOTS as the settings say now, and CONFIG, the settings folder
// without what belongs to this device (Andrés, 2026-11-25): the global
// settings, the recent games and this machine's own files (multitap-net
// refuses the identity, the paired devices and cache/ itself). No RECORDINGS
// folder yet: piccolo has none of its own.
void share_folder_paths(const App* app, NetShareFolderPaths* paths)
{
    *paths = {};
    piccolo_settings_game_folders(&app->settings, &paths->games);
    paths->saves = folder_setting(app, PICCOLO_PATH_SAVES, app->paths.saves);
    paths->states = folder_setting(app, PICCOLO_PATH_STATES, app->paths.states);
    paths->screenshots = folder_setting(app, PICCOLO_PATH_SCREENSHOTS, app->paths.screenshots);
    paths->config = app->paths.settings;
    paths->config_refused = {"piccolo.cfg",        "recent.cfg",      "last_used.cfg",   "imgui.ini",   "continue.cfg",
                             "audio_latency.cfg",  "build_proof.cfg", "build_proof.cfg.sig", "running.cfg",
                             "frame_delay.cfg"};
    // The default screenshots folder is made by the first screenshot; made
    // here too, so SCREENSHOTS is offered (and can receive) before that, like
    // SAVES and STATES. A folder of the user's that isn't there (a drive not
    // mounted) is left alone and not offered.
    if (paths->screenshots == app->paths.screenshots && !paths->screenshots.empty())
    {
        host_fs_make_directories(paths->screenshots.c_str());
    }
}

// This device as its hello tells it (net_pairing.h): its name (read again
// each time: SETTINGS may have changed it), piccolo, what it offers and
// uses, and its build proof when this is a signed release (net_build.h; only
// tags are signed). A proof not kept yet is fetched on a thread of its own
// and used from the next launch.
const NetDeviceInfo* net_device_info(App* app)
{
    NetDeviceInfo* info = &app->share.net_info;
    std::snprintf(info->name, sizeof(info->name), "%s", settings_get_text(&app->settings, PICCOLO_NET_NAME));
    info->kind = NetAppKind::piccolo;
    info->offers = net_caps_ui_kind_offers(NetAppKind::piccolo);
    info->uses = net_caps_ui_kind_uses(NetAppKind::piccolo);
    NetBuildIdentity build;
    // (In the browser the page may still be hashing the program: asked again next time.)
    if (!app->share.net_proof_tried && !app->paths.settings.empty() && net_build_find_program("piccolo", &build))
    {
        app->share.net_proof_tried = true;
        build.app = "piccolo";
        build.version = PICCOLO_VERSION;
        build.target = build_target();   // as the release names its assets
        if (!net_build_proof_load(&build, app->paths.settings.c_str(), false, info))
        {
            net_build_proof_fetch_later(&build, app->paths.settings.c_str());
        }
        SDL_Log("Network: this build is %s", info->record_size > 0 ? "signed" : "unsigned");
    }
    return info;
}

// SHARE's connection to other piccolos, started on first use (TOOLS > SHARE
// and TOOLS > PAIR use the same one).
bool start_share_link(App* app)
{
    if (!net_share_link_started(&app->share.link) && net_prepare(app))
    {
        std::string devices_path = app->paths.settings + "/net_devices.cfg";
        net_share_link_start(&app->share.link, &app->net.identity, net_device_info(app), devices_path.c_str());
    }
    return net_share_link_started(&app->share.link);
}

// --- TOOLS > PAIR and pairing requests --------------------------------------

// TOOLS > PAIR, before drawing: the connection's status, which SHARE reads
// itself while open (pair_window.h).
void pair_update(App* app)
{
    if (net_share_link_started(&app->share.link) && app->share.pair_window.open && !app->share.file_manager_window.open)
    {
        net_share_link_status(&app->share.link, &app->share.status);
    }
}

// TOOLS > PAIR...: what was pressed. PAIR A DEVICE on FILE TRANSFER's
// connection; GENERATE PAIRING CODE (and a device's request) on the
// NetAccess, so under the network lock (the network thread waits meanwhile).
void pair_apply(App* app, const PairWindowAction* action)
{
    pair_window_apply_device(&app->share.pair_window, &app->share.pairing, action, &app->share.link, &app->share.status,
                             settings_get_text(&app->settings, PICCOLO_NET_BEACON), app->share.file_manager_window.open);
    if (app->net.running)
    {
        net_service_lock(&app->net_service);
        pair_window_apply_code(&app->share.pair_window, &app->share.pairing, action, &app->net_service.access);
        net_service_unlock(&app->net_service);
    }
    else
    {
        pair_window_apply_code(&app->share.pair_window, &app->share.pairing, action, nullptr);
    }
}

// TOOLS > PAIR...'s waiting steps, every frame (also closed: a request in
// the game waits as a card): 5 minutes at most (pair_window.h). Our own
// code's wait and a request are the NetAccess's, so under the network lock.
void pair_expire(App* app)
{
    uint64_t now_ms = SDL_GetTicks();
    // (The lock only when a NetAccess step waits: not taken every frame for nothing.)
    if (app->net.running && (app->share.pairing.request.active || app->share.pairing.shown.active))
    {
        net_service_lock(&app->net_service);
        pair_window_expire(&app->share.pair_window, &app->share.pairing, &app->share.link, &app->net_service.access, now_ms);
        net_service_unlock(&app->net_service);
    }
    else
    {
        pair_window_expire(&app->share.pair_window, &app->share.pairing, &app->share.link, nullptr, now_ms);
    }
}

// A pairing request shows as a card, not its window (testing round 1): the
// player is in the game with no window over it (pair_window.h).
bool pair_request_in_game(const App* app)
{
    return game_has_keyboard(app) && !app->share.pair_window.open && !app->guest.guest_window.open;
}

// START held on any controller, for the pairing request's card: REMAP on a
// gamepad (START by default, as HOLD START TO REMAP), the keyboard player's
// START (Enter by default: the keyboard has no REMAP key).
bool pair_accept_held(const App* app)
{
    for (size_t i = 0; i < app->input.controllers.size(); i++)
    {
        uint32_t controller = static_cast<uint32_t>(i);
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[i].device_id);
        if (device == nullptr)
        {
            continue;
        }
        InputAction action = device->kind == InputDeviceKind::keyboard ? InputAction::pad_start : InputAction::hotkey_remap;
        if (input_controller_action_held(&app->input, controller, action))
        {
            return true;
        }
    }
    return false;
}

// --- FILE MANAGER -----------------------------------------------------------

// What the shared folders are now, as one text (a change of it is SETTINGS
// changing them).
static std::string folders_key(const NetShareFolderPaths* paths)
{
    std::string key = paths->saves + "\n" + paths->states + "\n" + paths->screenshots;
    for (size_t i = 0; i < paths->games.size(); i++)
    {
        key += "\n" + paths->games[i];
    }
    return key;
}

// Our shared folders handed to whoever uses them: the browser's listings, the
// connection (where gets land, what puts send) and the changes' thread.
static void set_folders(App* app, const NetShareFolderPaths* paths)
{
    net_share_set_folders(&app->share.folders, paths);
    share_local_ops_set_folders(&app->share.local_ops, &app->share.folders);
    if (net_share_link_started(&app->share.link))
    {
        net_share_link_set_folders(&app->share.link, paths);
    }
    app->share.folders_key = folders_key(paths);
    app->share.folders_revision = app->settings.revision;
}

void open_file_manager_window(App* app)
{
    share_local_ops_start(&app->share.local_ops);
    if (start_share_link(app))
    {
        // The paired piccolos' ONLINE / OFFLINE is asked through BEACON SERVER.
        net_share_link_set_beacon(&app->share.link, settings_get_text(&app->settings, PICCOLO_NET_BEACON));
    }
    NetShareFolderPaths paths;
    share_folder_paths(app, &paths);
    set_folders(app, &paths);
    bool connected = app->share.status.state == NetShareLinkState::ready && (app->share.status.caps & NET_CAP_SHARE) != 0;
    file_manager_window_open(&app->share.file_manager_window, &app->share.browser, connected);
}

// The changes' thread ends (what runs is finished first): at exit.
void stop_file_manager(App* app)
{
    share_local_ops_stop(&app->share.local_ops);
}

// What a copy or change that didn't go well says on the bottom line.
static Str share_done_text(NetShareStatus status)
{
    switch (status)
    {
    case NetShareStatus::exists:
        return Str::share_done_exists;
    case NetShareStatus::same:
        return Str::share_done_same;
    case NetShareStatus::no_space:
        return Str::share_done_no_space;
    case NetShareStatus::mismatch:
        return Str::share_done_mismatch;
    case NetShareStatus::refused:
    case NetShareStatus::not_found:
        return Str::share_done_refused;
    case NetShareStatus::busy:
        return Str::share_done_busy;
    default:
        return Str::share_done_failed;
    }
}

static std::string done_message(const App* app, NetShareStatus status, bool remove, const std::string* path)
{
    Str text = share_done_text(status);
    if (remove && status == NetShareStatus::refused)
    {
        text = Str::fm_done_not_empty;   // a folder with something in it, most likely
    }
    else if (status == NetShareStatus::busy)
    {
        text = Str::fm_done_busy;
    }
    return std::string(piccolo_text(&app->strings, text)) + ": " + *path;
}

// SETTINGS changed the shared folders while FILE MANAGER is open: everyone
// gets the new ones, and the panes on this piccolo go back to the top.
static void follow_folders(App* app)
{
    if (app->settings.revision == app->share.folders_revision)
    {
        return;
    }
    NetShareFolderPaths paths;
    share_folder_paths(app, &paths);
    std::string before = app->share.folders_key;
    set_folders(app, &paths);
    if (app->share.folders_key != before)
    {
        share_browser_folders_changed(&app->share.browser);
    }
}

// A copy ended (`to_remote`: its direction; `here`: both ends on this
// piccolo): the panes, a conflict to ask about, a MOVE's original to delete,
// or what went wrong.
static void copy_ended(App* app, bool to_remote, bool here, const std::string* from, const std::string* to,
                       uint64_t size, uint64_t mtime, NetShareStatus status)
{
    ShareBrowser* browser = &app->share.browser;
    bool move = share_browser_is_move(browser, to_remote, from, to);
    std::vector<ShareOp> ops;
    std::vector<ShareCopy> none;
    share_browser_move_ended(browser, to_remote, from, to, status, &ops);
    file_manager_window_dispatch(browser, &ops, &none, &app->share.local_ops, &app->share.link);
    if (status == NetShareStatus::ok)
    {
        share_browser_copy_done(browser);
        return;
    }
    if (status == NetShareStatus::exists)
    {
        // Another file with that name there: asks whether to replace it (a
        // MOVE stays one: REPLACE starts it again).
        ShareCopy conflict;
        conflict.to_remote = to_remote;
        conflict.here = here;
        conflict.move = move;
        conflict.from = *from;
        conflict.to = *to;
        conflict.size = size;
        conflict.mtime = mtime;
        share_browser_add_conflict(browser, &conflict);
        return;
    }
    std::string message = done_message(app, status, false, to_remote ? from : to);
    share_browser_set_message(browser, &message);
}

// The changes' thread: our files a copy uses go in (they aren't renamed or
// deleted meanwhile), what ended comes out.
static void follow_local_ops(App* app)
{
    ShareBrowser* browser = &app->share.browser;
    std::vector<std::string> host_busy;
    if (net_share_link_started(&app->share.link))
    {
        net_share_link_busy_paths(&app->share.link, &app->share.busy);
    }
    else
    {
        app->share.busy.clear();
    }
    if (app->net.running)
    {
        net_service_lock(&app->net_service);
        net_share_host_busy_paths(&app->net_service.share, &host_busy);
        net_service_unlock(&app->net_service);
        app->share.busy.insert(app->share.busy.end(), host_busy.begin(), host_busy.end());
    }
    share_local_ops_set_busy(&app->share.local_ops, &app->share.busy);

    share_local_ops_take_done(&app->share.local_ops, &app->share.local_done);
    for (size_t i = 0; i < app->share.local_done.size(); i++)
    {
        const LocalOpDone* done = &app->share.local_done[i];
        const LocalOp* op = &done->op;
        // A copy between the two panes here, or a MOVE's rename: which way it went.
        bool to_remote = true;
        bool move = share_browser_is_move(browser, true, &op->path, &op->to);
        if (!move && share_browser_is_move(browser, false, &op->path, &op->to))
        {
            move = true;
            to_remote = false;
        }
        if (op->kind == LocalOpKind::rename && move && done->status == NetShareStatus::failed)
        {
            // Another disk: the MOVE copies, then deletes once the copy is there.
            share_local_ops_queue(&app->share.local_ops, LocalOpKind::copy, op->path.c_str(), op->to.c_str(), false);
            continue;
        }
        if (op->kind == LocalOpKind::copy || move)
        {
            uint64_t size = 0;
            uint64_t mtime = 0;
            copy_ended(app, to_remote, true, &op->path, &op->to, size, mtime, done->status);
            continue;
        }
        std::string message = done_message(app, done->status, op->kind == LocalOpKind::remove, &op->path);
        share_browser_op_done(browser, done->status, &message);
    }
}

// The rate of the copy shown (`id`: a new one starts it over), over about a second.
static uint32_t line_rate(App* app, uint32_t id, uint64_t done)
{
    uint64_t now = SDL_GetTicks();
    if (id != app->share.rate_id)
    {
        app->share.rate_id = id;
        app->share.rate_done = done;
        app->share.rate_ticks = now;
        app->share.rate_kbps = 0;
    }
    else if (now - app->share.rate_ticks >= 1000)
    {
        uint64_t bytes = done - app->share.rate_done;
        app->share.rate_kbps = static_cast<uint32_t>(bytes * 8 / (now - app->share.rate_ticks));
        app->share.rate_done = done;
        app->share.rate_ticks = now;
    }
    return app->share.rate_kbps;
}

// A copy between two folders here, on the bottom line (the connection's own
// copy, when one runs too, takes the line after this).
static void local_line(App* app, ShareTransferLine* line)
{
    LocalOp op;
    uint64_t done = 0;
    uint64_t size = 0;
    if (!share_local_ops_copying(&app->share.local_ops, &op, &done, &size))
    {
        return;
    }
    line->active = true;
    line->local = true;
    size_t slash = op.path.rfind('/');
    line->name = slash == std::string::npos ? op.path : op.path.substr(slash + 1);
    line->done = done;
    line->size = size;
    line->rate_kbps = line_rate(app, 0x80000000u | op.id, done);   // (apart from the connection's ids)
}

// FILE MANAGER, once per loop while the window is open, before drawing: the
// folders, the changes' thread and the connection's answers go to the
// browser (the window's clicks go out in file_manager_window_apply, after
// drawing).
void share_update(App* app, ShareTransferLine* line)
{
    const FileManagerWindow* window = &app->share.file_manager_window;
    ShareBrowser* browser = &app->share.browser;
    NetShareLink* link = &app->share.link;
    follow_folders(app);
    follow_local_ops(app);
    *line = ShareTransferLine();
    line->local_busy = !share_local_ops_idle(&app->share.local_ops);
    local_line(app, line);
    if (!net_share_link_started(link))
    {
        return;
    }
    if (window->open)
    {
        net_share_link_status(link, &app->share.status);
    }
    bool connected = app->share.status.state == NetShareLinkState::ready &&
                     (app->share.status.caps & NET_CAP_SHARE) != 0;
    if (connected != app->share.connected)
    {
        app->share.connected = connected;
        if (!browser->right_here)
        {
            share_browser_reset_remote(browser);   // a new piccolo, or none: its side starts over
        }
    }
    std::string path;
    if (connected && share_browser_remote_wants_list(browser, window->open, &path))
    {
        net_share_link_list(link, path.c_str());
    }
    NetShareStatus status = NetShareStatus::ok;
    std::vector<NetShareEntry> entries;
    if (connected && net_share_link_listing(link, &path, &status, &entries))
    {
        share_browser_set_remote_list(browser, path.c_str(), status, &entries);
    }
    net_share_link_take_done(link, &app->share.done);
    for (size_t i = 0; i < app->share.done.size(); i++)
    {
        const NetShareClientCopy* copy = &app->share.done[i].copy;
        const std::string* from = copy->to_remote ? &copy->local : &copy->remote;
        const std::string* to = copy->to_remote ? &copy->remote : &copy->local;
        copy_ended(app, copy->to_remote, false, from, to, copy->size, copy->mtime, app->share.done[i].status);
    }
    net_share_link_take_ops_done(link, &app->share.ops_done);
    for (size_t i = 0; i < app->share.ops_done.size(); i++)
    {
        const NetShareClientOpDone* done = &app->share.ops_done[i];
        std::string message = done_message(app, done->status, done->op.kind == NetShareOpKind::remove, &done->op.path);
        share_browser_op_done(browser, done->status, &message);
    }

    // The bottom line, with the rate over about a second.
    NetShareProgress progress;
    NetShareClientCopy copy;
    uint32_t queued = 0;
    net_share_link_progress(link, &progress, &copy, &queued);
    if (progress.role != NetShareRole::none)
    {
        line->active = true;
        line->local = false;
        line->rate_kbps = line_rate(app, progress.id, progress.done);
        size_t slash = copy.remote.rfind('/');
        line->name = slash == std::string::npos ? copy.remote : copy.remote.substr(slash + 1);
        line->sending = copy.to_remote;
        line->done = progress.done;
        line->size = progress.size;
        line->queued = queued;
    }
}

// SHARE's PAIR: pairing lives in TOOLS > PAIR... only: it opens on PAIR A
// DEVICE with that piccolo (or ENTER A CODE) and starts at once (unless the
// window is in the middle of something else). Once paired and closed, SHARE
// stays connected.
void share_pair(App* app, bool internet)
{
    pair_window_open(&app->share.pair_window, &app->share.pairing, nullptr);
    if (app->share.pair_window.mode != PairMode::device || app->share.pairing.phase != PairDevicePhase::list)
    {
        return;
    }
    app->share.pair_window.selected =
        internet ? -1 : device_pick_found_row(&app->share.status, &app->share.file_manager_window.pick);
    app->share.pair_window.enter_selected = internet;
    PairWindowAction pair_action = {};
    pair_action.press = PairWindowPress::pair;
    pair_action.mode = PairMode::device;
    pair_apply(app, &pair_action);
}
