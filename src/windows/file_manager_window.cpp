#include "file_manager_window.h"
#include "file_picker.h"

#include "file_manager_layout.h"
#include "net_window.h"
#include "pairing.h"
#include "share_paths.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "piccolo_text.h"
#include "platform.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// --- State: what the window shows -------------------------------------------

void file_manager_window_state(FileManagerWindowState* state, const Localization* strings, const char* this_name,
                               const NetShareLinkStatus* link, const ShareTransferLine* line, bool alternate,
                               bool by_keys)
{
    state->alternate = alternate;
    state->by_keys = by_keys;
    state->strings = strings;
    state->this_name = this_name != nullptr ? this_name : "";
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

// --- Drawing: one pane ------------------------------------------------------

struct PaneLayout
{
    float width = 0.0f;
    float folders_height = 0.0f;
    float files_height = 0.0f;
};

// How a click picks: Ctrl adds one, Shift a range, a plain click one alone.
static SharePickMode click_mode()
{
    if (retro_ui_ctrl_held())
    {
        return SharePickMode::toggle;
    }
    return retro_ui_shift_held() ? SharePickMode::range : SharePickMode::only;
}

static bool entry_picked(const SharePane* pane, size_t i)
{
    return i < pane->picked.size() && pane->picked[i] != 0;
}


// The shared folder we're in (picking it again goes back to its top).
static void draw_root_combo(const SharePane* pane, const std::vector<NetShareEntry>* roots, float width,
                            const Localization* strings, FileManagerWindowPaneAction* action)
{
    std::string root = share_paths_root(&pane->path);
    const char* preview = root.empty() ? piccolo_text(strings, Str::share_shared_folders) : root.c_str();
    retro_ui_next_width(width);
    if (retro_ui_begin_choice("root", preview))
    {
        for (size_t i = 0; i < roots->size(); i++)
        {
            if (retro_ui_choice_item_repick(static_cast<uint32_t>(i), (*roots)[i].name.c_str(),
                                            (*roots)[i].name == root))
            {
                action->go = FileManagerWindowGo::to;
                action->path = (*roots)[i].name;
                action->focus = true;
            }
        }
        retro_ui_end_choice();
    }
}

// The folders and files of a pane (its name and combos are drawn before).
// What was pressed goes into `action` (the browser moves in apply).
// ALTERNATE with nothing marked (`mark_first`) over the entry just drawn: it's
// marked, so ACTIONS acts on it (inside a shared folder: the shared folders
// themselves can't be picked).
static void pad_mark(const SharePane* pane, size_t index, bool mark_first, FileManagerWindowPaneAction* action)
{
    if (mark_first && !pane->path.empty() && retro_ui_item_pointed() && retro_ui_window_focused())
    {
        action->focus = true;
        action->picked = static_cast<int32_t>(index);
        action->pick_mode = SharePickMode::toggle;
    }
}

// The pane's FILTER line (FileManagerFilter): emptied in another folder;
// Ctrl+F puts the cursor in it, Escape there empties it. `width`: the pane's
// (two panes: the field mustn't reach the window's edge, which pushed the
// right pane out of the window).
static void draw_filter(FileManagerFilter* filter, const SharePane* pane, float width, const Localization* strings)
{
    if (filter->path != pane->path)
    {
        filter->text[0] = '\0';
        filter->path = pane->path;
    }
    const char* label = piccolo_text(strings, Str::picker_filter);
    RetroUiRow row = {};
    row.id = "filter";
    row.marker_column = false;
    row.label = label;
    row.label_width = retro_ui_text_width(label) + retro_ui_item_spacing();
    retro_ui_row_begin(&row);
    RetroUiEditField field = {};
    field.focus = filter->focus;
    filter->focus = false;
    retro_ui_next_width(width - row.label_width);
    retro_ui_edit_field("field", filter->text, sizeof(filter->text), &field);
    if (retro_ui_item_focused() && filter->text[0] != '\0' && retro_ui_key_pressed(RetroUiKey::escape, false))
    {
        filter->text[0] = '\0';
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_filter_help));
    retro_ui_row_end(&row);
}

// `mark_first`: ALTERNATE, nothing marked (pad_mark); `toggle`: a click on a
// file marks or unmarks it (a gamepad or the keyboard drives: ACCEPT marks).
static void draw_pane_lists(const SharePane* pane, const std::vector<NetShareEntry>* roots, const PaneLayout* layout,
                            bool mark_first, bool toggle, FileManagerFilter* filter, const Localization* strings,
                            FileManagerWindowPaneAction* action)
{
    retro_ui_dim_text(pane->path.empty() ? " " : pane->path.c_str(), nullptr);
    draw_filter(filter, pane, layout->width, strings);
    bool listed = !pane->waiting && pane->status == NetShareStatus::ok;

    // Folders (at the top: the shared folders themselves). A click opens one;
    // Ctrl + click picks it (RENAME, DELETE).
    std::string open_folder;
    bool up = false;
    retro_ui_begin_list("folders", layout->width, layout->folders_height);
    if (pane->waiting)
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
            if (!share_browser_is_folder(pane->entries[i].kind) ||
                !file_name_matches(pane->entries[i].name.c_str(), filter->text))
            {
                continue;
            }
            if (retro_ui_list_item(static_cast<uint32_t>(i), pane->entries[i].name.c_str(), entry_picked(pane, i),
                                   nullptr))
            {
                action->focus = true;
                if (retro_ui_ctrl_held() && !pane->path.empty())
                {
                    action->picked = static_cast<int32_t>(i);
                    action->pick_mode = SharePickMode::toggle;
                }
                else
                {
                    open_folder = pane->entries[i].name;
                }
            }
            pad_mark(pane, i, mark_first, action);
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
        if (entry->kind != NetShareKind::file || !file_name_matches(entry->name.c_str(), filter->text))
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
        if (retro_ui_list_item_detail(static_cast<uint32_t>(i), entry->name.c_str(), entry_picked(pane, i), detail,
                                      grey))
        {
            action->focus = true;
            action->picked = static_cast<int32_t>(i);
            action->pick_mode = toggle ? SharePickMode::toggle : click_mode();
        }
        pad_mark(pane, i, mark_first, action);
    }
    if (listed && !any_file && !pane->path.empty())
    {
        retro_ui_dim_text(piccolo_text(strings, Str::share_no_files), nullptr);
    }
    retro_ui_end_list();
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_pick_help));

    if (up)
    {
        action->go = FileManagerWindowGo::up;
        action->focus = true;
    }
    else if (!open_folder.empty())
    {
        action->go = FileManagerWindowGo::to;
        action->path = share_browser_child(&pane->path, &open_folder);
    }
}

// --- Drawing: the right pane's device ---------------------------------------

// The name the right pane goes by: THIS PICCOLO, the connected piccolo, or the
// one picked (a piccolo not connected yet).
static std::string right_name(const FileManagerWindow* window, const ShareBrowser* browser,
                              const NetShareLinkStatus* link, bool connected, const Localization* strings)
{
    if (browser->right_here)
    {
        return piccolo_text(strings, Str::fm_device_this);
    }
    if (connected || (link != nullptr && link->state == NetShareLinkState::ready))
    {
        return link->host_name;
    }
    if (link != nullptr)
    {
        int32_t found = device_pick_found_row(link, &window->pick);
        if (found >= 0)
        {
            return link->found[static_cast<size_t>(found)].name;
        }
        int32_t paired = device_pick_paired_row(link, &window->pick);
        if (paired >= 0)
        {
            return link->paired[static_cast<size_t>(paired)];
        }
    }
    if (window->pick.kind == DevicePickKind::code)
    {
        return piccolo_text(strings, Str::share_pair_internet);
    }
    return piccolo_text(strings, Str::share_other_piccolo);
}

// THIS PICCOLO, the piccolos on this network, the paired ones across the
// internet, and a piccolo on another network: the lists the connect box had.
static void draw_device_combo(const FileManagerWindow* window, const ShareBrowser* browser,
                              const NetShareLinkStatus* link, const std::string* name, const std::string* here, float width,
                              const Localization* strings, FileManagerWindowAction* action)
{
    retro_ui_next_width(width);
    if (!retro_ui_begin_choice("device", name->c_str()))
    {
        retro_ui_item_tooltip(piccolo_text(strings, Str::fm_device_help));
        return;
    }
    char mine[160] = {};
    retro_ui_shown_text(here->c_str(), mine, sizeof(mine));
    if (retro_ui_choice_item(0, mine, browser->right_here))
    {
        action->device = FileManagerDevice::here;
    }
    if (link != nullptr && link->state != NetShareLinkState::off)
    {
        int32_t found_row = browser->right_here ? -1 : device_pick_found_row(link, &window->pick);
        int32_t paired_row = browser->right_here ? -1 : device_pick_paired_row(link, &window->pick);
        retro_ui_separator_text(piccolo_text(strings, Str::share_found));
        for (size_t i = 0; i < link->found.size(); i++)
        {
            char address[64] = {};
            net_address_to_text(link->found[i].address, address, sizeof(address));
            char label[160] = {};
            std::snprintf(label, sizeof(label), "%s  %s", link->found[i].name.c_str(), address);
            if (retro_ui_choice_item(static_cast<uint32_t>(100 + i), label, found_row == static_cast<int32_t>(i)))
            {
                action->device = FileManagerDevice::found;
                action->device_row = static_cast<int32_t>(i);
            }
        }
        if (link->found.empty())
        {
            retro_ui_dim_text(piccolo_text(strings, Str::share_found_none), nullptr);
        }
        if (!link->paired.empty())
        {
            retro_ui_separator_text(piccolo_text(strings, Str::share_internet));
            for (size_t i = 0; i < link->paired.size(); i++)
            {
                const char* state = "";
                if (i < link->paired_online.size())
                {
                    state = piccolo_text(strings, link->paired_online[i] != 0 ? Str::net_online : Str::net_offline);
                }
                char label[160] = {};
                std::snprintf(label, sizeof(label), "%s  %s", link->paired[i].c_str(), state);
                if (retro_ui_choice_item(static_cast<uint32_t>(1000 + i), label,
                                         paired_row == static_cast<int32_t>(i)))
                {
                    action->device = FileManagerDevice::paired;
                    action->device_row = static_cast<int32_t>(i);
                }
            }
        }
        retro_ui_separator();
        if (retro_ui_choice_item(9999, piccolo_text(strings, Str::share_pair_internet),
                                 !browser->right_here && window->pick.kind == DevicePickKind::code))
        {
            action->device = FileManagerDevice::code;
        }
    }
    retro_ui_end_choice();
}

// The right pane while the piccolo picked isn't connected with FILE TRANSFER:
// what's happening, and CONNECT / PAIR (CONNECT grey with CHECK AGAIN when
// its last word was no FILE TRANSFER).
static void draw_connect(const FileManagerWindow* window, const NetShareLinkStatus* link, const PaneLayout* layout,
                         const Localization* strings, FileManagerWindowAction* action)
{
    // As tall as a pane's path and two lists.
    float row_spacing = retro_ui_line_step() - retro_ui_line_height();
    float height = layout->folders_height + layout->files_height + row_spacing + retro_ui_text_line_step();
    retro_ui_begin_list("connect_box", layout->width, height);
    if (link == nullptr || link->state == NetShareLinkState::off)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_network_off), 0.0f);
    }
    else if (link->state == NetShareLinkState::ready)
    {
        // Connected, but FILE TRANSFER is not granted: the other piccolo decides that.
        retro_ui_text_wrapped(link->host_name.c_str());
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, window->checking ? Str::fm_checking : Str::share_needs_owner),
                                     0.0f);
        if (retro_ui_button(piccolo_text(strings, Str::share_disconnect)))
        {
            action->press = FileManagerWindowPress::disconnect;
        }
    }
    else
    {
        int32_t found_row = device_pick_found_row(link, &window->pick);
        int32_t paired_row = device_pick_paired_row(link, &window->pick);
        bool code_picked = window->pick.kind == DevicePickKind::code;
        bool connecting = link->state == NetShareLinkState::connecting;
        // A piccolo we aren't paired with (on this network, or "another
        // network"): PAIR opens TOOLS > PAIR on it, the one place pairing
        // happens (Andrés, 2026-11-22). A paired one: CONNECT.
        bool unpaired = code_picked || (found_row >= 0 && !link->found[static_cast<size_t>(found_row)].paired);
        // A paired one whose last word was no FILE TRANSFER for us: CONNECT
        // grey and why (Andrés, 2026-11-30: "piccolo no deberia conectar si
        // no tenemos el permiso, ponerle gris está bien"), and CHECK AGAIN.
        bool denied = device_pick_denies_share(link, &window->pick);
        bool nothing = found_row < 0 && paired_row < 0 && !code_picked;
        if (nothing)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::fm_pick_device), 0.0f);
        }
        retro_ui_begin_disabled(nothing || connecting || denied);
        if (retro_ui_button(piccolo_text(strings, unpaired ? Str::pair_button : Str::share_connect)))
        {
            if (code_picked)
            {
                action->press = FileManagerWindowPress::pair_internet;
            }
            else if (unpaired)
            {
                action->press = FileManagerWindowPress::pair;
            }
            else
            {
                action->press = FileManagerWindowPress::connect;
            }
        }
        retro_ui_end_disabled();
        if (denied)
        {
            retro_ui_same_line();
            retro_ui_begin_disabled(connecting);
            if (retro_ui_button(piccolo_text(strings, Str::fm_check_again)))
            {
                action->press = FileManagerWindowPress::check_again;
            }
            retro_ui_end_disabled();
            retro_ui_item_tooltip(piccolo_text(strings, Str::fm_check_again_help));
        }
        if (connecting)
        {
            retro_ui_dim_text_wrapped_at(
                piccolo_text(strings, window->checking ? Str::fm_checking : Str::share_connecting), 0.0f);
        }
        else if (denied)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::share_not_granted), 0.0f);
        }
        else if (link->refusal != NetClientRefusal::none)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, pairing_refusal_text(link->refusal)), 0.0f);
        }
    }
    retro_ui_end_list();
}

// --- Drawing: the buttons ---------------------------------------------------

// What the pane in focus can do now (the buttons and ACTIONS grey the rest).
struct FileManagerCan
{
    bool copy = false;     // COPY, MOVE: to the other pane
    bool rename = false;
    bool remove = false;
    bool folder = false;   // NEW FOLDER
};

static FileManagerCan can_do(const FileManagerWindow* window, const ShareBrowser* browser, bool right_shown)
{
    bool remote = browser->focus_remote;
    // A pane that isn't shown (the right one, not connected) can't be acted in.
    bool focus_shown = !remote || right_shown;
    FileManagerCan can;
    can.copy = right_shown && share_browser_can_copy(browser, !remote, window->with_companions, window->mirror_folders);
    can.rename = focus_shown && share_browser_can_rename(browser, remote);
    can.remove = focus_shown && share_browser_can_delete(browser, remote);
    can.folder = focus_shown && share_browser_can_make_folder(browser, remote);
    return can;
}

// The keys F2 and Delete (Tab is RESET), while this window has them and nothing is asked over it.
static void take_keys(const FileManagerCan* can, bool modal_open, FileManagerWindowAction* action)
{
    if (modal_open || !retro_ui_window_focused())
    {
        return;
    }
    if (retro_ui_key_pressed(RetroUiKey::f2, false) && can->rename)
    {
        action->rename = true;
    }
    if (retro_ui_key_pressed(RetroUiKey::delete_key, false) && can->remove)
    {
        action->remove = true;
    }
}

// COPY / MOVE (their arrows point at the other pane), RENAME, DELETE, NEW
// FOLDER, for the pane in focus; the keys F2 and Delete do the same.
static void draw_buttons(const FileManagerWindow* window, const ShareBrowser* browser, bool right_shown,
                         bool modal_open, const Localization* strings, FileManagerWindowAction* action)
{
    bool remote = browser->focus_remote;
    bool to_remote = !remote;
    FileManagerCan can = can_do(window, browser, right_shown);

    retro_ui_begin_disabled(!can.copy);
    if (retro_ui_button(piccolo_text(strings, to_remote ? Str::fm_copy_right : Str::fm_copy_left)))
    {
        action->copy = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_copy_help));
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, to_remote ? Str::fm_move_right : Str::fm_move_left)))
    {
        action->move = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_move_help));
    retro_ui_end_disabled();
    retro_ui_same_line();
    retro_ui_begin_disabled(!can.rename);
    if (retro_ui_button(piccolo_text(strings, Str::fm_rename)))
    {
        action->rename = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_rename_help));
    retro_ui_end_disabled();
    retro_ui_same_line();
    retro_ui_begin_disabled(!can.remove);
    if (retro_ui_button(piccolo_text(strings, Str::fm_delete)))
    {
        action->remove = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_delete_help));
    retro_ui_end_disabled();
    retro_ui_same_line();
    retro_ui_begin_disabled(!can.folder);
    if (retro_ui_button(piccolo_text(strings, Str::fm_new_folder)))
    {
        action->new_folder = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_new_folder_help));
    retro_ui_end_disabled();

    uint32_t picked = share_browser_picked_count(browser, remote);
    if (picked > 1)
    {
        retro_ui_same_line();
        char text[48] = {};
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::fm_picked), picked);
        retro_ui_dim_label(text, nullptr);
    }
    take_keys(&can, modal_open, action);
}

// --- Drawing: the bottom line -----------------------------------------------

// The copy running, or what the last change said.
static void draw_line(const ShareBrowser* browser, const ShareTransferLine* line, bool connected,
                      const Localization* strings, float block, FileManagerWindowAction* action)
{
    if (line == nullptr || !line->active)
    {
        if (line != nullptr && line->local_busy)
        {
            retro_ui_dim_label(piccolo_text(strings, Str::fm_working), nullptr);
        }
        else
        {
            retro_ui_dim_label(browser->message.empty() ? " " : browser->message.c_str(), nullptr);
        }
        return;
    }
    (void)connected;
    Str verb_text = line->sending ? Str::share_sending : Str::share_receiving;
    const char* verb = piccolo_text(strings, line->local ? Str::fm_copying : verb_text);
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
    if (line->local)
    {
        return;   // a copy here runs to its end (its part file is thrown away if it fails)
    }
    RetroUiEndButton cancel = {};
    cancel.id = "cancel";
    cancel.label = piccolo_text(strings, Str::share_cancel);
    if (retro_ui_end_buttons(&cancel, 1, true) == 0)
    {
        action->press = FileManagerWindowPress::cancel;
    }
}

// --- Drawing: a game's saves and states, the grey legend --------------------

// Under one side: WITH ITS SAVE AND N STATES for the game picked there
// alone (with more files picked they don't go along). False when that side
// has nothing to show (the legend may go there).
static bool companions_shown(const ShareBrowser* browser, bool remote)
{
    const ShareCompanions* companions = &browser->companions;
    return share_browser_companions_for(browser, remote) && share_browser_picked_count(browser, remote) == 1 &&
           (share_browser_companions_looking(companions) || companions->saves > 0 || companions->states > 0);
}

static bool draw_companions(FileManagerWindow* window, const ShareBrowser* browser, bool remote,
                            const Localization* strings)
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

// --- Drawing: the questions -------------------------------------------------

// A copy found another file with its name there: replace it? One at a
// time, or all of them (a game with its states may bring several). The
// answer goes into `action`; the queue is answered in file_manager_window_apply.
static void draw_conflict(const ShareBrowser* browser, const Localization* strings, FileManagerWindowAction* action)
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
    // Escape (a pad's CANCEL) skips them all: nothing is replaced unasked.
    bool skip_all = retro_ui_key_pressed(RetroUiKey::escape, true);
    char all[64] = {};
    std::snprintf(all, sizeof(all), piccolo_text(strings, Str::share_replace_all), static_cast<unsigned>(browser->conflicts.size()));
    if (retro_ui_page_mode())
    {
        RetroUiModalButton buttons[4] = {};
        buttons[0].id = "replace";
        buttons[0].label = piccolo_text(strings, Str::share_replace);
        buttons[1].id = "skip";
        buttons[1].label = piccolo_text(strings, Str::share_skip);
        buttons[2].id = "replace_all";
        buttons[2].label = all;
        buttons[3].id = "skip_all";
        buttons[3].label = piccolo_text(strings, Str::share_skip_all);
        int32_t pressed = retro_ui_modal_buttons(buttons, browser->conflicts.size() > 1 ? 4 : 2);
        action->answer = pressed == 0   ? ShareAnswer::replace
                         : pressed == 1 ? ShareAnswer::skip
                         : pressed == 2 ? ShareAnswer::replace_all
                                        : action->answer;
        skip_all = skip_all || pressed == 3;
    }
    else if (retro_ui_button(piccolo_text(strings, Str::share_replace)))
    {
        action->answer = ShareAnswer::replace;
    }
    if (!retro_ui_page_mode())
    {
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::share_skip)))
        {
            action->answer = ShareAnswer::skip;
        }
    }
    if (!retro_ui_page_mode() && browser->conflicts.size() > 1)
    {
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
    // queue empties in file_manager_window_apply.
    if (action->answer == ShareAnswer::replace_all || action->answer == ShareAnswer::skip_all ||
        (action->answer != ShareAnswer::none && browser->conflicts.size() == 1))
    {
        retro_ui_close_modal();
    }
    retro_ui_end_modal();
}

void file_manager_window_draw_delete(const ShareBrowser* browser, const char* device, const Localization* strings,
                                     FileManagerWindowAction* action)
{
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiModal modal = {};
    modal.id = "file_manager_delete";
    modal.title = piccolo_text(strings, Str::fm_delete_title);
    modal.width = static_cast<float>(static_cast<int>(screen_width * 0.45f));
    if (!retro_ui_begin_modal(&modal, !browser->delete_asked.empty()))
    {
        return;
    }
    if (browser->delete_asked.empty())
    {
        retro_ui_close_modal();
        retro_ui_end_modal();
        return;
    }
    retro_ui_text_wrapped(piccolo_text(strings, Str::fm_delete_text));
    // Every file that goes (a game's save and states too, when ticked).
    uint32_t rows = static_cast<uint32_t>(browser->delete_asked.size());
    rows = rows < 8 ? rows : 8;
    retro_ui_begin_list("delete_list", 0.0f, retro_ui_list_height(rows));
    for (size_t i = 0; i < browser->delete_asked.size(); i++)
    {
        retro_ui_dim_text(browser->delete_asked[i].path.c_str(), nullptr);
    }
    retro_ui_end_list();
    char where[256] = {};
    std::snprintf(where, sizeof(where), "%s. %s", device, piccolo_text(strings, Str::fm_delete_gone));
    retro_ui_text_wrapped(where);
    retro_ui_spacing();
    // NO comes first, so it has the focus when the question opens: Enter (a
    // pad's ACCEPT) answers the button that has the focus, never NO by itself
    // (Andrés, 2026-12-04); Escape is NO.
    bool no = retro_ui_key_pressed(RetroUiKey::escape, false);
    if (retro_ui_page_mode())
    {
        RetroUiModalButton buttons[2] = {};
        buttons[0].id = "no";
        buttons[0].label = piccolo_text(strings, Str::fm_no);
        buttons[1].id = "yes";
        buttons[1].label = piccolo_text(strings, Str::fm_yes);
        int32_t pressed = retro_ui_modal_buttons(buttons, 2);
        action->delete_yes = action->delete_yes || pressed == 1;
        no = no || pressed == 0;
    }
    else
    {
        if (retro_ui_button(piccolo_text(strings, Str::fm_no)))
        {
            no = true;
        }
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::fm_yes)))
        {
            action->delete_yes = true;
        }
    }
    if (no && !action->delete_yes)
    {
        action->delete_no = true;
    }
    if (action->delete_yes || action->delete_no)
    {
        retro_ui_close_modal();
    }
    retro_ui_end_modal();
}

static Str name_problem_text(ShareNameProblem problem)
{
    switch (problem)
    {
    case ShareNameProblem::empty:
        return Str::fm_name_empty;
    case ShareNameProblem::slash:
        return Str::fm_name_slash;
    case ShareNameProblem::hidden:
        return Str::fm_name_hidden;
    case ShareNameProblem::too_long:
        return Str::fm_name_too_long;
    case ShareNameProblem::exists:
        return Str::fm_name_exists;
    default:
        return Str::fm_name_reserved;
    }
}

void file_manager_window_draw_name(FileManagerWindow* window, const ShareBrowser* browser,
                                   const Localization* strings, FileManagerWindowAction* action)
{
    bool renaming = window->name_mode == FileManagerNameMode::rename;
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiModal modal = {};
    modal.id = "file_manager_name";
    modal.title = piccolo_text(strings, renaming ? Str::fm_rename_title : Str::fm_new_folder_title);
    modal.width = static_cast<float>(static_cast<int>(screen_width * 0.4f));
    if (!retro_ui_begin_modal(&modal, window->name_mode != FileManagerNameMode::none))
    {
        return;
    }
    RetroUiEditField field;
    field.focus = window->name_focus;
    window->name_focus = false;
    retro_ui_next_width(-1.0f);
    bool enter = retro_ui_edit_field("name", window->name, sizeof(window->name), &field);
    std::string name = window->name;
    ShareNameProblem problem = share_browser_name_problem(browser, window->name_remote, &name, renaming);
    if (problem != ShareNameProblem::none)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, name_problem_text(problem)), 0.0f);
    }
    else if (renaming && share_browser_companions_for(browser, window->name_remote) &&
             !browser->companions.files.empty())
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::fm_rename_along), 0.0f);
    }
    else
    {
        retro_ui_dim_text(" ", nullptr);
    }
    retro_ui_spacing();
    bool ok = problem == ShareNameProblem::none;
    if (retro_ui_page_mode())
    {
        RetroUiModalButton buttons[2] = {};
        buttons[0].id = "ok";
        buttons[0].label = piccolo_text(strings, Str::fm_ok);
        buttons[0].enabled = ok;
        buttons[1].id = "cancel";
        buttons[1].label = piccolo_text(strings, Str::fm_cancel);
        int32_t pressed = retro_ui_modal_buttons(buttons, 2);
        action->name_ok = pressed == 0 || (enter && ok);
        action->name_cancel = pressed == 1;
    }
    else
    {
        retro_ui_begin_disabled(!ok);
        if (retro_ui_button(piccolo_text(strings, Str::fm_ok)) || (enter && ok))
        {
            action->name_ok = true;
        }
        retro_ui_end_disabled();
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::fm_cancel)))
        {
            action->name_cancel = true;
        }
    }
    if (retro_ui_key_pressed(RetroUiKey::escape, false))
    {
        action->name_cancel = true;
    }
    if (action->name_ok || action->name_cancel)
    {
        retro_ui_close_modal();
    }
    retro_ui_end_modal();
}

// --- Drawing: ACTIONS -------------------------------------------------------

void file_manager_window_draw_actions(FileManagerWindow* window, const ShareBrowser* browser, const char* other,
                                      bool right_shown, bool connected, const Localization* strings,
                                      FileManagerWindowAction* action)
{
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    bool remote = browser->focus_remote;
    uint32_t picked = share_browser_picked_count(browser, remote);
    char title[48] = {};
    if (picked > 0)
    {
        std::snprintf(title, sizeof(title), piccolo_text(strings, Str::fm_picked), picked);
    }
    else
    {
        std::snprintf(title, sizeof(title), "%s", piccolo_text(strings, Str::fm_actions_title));
    }
    RetroUiModal modal = {};
    modal.id = "file_manager_actions";
    modal.title = title;
    modal.width = static_cast<float>(static_cast<int>(screen_width * (retro_ui_page_mode() ? 0.9f : 0.4f)));
    if (!retro_ui_begin_modal(&modal, window->actions_open))
    {
        return;
    }
    if (!window->actions_open)
    {
        retro_ui_close_modal();
        retro_ui_end_modal();
        return;
    }
    FileManagerCan can = can_do(window, browser, right_shown);
    float width = retro_ui_width_left();
    char copy_to[192] = {};
    char move_to[192] = {};
    std::snprintf(copy_to, sizeof(copy_to), piccolo_text(strings, Str::fm_copy_to), other);
    std::snprintf(move_to, sizeof(move_to), piccolo_text(strings, Str::fm_move_to), other);
    bool done = false;
    retro_ui_begin_disabled(!can.copy);
    if (retro_ui_button_sized(copy_to, width, 0.0f))
    {
        action->copy = true;
        done = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_copy_help));
    if (retro_ui_button_sized(move_to, width, 0.0f))
    {
        action->move = true;
        done = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_move_help));
    retro_ui_end_disabled();
    retro_ui_begin_disabled(!can.rename);
    if (retro_ui_button_sized(piccolo_text(strings, Str::fm_rename), width, 0.0f))
    {
        action->rename = true;
        done = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_rename_help));
    retro_ui_end_disabled();
    retro_ui_begin_disabled(!can.remove);
    if (retro_ui_button_sized(piccolo_text(strings, Str::fm_delete), width, 0.0f))
    {
        action->remove = true;
        done = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_delete_help));
    retro_ui_end_disabled();
    retro_ui_begin_disabled(!can.folder);
    if (retro_ui_button_sized(piccolo_text(strings, Str::fm_new_folder), width, 0.0f))
    {
        action->new_folder = true;
        done = true;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::fm_new_folder_help));
    retro_ui_end_disabled();
    retro_ui_separator();
    // The two checkboxes of the panes' window: they stay open (a tick isn't an action).
    draw_companions(window, browser, remote, strings);
    bool mirror = window->mirror_folders;
    if (retro_ui_check("mirror_actions", piccolo_text(strings, Str::setting_share_mirror_folders), &mirror))
    {
        action->mirror_folders_set = true;
        action->mirror_folders = mirror;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::setting_share_mirror_folders_help));
    if (connected)
    {
        if (retro_ui_button_sized(piccolo_text(strings, Str::share_disconnect), width, 0.0f))
        {
            action->press = FileManagerWindowPress::disconnect;
            done = true;
        }
    }
    retro_ui_spacing();
    // BACK, Escape (a pad's CANCEL tap) and Android BACK close it, nothing done.
    bool back = retro_ui_button_sized(piccolo_text(strings, Str::fm_back), width, 0.0f) ||
                retro_ui_key_pressed(RetroUiKey::escape, false);
    if (done || back)
    {
        action->actions_close = true;
        retro_ui_close_modal();
    }
    retro_ui_end_modal();
}

// --- Drawing: one list (a phone, the X1, a small screen) --------------------

// This side / the other side: a switch of two buttons, and L / R. Each
// button is its device's name; with both sides here, the folder each has
// open (they'd have one name: Andrés, 2026-12-20).
static void draw_side_switch(const ShareBrowser* browser, const std::string* here, const std::string* other,
                             FileManagerWindowAction* action)
{
    uint32_t current = browser->focus_remote ? 1u : 0u;
    char mine[160] = {};
    char shown[160] = {};
    retro_ui_shown_text(here->c_str(), mine, sizeof(mine));
    retro_ui_shown_text(other->c_str(), shown, sizeof(shown));   // a name from the network: no "##" cut
    const char* labels[2] = {mine, shown};
    uint32_t picked = current;
    bool clicked = retro_ui_choice_buttons_equal("sides", labels, 2, &picked, 0.0f);
    int asked = retro_ui_tab_switch(static_cast<int>(current), 2);   // PAGE LEFT / RIGHT
    if ((clicked && picked != current) || (asked >= 0 && asked != static_cast<int>(current)))
    {
        action->switch_focus = true;
    }
}

// The side shown: where it is, then its folders and files in one list of
// tall rows, ".." first inside a shared folder. A tap or ACCEPT on a file
// marks it or unmarks it (Shift + click a range), on a folder it opens it
// (Ctrl + click marks a folder, as on the desktop).
static void draw_one_list(const SharePane* pane, const std::vector<NetShareEntry>* roots, float height,
                          bool mark_first, float block, FileManagerFilter* filter, const Localization* strings,
                          FileManagerWindowPaneAction* action)
{
    retro_ui_dim_text(pane->path.empty() ? piccolo_text(strings, Str::share_shared_folders) : pane->path.c_str(),
                      nullptr);
    draw_filter(filter, pane, retro_ui_width_left(), strings);
    height -= retro_ui_line_step();
    bool listed = !pane->waiting && pane->status == NetShareStatus::ok;
    bool by_date = share_browser_root_kind(roots, &pane->path) != NetShareKind::games;
    float row = FILE_MANAGER_ROW * block;
    std::string open_folder;
    bool up = false;
    retro_ui_begin_list("one_list", 0.0f, height);
    if (pane->waiting)
    {
        retro_ui_dim_text("...", nullptr);
    }
    else
    {
        if (!pane->path.empty())
        {
            retro_ui_push_id("up");
            up = retro_ui_list_item_tall(0, "..", false, nullptr, false, row);
            retro_ui_pop_id();
        }
        bool any_file = false;
        // The folders first, then the files.
        for (int32_t pass = 0; pass < 2 && listed; pass++)
        {
            for (size_t i = 0; i < pane->entries.size(); i++)
            {
                const NetShareEntry* entry = &pane->entries[i];
                bool folder = share_browser_is_folder(entry->kind);
                if (folder != (pass == 0) || (!folder && entry->kind != NetShareKind::file) ||
                    !file_name_matches(entry->name.c_str(), filter->text))
                {
                    continue;
                }
                char detail[48] = {};
                if (!folder)
                {
                    any_file = true;
                    if (by_date)
                    {
                        format_date(entry->mtime, detail, sizeof(detail));
                    }
                    else
                    {
                        format_size(entry->size, detail, sizeof(detail));
                    }
                }
                bool grey = !folder && i < pane->same.size() && pane->same[i] != 0;
                if (retro_ui_list_item_tall(static_cast<uint32_t>(i), entry->name.c_str(), entry_picked(pane, i),
                                            folder ? ">" : detail, grey, row))
                {
                    action->focus = true;
                    if (folder && !(retro_ui_ctrl_held() && !pane->path.empty()))
                    {
                        open_folder = entry->name;
                    }
                    else
                    {
                        action->picked = static_cast<int32_t>(i);
                        action->pick_mode = retro_ui_shift_held() && !folder ? SharePickMode::range : SharePickMode::toggle;
                    }
                }
                pad_mark(pane, i, mark_first, action);
            }
        }
        if (pane->status != NetShareStatus::ok)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::share_list_failed), nullptr);
        }
        else if (!any_file && !pane->path.empty())
        {
            retro_ui_dim_text(piccolo_text(strings, Str::share_no_files), nullptr);
        }
    }
    retro_ui_end_list();
    if (up)
    {
        action->go = FileManagerWindowGo::up;
        action->focus = true;
    }
    else if (!open_folder.empty())
    {
        action->go = FileManagerWindowGo::to;
        action->path = share_browser_child(&pane->path, &open_folder);
    }
}

// Under the list: how many are marked, then COPY, MOVE and ACTIONS.
static void draw_one_list_buttons(const FileManagerWindow* window, const ShareBrowser* browser, bool right_shown,
                                  bool modal_open, const Localization* strings, FileManagerWindowAction* action)
{
    bool remote = browser->focus_remote;
    FileManagerCan can = can_do(window, browser, right_shown);
    uint32_t picked = share_browser_picked_count(browser, remote);
    char count[48] = {};
    if (picked > 0)
    {
        std::snprintf(count, sizeof(count), piccolo_text(strings, Str::fm_picked), picked);
    }
    retro_ui_dim_label(picked > 0 ? count : " ", nullptr);
    RetroUiRowButton buttons[3] = {};
    buttons[0].id = "copy";
    buttons[0].label = piccolo_text(strings, remote ? Str::fm_copy_left : Str::fm_copy_right);
    buttons[0].enabled = can.copy;
    buttons[0].help = piccolo_text(strings, Str::fm_copy_help);
    buttons[1].id = "move";
    buttons[1].label = piccolo_text(strings, remote ? Str::fm_move_left : Str::fm_move_right);
    buttons[1].enabled = can.copy;
    buttons[1].help = piccolo_text(strings, Str::fm_move_help);
    buttons[2].id = "actions";
    buttons[2].label = piccolo_text(strings, Str::fm_actions);
    buttons[2].help = piccolo_text(strings, Str::fm_actions_help);
    int32_t pressed = retro_ui_equal_buttons(buttons, 3, 0.0f);
    action->copy = action->copy || pressed == 0;
    action->move = action->move || pressed == 1;
    action->actions_open = action->actions_open || pressed == 2;
    take_keys(&can, modal_open, action);
}

// --- Drawing: the window ----------------------------------------------------

void file_manager_window_draw(FileManagerWindow* window, const ShareBrowser* browser,
                              const FileManagerWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                              FileManagerWindowAction* action)
{
    if (!window->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    const NetShareLinkStatus* link = state->link;
    bool connected = state->connected;
    // The right pane shows folders: THIS PICCOLO, or a piccolo connected with FILE TRANSFER.
    bool right_shown = browser->right_here || connected;
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    bool one_list = file_manager_layout_for(retro_ui_page_mode(), screen_width, screen_height, scale) ==
                    FileManagerLayout::one_list;
    window->one_list = one_list;
    retro_ui_push_theme(pixel_font, scale);
    // 560 x 300 retro pixels, never bigger than the window.
    float width = FILE_MANAGER_WIDTH * block;
    float height = FILE_MANAGER_HEIGHT * block;
    float max_width = screen_width - FILE_MANAGER_MARGIN_X * block;
    float max_height = screen_height - FILE_MANAGER_MARGIN_Y * block;
    width = width < max_width ? width : max_width;
    height = height < max_height ? height : max_height;
    RetroUiWindow frame = {};
    frame.id = "share";
    frame.title = piccolo_text(strings, Str::share_title);
    frame.width = width;
    frame.height = height;
    frame.centered_on_open = true;
    bool keep_open = true;
    bool closed = false;
    bool modal_open = !browser->conflicts.empty() || !browser->delete_asked.empty() ||
                      window->name_mode != FileManagerNameMode::none || window->actions_open;
    // ALTERNATE opens ACTIONS; with nothing marked, on the entry with the focus.
    bool alternate = state->alternate && !modal_open;
    action->actions_open = alternate;
    bool mark_local = alternate && share_browser_picked_count(browser, false) == 0;
    bool mark_remote = alternate && share_browser_picked_count(browser, true) == 0;
    std::string name = right_name(window, browser, link, connected, strings);
    // This side's name (THIS PICCOLO said nothing: Andrés, 2026-12-20): the
    // DEVICE NAME; with both sides here, each the shared folder it has open.
    std::string here = state->this_name[0] != '\0' ? state->this_name : piccolo_text(strings, Str::fm_device_this);
    if (browser->right_here)
    {
        name = here;   // the right pane's device (its combo)
    }
    std::string left_side = here;   // the one list's switch, COPY TO / MOVE TO
    std::string right_side = name;
    if (browser->right_here)
    {
        std::string left_root = share_paths_root(&browser->local.path);
        std::string right_root = share_paths_root(&browser->remote.path);
        left_side = left_root.empty() ? piccolo_text(strings, Str::share_shared_folders) : left_root;
        right_side = right_root.empty() ? piccolo_text(strings, Str::share_shared_folders) : right_root;
    }
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (closed)
        {
            keep_open = false;
        }
        // Ctrl+F: the FILTER of the pane with the focus.
        if (!modal_open && retro_ui_window_focused() && retro_ui_ctrl_held() &&
            retro_ui_key_pressed(RetroUiKey::f, false))
        {
            (browser->focus_remote ? window->filter_remote : window->filter_local).focus = true;
        }
        if (one_list)
        {
            // The switch, then the side shown: its device (the other side), its list or how it connects.
            draw_side_switch(browser, &left_side, &right_side, action);
            bool remote = browser->focus_remote;
            if (remote)
            {
                draw_device_combo(window, browser, link, &name, &here, retro_ui_width_left(), strings, action);
            }
            // (under the list: the path above it, the marks' line, the buttons, the copy line)
            float list = retro_ui_height_left() - retro_ui_text_line_step() * 3.0f - retro_ui_line_step() * 2.0f;
            list = static_cast<float>(static_cast<int32_t>(list > block * FILE_MANAGER_ROW ? list : block * FILE_MANAGER_ROW));
            if (!remote)
            {
                retro_ui_push_id("local");
                draw_one_list(&browser->local, &browser->local_roots, list, mark_local, block, &window->filter_local, strings,
                              &action->local);
                retro_ui_pop_id();
            }
            else if (right_shown)
            {
                retro_ui_push_id("remote");
                draw_one_list(&browser->remote, &browser->remote_roots, list, mark_remote, block, &window->filter_remote, strings,
                              &action->remote);
                retro_ui_pop_id();
            }
            else
            {
                PaneLayout layout;
                layout.width = retro_ui_width_left();
                layout.folders_height = list;
                layout.files_height = 0.0f;
                retro_ui_push_id("remote");
                draw_connect(window, link, &layout, strings, action);
                retro_ui_pop_id();
            }
            draw_one_list_buttons(window, browser, right_shown, modal_open, strings, action);
        }
        else
        {
            float spacing = retro_ui_item_spacing();
            float gap = 10.0f * block;
            PaneLayout layout;
            layout.width = static_cast<float>(static_cast<int32_t>((retro_ui_width_left() - gap - spacing) * 0.5f));
            // (header: name, combos, path; below: WITH ITS SAVE..., the buttons,
            // MIRROR FOLDER STRUCTURE, the copy line)
            // (and FILTER under the path)
            float lists = retro_ui_height_left() - retro_ui_line_step() * 3.0f - retro_ui_text_line_step() * 2.0f -
                          retro_ui_line_step() * 4.0f;
            layout.folders_height = static_cast<float>(static_cast<int32_t>(lists * 0.38f));
            layout.files_height = static_cast<float>(static_cast<int32_t>(lists - layout.folders_height));
            // The left pane: this piccolo.
            float left_x = retro_ui_cursor_x();
            retro_ui_begin_group();
            retro_ui_push_id("local");
            draw_root_combo(&browser->local, &browser->local_roots, layout.width, strings, &action->local);
            draw_pane_lists(&browser->local, &browser->local_roots, &layout, mark_local, state->by_keys,
                            &window->filter_local, strings, &action->local);
            retro_ui_pop_id();
            retro_ui_end_group();
            // The right pane: its device, then its folders or how it connects.
            retro_ui_same_line();
            retro_ui_space(gap, 1.0f);
            retro_ui_same_line();
            float right_x = retro_ui_cursor_x();
            retro_ui_begin_group();
            retro_ui_push_id("remote");
            float half = static_cast<float>(static_cast<int32_t>((layout.width - spacing) * 0.5f));
            draw_device_combo(window, browser, link, &name, &here, right_shown ? half : layout.width, strings, action);
            if (right_shown)
            {
                retro_ui_same_line();
                draw_root_combo(&browser->remote, &browser->remote_roots, layout.width - half - spacing, strings,
                                &action->remote);
                draw_pane_lists(&browser->remote, &browser->remote_roots, &layout, mark_remote, state->by_keys,
                                &window->filter_remote, strings, &action->remote);
            }
            else
            {
                draw_connect(window, link, &layout, strings, action);
            }
            retro_ui_pop_id();
            retro_ui_end_group();
            // Under the panes: a game's saves and states, and what grey means.
            // The legend takes the side without a checkbox (the right one first).
            bool legend = right_shown && browser->any_same;
            bool right_box = right_shown && companions_shown(browser, true);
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
            if (!(right_shown && draw_companions(window, browser, true, strings)))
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
            draw_buttons(window, browser, right_shown, modal_open, strings, action);
            // A setting (global), shown where it acts (Andrés, testing round 2).
            bool mirror = window->mirror_folders;
            if (retro_ui_check("mirror", piccolo_text(strings, Str::setting_share_mirror_folders), &mirror))
            {
                action->mirror_folders_set = true;
                action->mirror_folders = mirror;
            }
            retro_ui_item_tooltip(piccolo_text(strings, Str::setting_share_mirror_folders_help));
            if (connected)
            {
                RetroUiEndButton disconnect = {};
                disconnect.id = "disconnect";
                disconnect.label = piccolo_text(strings, Str::share_disconnect);
                if (retro_ui_end_buttons(&disconnect, 1, true) == 0)
                {
                    action->press = FileManagerWindowPress::disconnect;
                }
            }
        }
        draw_line(browser, state->line, connected, strings, block, action);
        draw_conflict(browser, strings, action);
        const char* device = browser->focus_remote && !browser->right_here && link != nullptr
                                 ? link->host_name.c_str()
                                 : here.c_str();
        file_manager_window_draw_delete(browser, device, strings, action);
        file_manager_window_draw_name(window, browser, strings, action);
        // ACTIONS: COPY TO and MOVE TO name the other side.
        const char* other = browser->focus_remote ? left_side.c_str() : right_side.c_str();
        file_manager_window_draw_actions(window, browser, other, right_shown, connected, strings, action);
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (!keep_open)
    {
        window->open = false;
    }
}

void file_manager_window_open(FileManagerWindow* window, ShareBrowser* browser, bool connected)
{
    window->open = true;
    window->name_mode = FileManagerNameMode::none;
    window->checking = false;
    share_browser_reset(browser);
    if (!connected && !browser->right_here)
    {
        share_browser_set_right_here(browser, true);   // nothing connected: two folders here
    }
    browser->delete_asked.clear();
}

// What the drawing asked of one pane: the focus, where to go, what to pick.
static void apply_pane(ShareBrowser* browser, bool remote, const FileManagerWindowPaneAction* action,
                       const NetShareFolders* local_folders)
{
    if (action->focus)
    {
        share_browser_set_focus(browser, remote);
    }
    if (action->go == FileManagerWindowGo::to)
    {
        share_browser_go_to(browser, remote, &action->path);
    }
    else if (action->go == FileManagerWindowGo::up)
    {
        share_browser_go_up(browser, remote);
    }
    if (action->picked >= 0)
    {
        share_browser_pick(browser, remote, action->picked, action->pick_mode, local_folders);
    }
}

static NetShareOpKind net_op_kind(LocalOpKind kind)
{
    switch (kind)
    {
    case LocalOpKind::remove:
        return NetShareOpKind::remove;
    case LocalOpKind::make_folder:
        return NetShareOpKind::make_folder;
    default:
        return NetShareOpKind::rename;
    }
}

void file_manager_window_dispatch(ShareBrowser* browser, const std::vector<ShareOp>* ops,
                                  const std::vector<ShareCopy>* copies, ShareLocalOps* local_ops, NetShareLink* link)
{
    bool linked = net_share_link_started(link);
    for (size_t i = 0; i < ops->size(); i++)
    {
        const ShareOp* op = &(*ops)[i];
        const char* to = op->kind == LocalOpKind::rename ? op->to.c_str() : nullptr;
        if (op->here)
        {
            share_local_ops_queue(local_ops, op->kind, op->path.c_str(), to, false);
        }
        else if (linked)
        {
            net_share_link_op(link, net_op_kind(op->kind), op->path.c_str(), to);
        }
    }
    for (size_t i = 0; i < copies->size(); i++)
    {
        const ShareCopy* copy = &(*copies)[i];
        if (copy->move && !share_browser_is_move(browser, copy->to_remote, &copy->from, &copy->to))
        {
            share_browser_move_started(browser, copy);
        }
        if (copy->here)
        {
            // Both ends here: a MOVE is a rename (never over a file: REPLACE copies).
            LocalOpKind kind = copy->move && !copy->replace ? LocalOpKind::rename : LocalOpKind::copy;
            share_local_ops_queue(local_ops, kind, copy->from.c_str(), copy->to.c_str(), copy->replace);
        }
        else if (linked)
        {
            const char* local = copy->to_remote ? copy->from.c_str() : copy->to.c_str();
            const char* remote = copy->to_remote ? copy->to.c_str() : copy->from.c_str();
            net_share_link_copy(link, copy->to_remote, local, remote, copy->size, copy->mtime,
                                copy->replace ? NET_SHARE_PUT_REPLACE : 0);
        }
        std::string no_message;
        share_browser_set_message(browser, &no_message);
    }
}

// The right pane's device combo: THIS PICCOLO, or a piccolo to connect to.
// Returns what app_ui.cpp does itself (TOOLS > PAIR for one not paired).
static FileManagerWindowRequest apply_device(FileManagerWindow* window, ShareBrowser* browser,
                                             const FileManagerWindowAction* action, NetShareLink* link,
                                             const NetShareLinkStatus* status, const char* beacon)
{
    bool linked = net_share_link_started(link);
    if (action->device == FileManagerDevice::here)
    {
        if (linked && status->state != NetShareLinkState::idle && status->state != NetShareLinkState::off)
        {
            net_share_link_disconnect(link);
        }
        window->pick = DevicePick{};
        window->checking = false;
        share_browser_set_right_here(browser, true);
        return FileManagerWindowRequest::none;
    }
    if (action->device == FileManagerDevice::none)
    {
        return FileManagerWindowRequest::none;
    }
    if (action->device == FileManagerDevice::found)
    {
        window->pick = device_pick_found(status, action->device_row);
    }
    else if (action->device == FileManagerDevice::paired)
    {
        window->pick = device_pick_paired(status, action->device_row);
    }
    else
    {
        window->pick = device_pick_code();
    }
    window->checking = false;
    if (browser->right_here)
    {
        share_browser_set_right_here(browser, false);
    }
    if (!linked)
    {
        return FileManagerWindowRequest::none;
    }
    if (status->state == NetShareLinkState::ready || status->state == NetShareLinkState::connecting)
    {
        net_share_link_disconnect(link);   // another piccolo now (the connect waits for the close)
    }
    // Picking a paired piccolo connects; one not paired opens TOOLS > PAIR;
    // one known not to give us FILE TRANSFER waits (CONNECT grey, CHECK AGAIN).
    if (window->pick.kind == DevicePickKind::code)
    {
        return FileManagerWindowRequest::pair_internet;
    }
    int32_t found_row = device_pick_found_row(status, &window->pick);
    if (found_row >= 0 && !status->found[static_cast<size_t>(found_row)].paired)
    {
        return FileManagerWindowRequest::pair;
    }
    if (device_pick_denies_share(status, &window->pick))
    {
        return FileManagerWindowRequest::none;
    }
    net_share_link_set_beacon(link, beacon);
    if (found_row >= 0)
    {
        net_share_link_connect(link, window->pick.address, false);
    }
    else if (device_pick_paired_row(status, &window->pick) >= 0)
    {
        net_share_link_connect_paired(link, static_cast<uint32_t>(device_pick_paired_row(status, &window->pick)));
    }
    return FileManagerWindowRequest::none;
}

// Connects to the picked piccolo (CONNECT; CHECK AGAIN skips the grey rule:
// it is how a new grant is learned).
static void connect_pick(const FileManagerWindow* window, NetShareLink* link, const NetShareLinkStatus* status,
                         const char* beacon)
{
    // Across the internet through BEACON SERVER (whatever INTERNET says:
    // that switch is about being reachable here, not reaching others).
    net_share_link_set_beacon(link, beacon);
    if (window->pick.kind == DevicePickKind::found)
    {
        // A device that knows us welcomes us; pairing with a new one is
        // the PAIR window's.
        net_share_link_connect(link, window->pick.address, false);
    }
    else if (device_pick_paired_row(status, &window->pick) >= 0)
    {
        net_share_link_connect_paired(link, static_cast<uint32_t>(device_pick_paired_row(status, &window->pick)));
    }
}

// CHECK AGAIN, every frame while it runs: once connected, the grant it read
// decides (device_pick.h, device_pick_check_ends).
static void follow_check(FileManagerWindow* window, NetShareLink* link, const NetShareLinkStatus* status)
{
    if (!window->checking)
    {
        return;
    }
    switch (device_pick_check_step(status))
    {
    case DevicePickCheck::waiting:
        break;
    case DevicePickCheck::granted:
        window->checking = false;   // FILE TRANSFER now: the pane opens on it
        break;
    case DevicePickCheck::still_denied:
        window->checking = false;
        net_share_link_disconnect(link);   // its grant is kept: CONNECT stays grey
        break;
    case DevicePickCheck::failed:
        window->checking = false;   // didn't connect: the refusal says why
        break;
    }
}

FileManagerWindowRequest file_manager_window_apply(FileManagerWindow* window, ShareBrowser* browser,
                                                   const FileManagerWindowAction* action,
                                                   const NetShareFolders* local_folders, ShareLocalOps* local_ops,
                                                   NetShareLink* link, const NetShareLinkStatus* status,
                                                   const char* beacon)
{
    if (action->actions_open)
    {
        window->actions_open = true;
    }
    if (action->actions_close)
    {
        window->actions_open = false;
    }
    apply_pane(browser, false, &action->local, local_folders);
    apply_pane(browser, true, &action->remote, local_folders);
    if (action->switch_focus)
    {
        share_browser_set_focus(browser, !browser->focus_remote);
    }
    bool remote = browser->focus_remote;

    // The changes and copies asked for: the buttons, the questions' answers.
    std::vector<ShareCopy> copies;
    std::vector<ShareOp> ops;
    if (action->copy || action->move)
    {
        share_browser_copies(browser, !remote, window->with_companions, window->mirror_folders, action->move, &copies);
    }
    share_browser_answer_conflict(browser, action->answer, &copies);
    if (action->rename && share_browser_can_rename(browser, remote))
    {
        std::vector<std::string> paths;
        share_browser_picked_paths(browser, remote, &paths);
        size_t slash = paths.empty() ? std::string::npos : paths[0].rfind('/');
        std::string name = paths.empty() ? std::string() : paths[0].substr(slash == std::string::npos ? 0 : slash + 1);
        window->name_mode = FileManagerNameMode::rename;
        window->name_remote = remote;
        std::snprintf(window->name, sizeof(window->name), "%s", name.c_str());
        window->name_focus = true;
    }
    if (action->new_folder && share_browser_can_make_folder(browser, remote))
    {
        window->name_mode = FileManagerNameMode::new_folder;
        window->name_remote = remote;
        window->name[0] = '\0';
        window->name_focus = true;
    }
    if (action->name_ok)
    {
        std::string name = window->name;
        if (window->name_mode == FileManagerNameMode::rename)
        {
            share_browser_rename(browser, window->name_remote, &name, &ops);
        }
        else if (window->name_mode == FileManagerNameMode::new_folder)
        {
            share_browser_make_folder(browser, window->name_remote, &name, &ops);
        }
    }
    if (action->name_ok || action->name_cancel)
    {
        window->name_mode = FileManagerNameMode::none;
    }
    if (action->remove)
    {
        share_browser_ask_delete(browser, remote, window->with_companions);
    }
    if (action->delete_yes || action->delete_no)
    {
        share_browser_answer_delete(browser, action->delete_yes, &ops);
    }
    file_manager_window_dispatch(browser, &ops, &copies, local_ops, link);

    // A picked piccolo that left the list (or was forgotten) is no longer picked.
    device_pick_follow(&window->pick, status);
    FileManagerWindowRequest request = apply_device(window, browser, action, link, status, beacon);
    if (!net_share_link_started(link))
    {
        return request;   // nothing to connect, copy or cancel on
    }
    follow_check(window, link, status);
    switch (action->press)
    {
    case FileManagerWindowPress::none:
        break;
    case FileManagerWindowPress::pair:
        request = FileManagerWindowRequest::pair;
        break;
    case FileManagerWindowPress::pair_internet:
        request = FileManagerWindowRequest::pair_internet;
        break;
    case FileManagerWindowPress::connect:
        // Never to a device known not to give us FILE TRANSFER (the button
        // is grey then; the status may have changed since it was drawn).
        if (!device_pick_denies_share(status, &window->pick))
        {
            connect_pick(window, link, status, beacon);
        }
        break;
    case FileManagerWindowPress::check_again:
        window->checking = true;
        connect_pick(window, link, status, beacon);
        break;
    case FileManagerWindowPress::disconnect:
        net_share_link_disconnect(link);
        break;
    case FileManagerWindowPress::cancel:
        net_share_link_cancel(link);
        break;
    }
    return request;
}
