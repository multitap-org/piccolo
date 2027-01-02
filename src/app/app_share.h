#pragma once

// FILE MANAGER and TOOLS > PAIR: what this device shares and says about
// itself, the connection both windows use, and FILE MANAGER's glue (PAIR's
// is app_pair.h).
// (app_share.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>
#include <vector>

#include "libretro.h"
#include "net_pairing.h"
#include "net_share_client.h"
#include "net_share_folders.h"
#include "net_share_link.h"
#include "share_browser.h"
#include "share_local_ops.h"
#include "file_manager_window.h"

struct App;

// FILE MANAGER, and the connection TOOLS > PAIR uses too: what app_share.cpp keeps between frames (app->share).
struct AppShare
{
    FileManagerWindow  file_manager_window;   // TOOLS > FILE MANAGER (our folders, and another piccolo granting FILE TRANSFER)
    ShareBrowser       browser;          // what FILE MANAGER browses: the panes, picks, saves and states, questions (share_browser.h)
    ShareLocalOps      local_ops;        // FILE MANAGER's changes on this piccolo, on their own thread (share_local_ops.h)
    std::vector<LocalOpDone>          local_done;
    std::vector<NetShareClientOpDone> ops_done;   // the other piccolo's answers to our changes there
    std::vector<std::string>          busy;       // our files a copy uses now (theirs or ours)
    bool               pad_alternate = false;  // ALTERNATE over FILE MANAGER: ACTIONS opens (next draw)
    uint32_t           folders_revision = 0;   // the settings' revision the folders were read at
    std::string        folders_key;            // ...and what they were (a change sends the panes to the top)
    NetShareFolders    folders;    // this piccolo's shared folders: game folders, saves, states
    NetShareLink       link;       // FILE MANAGER's connection to another piccolo, as its client
    std::string        link_name;  // the NAME the link was last given (net_update follows SETTINGS)
    NetShareLinkStatus status;     // read once per loop while FILE MANAGER is open
    bool               connected = false;   // last loop: connected with FILE TRANSFER granted
    std::string        connected_device;    // ...and to whom (LOAD GAME may have connected to another one since)
    bool               link_lent = false;   // last loop: LOAD GAME had the connection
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

// FILE MANAGER
void open_file_manager_window(App* app);
const NetShareLinkStatus* share_link_status(const App* app);
std::string share_folders_key(const NetShareFolderPaths* paths);
void share_connect_paired(App* app, const uint8_t* key);   // FILE MANAGER, connected to that device
void stop_file_manager(App* app);
void share_update(App* app, ShareTransferLine* line);
void share_pair(App* app, bool internet);
