#include "share_connect.h"

#include <string>

void share_connect_here(ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status)
{
    if (net_share_link_started(link) && status->state != NetShareLinkState::idle && status->state != NetShareLinkState::off)
    {
        net_share_link_disconnect(link);
    }
    *connect = ShareConnect{};
}

// Connects to the picked piccolo.
static void connect_pick(const ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status,
                         const char* beacon)
{
    // Across the internet through BEACON SERVER (whatever INTERNET says:
    // that switch is about being reachable here, not reaching others).
    net_share_link_set_beacon(link, beacon);
    if (connect->pick.kind == DevicePickKind::found)
    {
        // A device that knows us welcomes us; pairing with a new one is
        // the PAIR window's.
        net_share_link_connect(link, connect->pick.address, false);
        return;
    }
    int32_t row = device_pick_paired_row(status, &connect->pick);
    if (row >= 0)
    {
        net_share_link_connect_paired(link, static_cast<uint32_t>(row));
    }
}

ShareConnectNeeds share_connect_pick(ShareConnect* connect, const DevicePick* pick, NetShareLink* link,
                                     const NetShareLinkStatus* status, const char* beacon)
{
    connect->pick = *pick;
    connect->checking = false;
    if (!net_share_link_started(link))
    {
        return ShareConnectNeeds::nothing;
    }
    if (status->state == NetShareLinkState::ready || status->state == NetShareLinkState::connecting)
    {
        net_share_link_disconnect(link);   // another piccolo now (the connect waits for the close)
    }
    if (connect->pick.kind == DevicePickKind::code)
    {
        return ShareConnectNeeds::pair_internet;
    }
    int32_t found_row = device_pick_found_row(status, &connect->pick);
    if (found_row >= 0 && !status->found[static_cast<size_t>(found_row)].paired)
    {
        return ShareConnectNeeds::pair;
    }
    share_connect_start(connect, link, status, beacon);
    return ShareConnectNeeds::nothing;
}

void share_connect_start(const ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status,
                         const char* beacon)
{
    if (!device_pick_denies_share(status, &connect->pick))
    {
        connect_pick(connect, link, status, beacon);
    }
}

void share_connect_check(ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status, const char* beacon)
{
    connect->checking = true;
    connect_pick(connect, link, status, beacon);
}

void share_connect_update(ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status)
{
    device_pick_follow(&connect->pick, status);
    if (!connect->checking || !net_share_link_started(link))
    {
        return;
    }
    switch (device_pick_check_step(status))
    {
    case DevicePickCheck::waiting:
        break;
    case DevicePickCheck::granted:
        connect->checking = false;   // FILE TRANSFER now: the pane opens on it
        break;
    case DevicePickCheck::still_denied:
        connect->checking = false;
        net_share_link_disconnect(link);   // its grant is kept: CONNECT stays grey
        break;
    case DevicePickCheck::failed:
        connect->checking = false;   // didn't connect: the refusal says why
        break;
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

void share_dispatch(ShareBrowser* browser, const std::vector<ShareOp>* ops, const std::vector<ShareCopy>* copies,
                    ShareLocalOps* local_ops, NetShareLink* link)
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
