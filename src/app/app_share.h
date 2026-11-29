#pragma once

// FILE TRANSFER and TOOLS > PAIR: what this device shares and says about
// itself, the connection both windows use, and their glue.
// (app_share.cpp; each function's comment is at its definition.)

#include "app_types.h"

struct App;

// FILE TRANSFER and TOOLS > PAIR: what app_share.cpp keeps between frames (app->share).
struct AppShare
{
    PairWindow         pair_window;      // TOOLS > PAIR (our code, to be let into another piccolo)
    ShareWindow        share_window;     // TOOLS > SHARE (files with another piccolo granting FILE TRANSFER)
    NetShareFolders    share_folders;    // this piccolo's shared folders: game folders, saves, states
    NetShareLink       share_link;       // SHARE's connection to another piccolo, as its client
    NetShareLinkStatus share_status;     // read once per loop while SHARE is open
    bool               share_connected = false;   // last loop: connected with FILE TRANSFER (SHARE) granted
    std::vector<NetShareClientDone> share_done;
    uint32_t           share_rate_id = 0;    // the copy the rate is measured for
    uint64_t           share_rate_done = 0;
    uint64_t           share_rate_ticks = 0;
    uint32_t           share_rate_kbps = 0;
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
