#include "share_window.h"

#include "net_window.h"
#include "share_paths.h"

#include <cstddef>
#include <cstdio>
#include <ctime>

#include "piccolo_text.h"
#include "platform.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// --- State: what the window shows -------------------------------------------

void share_window_state(ShareWindowState* state, const Localization* strings, const NetShareLinkStatus* link,
                        const ShareTransferLine* line)
{
    state->strings = strings;
    state->link = link;
    state->line = line;
    state->connected = link != nullptr && link->state == NetShareLinkState::ready && (link->caps & NET_CAP_SHARE) != 0;
}

// --- Text for sizes and dates -----------------------------------------------

static void format_size(uint64_t bytes, char* out, size_t size)
{
    if (bytes >= 1024ull * 1024 * 1024)
    {
        std::snprintf(out, size, "%.1f GIB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    }
    else if (bytes >= 1024ull * 1024)
    {
        std::snprintf(out, size, "%.1f MIB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
    else if (bytes >= 1024)
    {
        std::snprintf(out, size, "%llu KIB", static_cast<unsigned long long>(bytes / 1024));
    }
    else
    {
        std::snprintf(out, size, "%llu B", static_cast<unsigned long long>(bytes));
    }
}

// Saves and states are told apart by when they were made: the date.
static void format_date(uint64_t mtime, char* out, size_t size)
{
    if (mtime == 0)
    {
        std::snprintf(out, size, "-");
        return;
    }
    std::time_t time = static_cast<std::time_t>(mtime);
    std::tm local = {};
    if (!platform_local_time(time, &local))
    {
        std::snprintf(out, size, "-");
        return;
    }
    std::strftime(out, size, "%Y-%m-%d %H:%M", &local);
}

// --- Drawing: one side ------------------------------------------------------

struct PaneLayout
{
    float width = 0.0f;
    float folders_height = 0.0f;
    float files_height = 0.0f;
};

// What was pressed goes into `action` (the browser moves in share_window_apply).
static void draw_pane(const SharePane* pane, const std::vector<NetShareEntry>* roots, const char* name,
                      bool connected, const PaneLayout* layout, const Localization* strings,
                      ShareWindowPaneAction* action)
{
    retro_ui_begin_group();
    retro_ui_push_id(name);
    retro_ui_text(name);

    // The shared folder we're in. Picking it again goes back to its top.
    std::string root = share_paths_root(&pane->path);
    const char* preview = root.empty() ? piccolo_text(strings, Str::share_shared_folders) : root.c_str();
    retro_ui_next_width(layout->width);
    if (retro_ui_begin_choice("root", preview))
    {
        for (size_t i = 0; i < roots->size(); i++)
        {
            if (retro_ui_choice_item_repick(static_cast<uint32_t>(i), (*roots)[i].name.c_str(),
                                            (*roots)[i].name == root))
            {
                action->go = ShareWindowGo::to;
                action->path = (*roots)[i].name;
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_dim_text(pane->path.empty() ? " " : pane->path.c_str(), nullptr);

    bool listed = connected && !pane->waiting && pane->status == NetShareStatus::ok;

    // Folders (at the top: the shared folders themselves).
    std::string open_folder;
    bool up = false;
    retro_ui_begin_list("folders", layout->width, layout->folders_height);
    if (!connected)
    {
        retro_ui_dim_text(piccolo_text(strings, Str::share_not_connected), nullptr);
    }
    else if (pane->waiting)
    {
        retro_ui_dim_text("...", nullptr);
    }
    else
    {
        if (!pane->path.empty())
        {
            retro_ui_push_id("up");
            up = retro_ui_list_item(0, "..", false, nullptr);
            retro_ui_pop_id();
        }
        for (size_t i = 0; listed && i < pane->entries.size(); i++)
        {
            if (!share_browser_is_folder(pane->entries[i].kind))
            {
                continue;
            }
            if (retro_ui_list_item(static_cast<uint32_t>(i), pane->entries[i].name.c_str(), false, nullptr))
            {
                open_folder = pane->entries[i].name;
            }
        }
        if (pane->status != NetShareStatus::ok)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::share_list_failed), nullptr);
        }
    }
    retro_ui_end_list();

    // Files below: name, and the size (games) or the date (saves, states).
    bool by_date = share_browser_root_kind(roots, &pane->path) != NetShareKind::games;
    retro_ui_begin_list("files", layout->width, layout->files_height);
    bool any_file = false;
    for (size_t i = 0; listed && i < pane->entries.size(); i++)
    {
        const NetShareEntry* entry = &pane->entries[i];
        if (entry->kind != NetShareKind::file)
        {
            continue;
        }
        any_file = true;
        bool grey = i < pane->same.size() && pane->same[i] != 0;
        char detail[48] = {};
        if (by_date)
        {
            format_date(entry->mtime, detail, sizeof(detail));
        }
        else
        {
            format_size(entry->size, detail, sizeof(detail));
        }
        if (retro_ui_list_item_detail(static_cast<uint32_t>(i), entry->name.c_str(),
                                      pane->selected == static_cast<int32_t>(i), detail, grey) &&
            pane->selected != static_cast<int32_t>(i))
        {
            action->picked = static_cast<int32_t>(i);
        }
    }
    if (listed && !any_file && !pane->path.empty())
    {
        retro_ui_dim_text(piccolo_text(strings, Str::share_no_files), nullptr);
    }
    retro_ui_end_list();

    retro_ui_pop_id();
    retro_ui_end_group();

    if (up)
    {
        action->go = ShareWindowGo::up;
    }
    else if (!open_folder.empty())
    {
        action->go = ShareWindowGo::to;
        action->path = share_browser_child(&pane->path, &open_folder);
    }
}

// --- Drawing: connecting to another piccolo ---------------------------------

static Str refusal_text(NetClientRefusal refusal)
{
    switch (refusal)
    {
    case NetClientRefusal::not_paired:
        return Str::share_refused_not_paired;
    case NetClientRefusal::pairing_closed:
        return Str::share_refused_pairing_closed;
    case NetClientRefusal::wrong_code:
        return Str::share_refused_wrong_code;
    case NetClientRefusal::unknown_host:
        return Str::share_refused_unknown_host;
    case NetClientRefusal::host_offline:
        return Str::share_refused_host_offline;
    case NetClientRefusal::no_route:
        return Str::share_refused_no_route;
    case NetClientRefusal::beacon_unreachable:
        return Str::share_refused_beacon;
    default:
        return Str::share_refused_connection;
    }
}

// The other side while no piccolo is connected with FILE TRANSFER
// granted: the piccolos on this network, the code (only the first time) and
// CONNECT; or, connected without it, what to ask for there.
static void draw_connect(ShareWindow* window, const NetShareLinkStatus* link, const PaneLayout* layout,
                         const Localization* strings, ShareWindowAction* action)
{
    retro_ui_begin_group();
    retro_ui_push_id("connect");
    retro_ui_text(piccolo_text(strings, Str::share_other_piccolo));
    // As tall as the side's combo, path and two lists (the spacing between
    // two rows: a line step less a line).
    float row_spacing = retro_ui_line_step() - retro_ui_line_height();
    float height = layout->folders_height + layout->files_height + row_spacing + retro_ui_line_step() +
                   retro_ui_text_line_step();
    retro_ui_begin_list("connect_box", layout->width, height);
    // Its text wraps at the box's edge (0).
    if (link == nullptr || link->state == NetShareLinkState::off)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_network_off), 0.0f);
    }
    else if (link->state == NetShareLinkState::ready)
    {
        // Connected, but FILE TRANSFER is not granted: the other piccolo decides that.
        retro_ui_text_wrapped(link->host_name.c_str());
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_needs_owner), 0.0f);
        if (retro_ui_button(piccolo_text(strings, Str::share_disconnect)))
        {
            action->press = ShareWindowPress::disconnect;
        }
    }
    else
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_found), 0.0f);
        // Where the pick is in the lists as they are now (-1: elsewhere, or
        // its device left: share_window_apply drops it).
        int32_t found_row = device_pick_found_row(link, &window->pick);
        int32_t paired_row = device_pick_paired_row(link, &window->pick);
        for (size_t i = 0; i < link->found.size(); i++)
        {
            char address[64] = {};
            net_address_to_text(link->found[i].address, address, sizeof(address));
            char label[160] = {};
            std::snprintf(label, sizeof(label), "%s  %s", link->found[i].name.c_str(), address);
            if (retro_ui_list_item(static_cast<uint32_t>(i), label, found_row == static_cast<int32_t>(i), nullptr))
            {
                window->pick = device_pick_found(link, static_cast<int32_t>(i));
            }
        }
        if (link->found.empty())
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_found_none), 0.0f);
        }
        // The piccolos paired before, reached through the beacon when they
        // aren't on this network (Andrés, 2026-11-21).
        if (!link->paired.empty())
        {
            retro_ui_spacing();
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_internet), 0.0f);
            retro_ui_item_tooltip(piccolo_text(strings, Str::share_internet_help));
            for (size_t i = 0; i < link->paired.size(); i++)
            {
                const char* state = "";
                if (i < link->paired_online.size())
                {
                    state = piccolo_text(strings, link->paired_online[i] != 0 ? Str::net_online : Str::net_offline);
                }
                char label[160] = {};
                std::snprintf(label, sizeof(label), "%s  %s", link->paired[i].c_str(), state);
                if (retro_ui_list_item(static_cast<uint32_t>(1000 + i), label, paired_row == static_cast<int32_t>(i),
                                       nullptr))
                {
                    window->pick = device_pick_paired(link, static_cast<int32_t>(i));
                }
            }
        }
        // Not paired yet and not on this network: PAIR opens ENTER A CODE here,
        // for the code the other piccolo shows in TOOLS > PAIR > GENERATE
        // PAIRING CODE, which waits for us on the beacon.
        retro_ui_spacing();
        retro_ui_push_id("invite");
        bool code_picked = window->pick.kind == DevicePickKind::code;
        if (retro_ui_list_item(0, piccolo_text(strings, Str::share_pair_internet), code_picked, nullptr))
        {
            window->pick = device_pick_code();
        }
        retro_ui_pop_id();
        retro_ui_item_tooltip(piccolo_text(strings, Str::share_pair_internet_help));
        retro_ui_spacing();
        bool connecting = link->state == NetShareLinkState::connecting;
        // A piccolo we aren't paired with (on this network, or "another
        // network"): PAIR opens TOOLS > PAIR on it, the one place pairing
        // happens (Andrés, 2026-11-22). A paired one: CONNECT.
        // (An older piccolo that sends no key id is never "paired" here:
        // PAIR stays offered, and a device that does know us just welcomes
        // the pairing.)
        bool unpaired = code_picked || (found_row >= 0 && !link->found[static_cast<size_t>(found_row)].paired);
        // A paired one whose last word was no FILE TRANSFER for us: CONNECT
        // grey and why (Andrés, 2026-11-30: "piccolo no deberia conectar si
        // no tenemos el permiso, ponerle gris está bien").
        bool denied = device_pick_denies_share(link, &window->pick);
        bool nothing = found_row < 0 && paired_row < 0 && !code_picked;
        retro_ui_begin_disabled(nothing || connecting || denied);
        if (retro_ui_button(piccolo_text(strings, unpaired ? Str::pair_button : Str::share_connect)))
        {
            if (code_picked)
            {
                action->press = ShareWindowPress::pair_internet;
            }
            else if (unpaired)
            {
                action->press = ShareWindowPress::pair;
            }
            else
            {
                action->press = ShareWindowPress::connect;
            }
        }
        retro_ui_end_disabled();
        if (connecting)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_connecting), 0.0f);
        }
        else if (denied)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_not_granted), 0.0f);
        }
        else if (link->refusal != NetClientRefusal::none)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, refusal_text(link->refusal)), 0.0f);
        }
    }
    retro_ui_end_list();
    retro_ui_pop_id();
    retro_ui_end_group();
}

// --- Drawing: the arrows and the saves with a game --------------------------

// An arrow copies the selected file from one side to the other: the browser
// says whether it can, and builds the copies in share_window_apply
// (share_browser_copies).
static void draw_arrow(const ShareWindow* window, const ShareBrowser* browser, bool to_remote, bool connected,
                       float width, float height, const Localization* strings, ShareWindowAction* action)
{
    bool can = connected &&
               share_browser_can_copy(browser, to_remote, window->with_companions, window->mirror_folders);
    retro_ui_begin_disabled(!can);
    bool clicked = retro_ui_arrow_button(to_remote ? "##to_remote" : "##to_local",
                                         to_remote ? RetroUiArrow::right : RetroUiArrow::left, width, height);
    retro_ui_end_disabled();
    Str help = to_remote ? Str::share_copy_to_remote_help : Str::share_copy_to_local_help;
    if (window->mirror_folders)
    {
        help = to_remote ? Str::share_copy_to_remote_mirror_help : Str::share_copy_to_local_mirror_help;
    }
    retro_ui_item_tooltip(piccolo_text(strings, help));
    if (clicked && can)
    {
        if (to_remote)
        {
            action->copy_to_remote = true;
        }
        else
        {
            action->copy_to_local = true;
        }
    }
}

// The bottom line: the copy running, or what the arrows do.
static void draw_line(const ShareWindow* window, const ShareBrowser* browser, const ShareTransferLine* line,
                      bool connected,
                      const Localization* strings, float block, ShareWindowAction* action)
{
    if (line == nullptr || !line->active)
    {
        Str hint = window->mirror_folders ? Str::share_hint_mirror : Str::share_hint;
        retro_ui_dim_label(browser->message.empty() ? piccolo_text(strings, hint) : browser->message.c_str(),
                           nullptr);
        if (connected)
        {
            RetroUiEndButton disconnect = {};
            disconnect.id = "disconnect";
            disconnect.label = piccolo_text(strings, Str::share_disconnect);
            if (retro_ui_end_buttons(&disconnect, 1, true) == 0)
            {
                action->press = ShareWindowPress::disconnect;
            }
        }
        return;
    }
    const char* verb = piccolo_text(strings, line->sending ? Str::share_sending : Str::share_receiving);
    char what[512] = {};
    std::snprintf(what, sizeof(what), "%s %s", verb, line->name.c_str());
    retro_ui_label(what);
    retro_ui_same_line();

    // The bar: the field color, filled with the highlight as far as it's done.
    float bar_width = 80.0f * block;
    float bar_height = 6.0f * block;
    float bar_y = (retro_ui_line_height() - bar_height) * 0.5f;
    retro_ui_canvas(bar_width, retro_ui_line_height());
    retro_ui_canvas_rect(0.0f, bar_y, bar_width, bar_height, retro_ui_palette()->field_face);
    float done = line->size > 0 ? static_cast<float>(static_cast<double>(line->done) / static_cast<double>(line->size)) : 1.0f;
    retro_ui_canvas_rect(0.0f, bar_y, bar_width * done, bar_height, retro_ui_palette()->highlight);
    retro_ui_same_line();

    char done_text[32] = {};
    char size_text[32] = {};
    format_size(line->done, done_text, sizeof(done_text));
    format_size(line->size, size_text, sizeof(size_text));
    if (line->paused)
    {
        retro_ui_text_format("%s / %s  %s", done_text, size_text, piccolo_text(strings, Str::share_paused));
    }
    else
    {
        retro_ui_text_format("%s / %s  %.1f MBIT/S", done_text, size_text, static_cast<double>(line->rate_kbps) / 1000.0);
    }
    if (line->queued > 0)
    {
        retro_ui_same_line();
        retro_ui_text_format("+%u", line->queued);
    }
    RetroUiEndButton cancel = {};
    cancel.id = "cancel";
    cancel.label = piccolo_text(strings, Str::share_cancel);
    if (retro_ui_end_buttons(&cancel, 1, true) == 0)
    {
        action->press = ShareWindowPress::cancel;
    }
}

// Under one side: WITH ITS SAVE AND N STATES for the game selected there.
// False when that side has nothing to show (the legend may go there).
static bool companions_shown(const ShareBrowser* browser, bool remote)
{
    const ShareCompanions* companions = &browser->companions;
    return share_browser_companions_for(browser, remote) &&
           (share_browser_companions_looking(companions) || companions->saves > 0 || companions->states > 0);
}

static bool draw_companions(ShareWindow* window, const ShareBrowser* browser, bool remote, const Localization* strings)
{
    const ShareCompanions* companions = &browser->companions;
    if (!companions_shown(browser, remote))
    {
        return false;
    }
    if (share_browser_companions_looking(companions))
    {
        retro_ui_dim_label("...", nullptr);
        return true;
    }
    char text[96] = {};
    if (companions->saves > 0 && companions->states > 1)
    {
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::share_with_save_states), companions->states);
    }
    else if (companions->saves > 0 && companions->states == 1)
    {
        std::snprintf(text, sizeof(text), "%s", piccolo_text(strings, Str::share_with_save_state));
    }
    else if (companions->saves > 0)
    {
        std::snprintf(text, sizeof(text), "%s", piccolo_text(strings, Str::share_with_save));
    }
    else if (companions->states > 1)
    {
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::share_with_states), companions->states);
    }
    else
    {
        std::snprintf(text, sizeof(text), "%s", piccolo_text(strings, Str::share_with_state));
    }
    retro_ui_check(remote ? "with_remote" : "with_local", text, &window->with_companions);
    retro_ui_item_tooltip(piccolo_text(strings, Str::share_with_help));
    return true;
}

static void draw_same_legend(const Localization* strings)
{
    retro_ui_dim_label(piccolo_text(strings, Str::share_same_legend), piccolo_text(strings, Str::share_same_help));
}

// --- Drawing: the replace question ------------------------------------------

// A copy found another file with its name there: replace it? One at a
// time, or all of them (a game with its states may bring several). The
// answer goes into `action`; the queue is answered in share_window_apply.
static void draw_conflict(const ShareBrowser* browser, const Localization* strings, ShareWindowAction* action)
{
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiModal modal = {};
    modal.id = "share_replace";
    modal.title = piccolo_text(strings, Str::share_replace_title);
    modal.width = static_cast<float>(static_cast<int>(screen_width * 0.4f));
    if (!retro_ui_begin_modal(&modal, !browser->conflicts.empty()))
    {
        return;
    }
    if (browser->conflicts.empty())
    {
        retro_ui_close_modal();
        retro_ui_end_modal();
        return;
    }
    const ShareCopy* first = &browser->conflicts[0];
    retro_ui_text_wrapped(piccolo_text(strings, Str::share_replace_text));
    retro_ui_dim_text_wrapped_at(first->to.c_str(), 0.0f);
    retro_ui_spacing();
    // Escape (B on a gamepad) skips them all: nothing is replaced unasked.
    bool skip_all = retro_ui_key_pressed(RetroUiKey::escape, true);
    if (retro_ui_button(piccolo_text(strings, Str::share_replace)))
    {
        action->answer = ShareAnswer::replace;
    }
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, Str::share_skip)))
    {
        action->answer = ShareAnswer::skip;
    }
    if (browser->conflicts.size() > 1)
    {
        char all[64] = {};
        std::snprintf(all, sizeof(all), piccolo_text(strings, Str::share_replace_all),
                      static_cast<unsigned>(browser->conflicts.size()));
        if (retro_ui_button(all))
        {
            action->answer = ShareAnswer::replace_all;
        }
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::share_skip_all)))
        {
            skip_all = true;
        }
    }
    if (skip_all && action->answer == ShareAnswer::none)
    {
        action->answer = ShareAnswer::skip_all;
    }
    // Answered the last one (or all of them): the modal closes now, as the
    // queue empties in share_window_apply.
    if (action->answer == ShareAnswer::replace_all || action->answer == ShareAnswer::skip_all ||
        (action->answer != ShareAnswer::none && browser->conflicts.size() == 1))
    {
        retro_ui_close_modal();
    }
    retro_ui_end_modal();
}

// --- Drawing: the window ----------------------------------------------------

void share_window_draw(ShareWindow* window, const ShareBrowser* browser, const ShareWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, ShareWindowAction* action)
{
    if (!window->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    const NetShareLinkStatus* link = state->link;
    bool connected = state->connected;

    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    retro_ui_push_theme(pixel_font, scale);
    // 560 x 300 retro pixels, never bigger than the window.
    float width = 560.0f * block;
    float height = 300.0f * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    height = height < screen_height - 24.0f * block ? height : screen_height - 24.0f * block;
    RetroUiWindow frame = {};
    frame.id = "share";
    frame.title = piccolo_text(strings, Str::share_title);
    frame.width = width;
    frame.height = height;
    frame.centered_on_open = true;
    bool keep_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (closed)
        {
            keep_open = false;
        }
        // Two sides with the arrows between them; two rows left at the bottom.
        float middle = 30.0f * block;
        float spacing = retro_ui_item_spacing();
        PaneLayout layout;
        layout.width = static_cast<float>(static_cast<int32_t>((retro_ui_width_left() - middle - spacing * 2.0f) * 0.5f));
        // (header: name, combo, path; below: WITH ITS SAVE..., MIRROR FOLDER
        // STRUCTURE, the copy line)
        float lists = retro_ui_height_left() - retro_ui_line_step() * 3.0f - retro_ui_text_line_step() * 2.0f -
                      retro_ui_line_step() * 3.0f;
        layout.folders_height = static_cast<float>(static_cast<int32_t>(lists * 0.38f));
        layout.files_height = static_cast<float>(static_cast<int32_t>(lists - layout.folders_height));

        float left_x = retro_ui_cursor_x();
        draw_pane(&browser->local, &browser->local_roots, piccolo_text(strings, Str::share_this_piccolo), true, &layout,
                  strings, &action->local);

        retro_ui_same_line();
        retro_ui_begin_group();
        // The arrows, about level with where the two lists meet.
        float top = retro_ui_line_step() + retro_ui_text_line_step() * 2.0f + layout.folders_height - 9.0f * block;
        retro_ui_space(middle, top);
        float arrow_width = 22.0f * block;
        float arrow_height = 18.0f * block;
        retro_ui_set_cursor_x(retro_ui_cursor_x() + (middle - arrow_width) * 0.5f);
        draw_arrow(window, browser, true, connected, arrow_width, arrow_height, strings, action);
        retro_ui_set_cursor_x(retro_ui_cursor_x() + (middle - arrow_width) * 0.5f);
        draw_arrow(window, browser, false, connected, arrow_width, arrow_height, strings, action);
        retro_ui_end_group();
        retro_ui_same_line();

        float right_x = retro_ui_cursor_x();
        if (connected)
        {
            draw_pane(&browser->remote, &browser->remote_roots, link->host_name.c_str(), true, &layout, strings,
                      &action->remote);
        }
        else
        {
            draw_connect(window, link, &layout, strings, action);
        }

        // Under the sides: a game's saves and states, and what grey means.
        // The legend takes the side without a checkbox (the right one first).
        bool legend = connected && browser->any_same;
        bool right_box = connected && companions_shown(browser, true);
        retro_ui_set_cursor_x(left_x);
        if (!draw_companions(window, browser, false, strings))
        {
            if (legend && right_box)
            {
                draw_same_legend(strings);
                legend = false;
            }
            else
            {
                retro_ui_space(1.0f, retro_ui_line_height());
            }
        }
        retro_ui_same_line_at(right_x);
        if (!(connected && draw_companions(window, browser, true, strings)))
        {
            if (legend)
            {
                draw_same_legend(strings);
            }
            else
            {
                retro_ui_space(1.0f, retro_ui_line_height());
            }
        }

        // A setting (global), shown where it acts (Andrés, testing round 2).
        bool mirror = window->mirror_folders;
        if (retro_ui_check("mirror", piccolo_text(strings, Str::setting_share_mirror_folders), &mirror))
        {
            action->mirror_folders_set = true;
            action->mirror_folders = mirror;
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::setting_share_mirror_folders_help));

        draw_line(window, browser, state->line, connected, strings, block, action);
        draw_conflict(browser, strings, action);
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (!keep_open)
    {
        window->open = false;
    }
}

// --- Apply ------------------------------------------------------------------

void share_window_open(ShareWindow* window, ShareBrowser* browser)
{
    window->open = true;
    share_browser_reset(browser);
}

// What the drawing asked of one side's pane: where to go, which file.
static void apply_pane(ShareBrowser* browser, bool remote, const ShareWindowPaneAction* action,
                       const NetShareFolders* local_folders)
{
    if (action->go == ShareWindowGo::to)
    {
        share_browser_go_to(browser, remote, &action->path);
    }
    else if (action->go == ShareWindowGo::up)
    {
        share_browser_go_up(browser, remote);
    }
    if (action->picked >= 0)
    {
        share_browser_select(browser, remote, action->picked, local_folders);
    }
}

ShareWindowRequest share_window_apply(ShareWindow* window, ShareBrowser* browser, const ShareWindowAction* action,
                                      const NetShareFolders* local_folders, NetShareLink* link,
                                      const NetShareLinkStatus* status, const char* beacon)
{
    apply_pane(browser, false, &action->local, local_folders);
    apply_pane(browser, true, &action->remote, local_folders);
    // The copies asked for: the arrows, then what REPLACE answers.
    std::vector<ShareCopy> copies;
    if (action->copy_to_remote)
    {
        share_browser_copies(browser, true, window->with_companions, window->mirror_folders, false, &copies);
    }
    if (action->copy_to_local)
    {
        share_browser_copies(browser, false, window->with_companions, window->mirror_folders, false, &copies);
    }
    share_browser_answer_conflict(browser, action->answer, &copies);
    // A picked piccolo that left the list (or was forgotten) is no longer picked.
    device_pick_follow(&window->pick, status);
    if (!net_share_link_started(link))
    {
        return ShareWindowRequest::none;   // nothing to connect, copy or cancel on
    }
    ShareWindowRequest request = ShareWindowRequest::none;
    switch (action->press)
    {
    case ShareWindowPress::none:
        break;
    case ShareWindowPress::pair:
        request = ShareWindowRequest::pair;
        break;
    case ShareWindowPress::pair_internet:
        request = ShareWindowRequest::pair_internet;
        break;
    case ShareWindowPress::connect:
        // Across the internet through BEACON SERVER (whatever INTERNET says:
        // that switch is about being reachable here, not reaching others).
        net_share_link_set_beacon(link, beacon);
        // Never to a device known not to give us FILE TRANSFER (the button
        // is grey then; the status may have changed since it was drawn).
        if (device_pick_denies_share(status, &window->pick))
        {
            break;
        }
        if (window->pick.kind == DevicePickKind::found)
        {
            // A device that knows us welcomes us; pairing with a new one is
            // the PAIR window's (the press above opens it instead).
            net_share_link_connect(link, window->pick.address, false);
        }
        else if (device_pick_paired_row(status, &window->pick) >= 0)
        {
            net_share_link_connect_paired(link, static_cast<uint32_t>(device_pick_paired_row(status, &window->pick)));
        }
        break;
    case ShareWindowPress::disconnect:
        net_share_link_disconnect(link);
        break;
    case ShareWindowPress::cancel:
        break;   // after the copies, below
    }
    for (size_t i = 0; i < copies.size(); i++)
    {
        const ShareCopy* copy = &copies[i];
        const char* local = copy->to_remote ? copy->from.c_str() : copy->to.c_str();
        const char* remote = copy->to_remote ? copy->to.c_str() : copy->from.c_str();
        net_share_link_copy(link, copy->to_remote, local, remote, copy->size, copy->mtime,
                            copy->replace ? NET_SHARE_PUT_REPLACE : 0);
        std::string no_message;
        share_browser_set_message(browser, &no_message);
    }
    if (action->press == ShareWindowPress::cancel)
    {
        net_share_link_cancel(link);
    }
    return request;
}
