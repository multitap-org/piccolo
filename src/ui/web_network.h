#pragma once

// NETWORK's two pages in the sidebar: DEVICES (the connections and the paired
// devices) and PAIR. The same states, texts and presses as their windows
// (net_window.h, pair_window.h); the page has no key of a device, only its
// fingerprint. No GUI here.

#include <string>
#include <vector>

#include "localization.h"
#include "net_window.h"
#include "pair_window.h"
#include "pairing.h"
#include "web_page.h"

// The pages' ids: the app fills what is below only while the page is up.
constexpr const char* WEB_PAGE_DEVICES = "network_devices";
constexpr const char* WEB_PAGE_PAIR = "pair";

struct WebNetworkView
{
    const Localization*    strings = nullptr;
    const NetWindowState*  net = nullptr;       // nullptr: DEVICES isn't up
    const char*            off = "";            // why there are no devices to show
    const PairWindow*      window = nullptr;    // nullptr: PAIR isn't up
    const Pairing*         pairing = nullptr;
    const PairWindowState* pair = nullptr;
    const char*            pair_off = "";       // why there is no code to give
};

struct WebNetworkAction
{
    NetWindowAction  net;
    PairWindowAction pair;
    bool        generate_code = false;   // GENERATE A CODE: the process goes there
    bool        enter_code = false;      // ENTER A CODE (pair.press is `pair`)
    bool        typed = false;
    std::string code;                    // ... this one, digits only
};

void web_network_pages(const WebNetworkView* view, std::vector<WebPage>* pages);

// What the page sent about them. False: it is about something else.
bool web_network_set(const WebNetworkView* view, const std::vector<WebPage>* pages, const char* key, const char* text,
                     WebNetworkAction* action);
bool web_network_run(const WebNetworkView* view, const std::vector<WebPage>* pages, const char* key, const char* text,
                     WebNetworkAction* action);
