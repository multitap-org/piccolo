#pragma once

// FILE MANAGER's connection to another piccolo, with no GUI: the piccolo
// picked for the right pane (device_pick.h), connecting to it, CHECK AGAIN,
// and the changes and copies the browser built, handed out to this piccolo's
// folders or to the connection. The window (file_manager_window.h) draws from
// ShareConnect and calls these from its apply.
// (tests/share_connect_test.cpp)

#include <vector>

#include "device_pick.h"
#include "net_share_link.h"
#include "share_browser.h"
#include "share_local_ops.h"

struct ShareConnect
{
    // The right pane's device when it isn't THIS PICCOLO (browser->right_here):
    // a piccolo on this network, a paired one across the internet, or ENTER A
    // CODE. Held by address or key, not by row: the lists change while shown.
    DevicePick pick;
    // CHECK AGAIN: connected to the picked piccolo only to read what it
    // gives us now; disconnected at once if it's still no FILE TRANSFER.
    bool       checking = false;
};

// What a pick needs before it can connect: TOOLS > PAIR, which the app opens.
enum class ShareConnectNeeds
{
    nothing,
    pair,            // on the picked piccolo (on the LAN)
    pair_internet,   // across the internet
};

// In every function: `link` not started, nothing goes to the connection;
// `status`: its last status; `beacon`: BEACON SERVER.

// THIS PICCOLO on the right: nothing picked, and the connection ends.
void share_connect_here(ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status);
// Another piccolo picked: a paired one connects at once; one known not to
// give us FILE TRANSFER waits (CONNECT grey, CHECK AGAIN).
ShareConnectNeeds share_connect_pick(ShareConnect* connect, const DevicePick* pick, NetShareLink* link,
                                     const NetShareLinkStatus* status, const char* beacon);
// CONNECT: never to a piccolo known not to give us FILE TRANSFER (the button
// is grey then; the status may have changed since it was drawn).
void share_connect_start(const ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status,
                         const char* beacon);
// CHECK AGAIN: connects whatever is known (it is how a new grant is learned).
void share_connect_check(ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status, const char* beacon);
// Every frame: a picked piccolo that left its list is no longer picked, and
// once CHECK AGAIN is connected, the grant it read decides.
void share_connect_update(ShareConnect* connect, NetShareLink* link, const NetShareLinkStatus* status);

// The changes and copies the browser built: on this piccolo to `local_ops`,
// on the other one to `link` (MOVEs are kept in the browser until their copy
// ends). Also for what a copy's end brings (a MOVE's delete: app_share.cpp).
void share_dispatch(ShareBrowser* browser, const std::vector<ShareOp>* ops, const std::vector<ShareCopy>* copies,
                    ShareLocalOps* local_ops, NetShareLink* link);
