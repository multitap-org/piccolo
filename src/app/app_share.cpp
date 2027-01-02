// FILE MANAGER and TOOLS > PAIR: what this device shares and says about
// itself, the connection both windows use, and FILE MANAGER's glue.

#include "app_share.h"

#include "app.h"

#include <cstddef>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "core_catalog.h"
#include "device_address.h"
#include "device_pick.h"
#include "device_saves.h"
#include "host_fs.h"
#include "net_device_info.h"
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

#include "app_devices.h"
#include "app_files.h"
#include "app_game.h"
#include "app_net.h"
#include "app_pair.h"

// --- This device, and the connection both windows use -----------------------

// What this piccolo shares with devices granted FILE TRANSFER (and lists
// on FILE MANAGER's own side): the game folders, SAVES, STATES and
// SCREENSHOTS as the settings say now, and CONFIG, the settings folder
// without what belongs to this device (Andrés, 2026-11-25): the global
// settings, the recent games, whose save each one is (another device's record
// would send games to other saves) and this machine's own files (multitap-net
// refuses the identity, the paired devices and cache/ itself). No RECORDINGS
// folder yet: piccolo has none of its own.
void share_folder_paths(const App* app, NetShareFolderPaths* paths)
{
    *paths = {};
    piccolo_settings_game_folders(&app->settings, &paths->games);
    paths->saves = folder_setting(app, PICCOLO_PATH_SAVES, &app->paths.saves);
    paths->states = folder_setting(app, PICCOLO_PATH_STATES, &app->paths.states);
    paths->screenshots = folder_setting(app, PICCOLO_PATH_SCREENSHOTS, &app->paths.screenshots);
    paths->config = app->paths.settings;
    paths->config_refused = {"piccolo.cfg",        "recent.cfg",      "last_used.cfg",   "imgui.ini",   "continue.cfg",
                             "audio_latency.cfg",  "build_proof.cfg", "build_proof.cfg.sig", "running.cfg",
                             "frame_delay.cfg",    DEVICE_SAVES_FILE,     SAVE_FILES_RECORD};
    // The settings hold the identity and the pairings; the cores and the
    // folder with it all are found by path too: nobody renames or deletes them,
    // even when they are inside a folder of games.
    paths->own_folders = {app->paths.root, app->paths.cores};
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
// tags are signed), all by frontends-common's net_device_info_fill.
const NetDeviceInfo* net_device_info(App* app)
{
    NetDeviceInfo* info = &app->share.net_info;
    net_device_info_fill(info, settings_get_text(&app->settings, PICCOLO_NET_NAME), NetAppKind::piccolo,
                         net_app_kind_offers(NetAppKind::piccolo), net_app_kind_uses(NetAppKind::piccolo), PICCOLO_VERSION,
                         app->paths.settings.c_str(), &app->share.net_proof_tried);
    return info;
}

// FILE MANAGER's connection to other piccolos, started on first use (TOOLS > FILE MANAGER
// and TOOLS > PAIR use the same one).
bool start_share_link(App* app)
{
    if (!net_share_link_started(&app->share.link) && net_prepare(app))
    {
        std::string devices_path = app->paths.settings + "/" + NET_DEVICES_FILE;
        net_share_link_start(&app->share.link, &app->net.identity, net_device_info(app), devices_path.c_str());
    }
    return net_share_link_started(&app->share.link);
}

// Its status, or nullptr when it hasn't started.
const NetShareLinkStatus* share_link_status(const App* app)
{
    return net_share_link_started(&app->share.link) ? &app->share.status : nullptr;
}

// --- FILE MANAGER -----------------------------------------------------------

// What the shared folders are now, as one text: FILE MANAGER's panes and the
// network take them again when it changes (SETTINGS changed them).
std::string share_folders_key(const NetShareFolderPaths* paths)
{
    std::string key = paths->saves + "\n" + paths->states + "\n" + paths->screenshots + "\n" + paths->config;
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
    app->share.folders_key = share_folders_key(paths);
    app->share.folders_revision = app->settings.revision;
}

void open_file_manager_window(App* app)
{
    // LOAD's cores, as LOAD GAME reads them when it opens.
    app_scan_cores(app);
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

// CONNECT on a paired device. Its number is looked up now: the list may have
// changed since it was pressed.
void share_connect_paired(App* app, const uint8_t* key)
{
    NetShareLinkStatus status;
    net_share_link_status(&app->share.link, &status);
    for (size_t i = 0; i < status.paired_devices.size(); i++)
    {
        if (std::memcmp(status.paired_devices[i].key, key, NET_KEY_SIZE) == 0)
        {
            open_file_manager_window(app);
            net_share_link_connect_paired(&app->share.link, static_cast<uint32_t>(i));
        }
    }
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
    case NetShareStatus::timed_out:
        return Str::share_done_timed_out;   // nothing moved for NET_SHARE_IDLE_TIMEOUT; the part file stays
    default:
        return Str::share_done_failed;
    }
}

// Why a copy stopped, as either side said it (multitap-net's `why`);
// Str::count: nothing to add (none, or what the status already says).
static Str share_reason_text(NetShareReason reason, NetShareStatus status)
{
    switch (reason)
    {
        case NetShareReason::none:         return Str::count;
        case NetShareReason::other:        return Str::share_reason_other;
        case NetShareReason::read_failed:  return Str::share_reason_read_failed;
        case NetShareReason::write_failed: return Str::share_reason_write_failed;
        case NetShareReason::changed:      return Str::share_reason_changed;
        case NetShareReason::damaged:
            return status == NetShareStatus::mismatch ? Str::count : Str::share_reason_damaged;
        case NetShareReason::protocol:     return Str::share_reason_protocol;
        case NetShareReason::stalled:
            return status == NetShareStatus::timed_out ? Str::count : Str::share_reason_stalled;
        case NetShareReason::stopped:      return Str::share_reason_stopped;
    }
    return Str::share_reason_other;
}

static std::string done_message(const App* app, NetShareStatus status, bool remove, const std::string* path,
                                NetShareReason reason = NetShareReason::none)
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
    std::string message = std::string(piccolo_text(&app->strings, text)) + ": " + *path;
    Str why = share_reason_text(reason, status);
    if (why != Str::count)
    {
        message += " \xE2\x80\x94 ";   // " — "
        message += piccolo_text(&app->strings, why);
    }
    return message;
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
                       uint64_t size, uint64_t mtime, NetShareStatus status, NetShareReason reason)
{
    ShareBrowser* browser = &app->share.browser;
    bool move = share_browser_is_move(browser, to_remote, from, to);
    std::vector<ShareOp> ops;
    std::vector<ShareCopy> none;
    share_browser_move_ended(browser, to_remote, from, to, status, &ops);
    share_dispatch(browser, &ops, &none, &app->share.local_ops, &app->share.link);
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
    std::string message = done_message(app, status, false, to_remote ? from : to, reason);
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
        for (size_t i = 0; i < host_busy.size(); i++)
        {
            app->share.busy.push_back(host_busy[i]);
        }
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
            copy_ended(app, to_remote, true, &op->path, &op->to, size, mtime, done->status, NetShareReason::none);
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

// The device on the other side, by its key ("": not a paired one).
static std::string connected_device(const NetShareLinkStatus* status)
{
    if (status->device < 0 || static_cast<size_t>(status->device) >= status->paired_devices.size())
    {
        return "";
    }
    return device_address_prefix(status->paired_devices[static_cast<size_t>(status->device)].key);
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
    if (app_devices_busy(app))
    {
        app->share.link_lent = true;
        return;   // the connection is LOAD GAME's now: its listings and copies aren't ours to take
    }
    if (app->share.link_lent)
    {
        app->share.link_lent = false;
        share_browser_ask_again(browser);
    }
    bool connected = app->share.status.state == NetShareLinkState::ready &&
                     (app->share.status.caps & NET_CAP_SHARE) != 0;
    std::string device = connected ? connected_device(&app->share.status) : std::string();
    if (connected != app->share.connected || device != app->share.connected_device)
    {
        app->share.connected = connected;
        app->share.connected_device = device;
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
        copy_ended(app, copy->to_remote, false, from, to, copy->size, copy->mtime, app->share.done[i].status,
                   app->share.done[i].reason);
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

// FILE MANAGER's PAIR: pairing lives in TOOLS > PAIR... only: it opens on PAIR A
// DEVICE with that piccolo (or ENTER A CODE) and starts at once (unless the
// window is in the middle of something else). Once paired and closed, FILE MANAGER
// stays connected.
void share_pair(App* app, bool internet)
{
    pair_window_open(&app->pair.window, &app->pair.pairing);
    if (app->pair.window.mode != PairMode::device || app->pair.pairing.try_.step != NetPairStep::list)
    {
        return;
    }
    // FILE MANAGER's pick, held by address (device_pick.h): PAIR keeps that
    // device by its address from here on.
    int32_t row = device_pick_found_row(&app->share.status, &app->share.file_manager_window.connect.pick);
    if (!internet && row >= 0)
    {
        pairing_pick(&app->pair.pairing, &app->share.status.found[static_cast<size_t>(row)]);
    }
    else
    {
        pairing_unpick(&app->pair.pairing);   // not an earlier pick of PAIR's own
    }
    app->pair.window.enter_selected = internet;
    PairWindowAction pair_action = {};
    pair_action.press = PairWindowPress::pair;
    pair_action.mode = PairMode::device;
    pair_apply(app, &pair_action);
}
