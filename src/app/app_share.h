#pragma once

// FILE TRANSFER and TOOLS > PAIR: what this device shares and says about
// itself, the connection both windows use, and their glue.
// (app_share.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <vector>

#include "libretro.h"
#include "net_pairing.h"
#include "net_share_client.h"
#include "net_share_folders.h"
#include "net_share_link.h"
#include "pair_window.h"
#include "pairing.h"
#include "share_browser.h"
#include "share_window.h"

struct App;

// FILE TRANSFER and TOOLS > PAIR: what app_share.cpp keeps between frames (app->share).
struct AppShare
{
    PairWindow         pair_window;      // TOOLS > PAIR (our code, to be let into another piccolo)
    Pairing            pairing;          // what TOOLS > PAIR is doing: the process, without the window (pairing.h)
    ShareWindow        share_window;     // TOOLS > SHARE (files with another piccolo granting FILE TRANSFER)
    ShareBrowser       browser;          // what FILE TRANSFER browses: the panes, saves and states, conflicts (share_browser.h)
    NetShareFolders    folders;    // this piccolo's shared folders: game folders, saves, states
    NetShareLink       link;       // SHARE's connection to another piccolo, as its client
    NetShareLinkStatus status;     // read once per loop while SHARE is open
    bool               connected = false;   // last loop: connected with FILE TRANSFER (SHARE) granted
    std::vector<NetShareClientDone> done;
    uint32_t           rate_id = 0;    // the copy the rate is measured for
    uint64_t           rate_done = 0;
    uint64_t           rate_ticks = 0;
    uint32_t           rate_kbps = 0;
    NetDeviceInfo net_info;              // this device, as the hello tells it (net_device_info)
    bool       net_proof_tried = false;  // the build proof was looked for (net_device_info)
};

// This device, and the connection both windows use
void share_folder_paths(const App* app, NetShareFolderPaths* paths);
const NetDeviceInfo* net_device_info(App* app);
bool start_share_link(App* app);

// TOOLS > PAIR and pairing requests
void pair_update(App* app);
void pair_apply(App* app, const PairWindowAction* action);
void pair_expire(App* app);
bool pair_request_in_game(const App* app);
bool pair_accept_held(const App* app);

// FILE TRANSFER
void open_share_window(App* app);
void share_update(App* app, ShareTransferLine* line);
void share_pair(App* app, bool internet);
