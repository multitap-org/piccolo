#pragma once

// REMOTE PLAY's guest links: the link, its card on the beacon, the window;
// and piccolo:// links handed to piccolo (a guest link among them).
// (app_guest.cpp; each function's comment is at its definition.)

#include <string>

#include "guest_session.h"
#include "guest_window.h"
#include "net_access.h"
#include "net_guest.h"
#include "net_host.h"
#include "qr_view.h"

struct App;

// REMOTE PLAY's guest links: what app_guest.cpp keeps between frames (app->guest).
struct AppGuest
{
    GuestSession   session;            // the guest link: what it's for, its card, its guests (guest_session.h)
    GuestWindow    guest_window;       // TOOLS > REMOTE PLAY (guest links)
    // A COPY with no clipboard: the text card (text_card_window.h) shows it.
    bool           text_card_open = false;
    std::string    text_card_text;
    QrView         text_card_qr;
    char       name[NET_MAX_PEERS][NET_GUEST_MAX_NAME + 1] = {};   // each guest's name: `closed` comes after
                                                                              // the peer was reset, with no name
};

// The link and its card
void open_guest_window(App* app);
void guest_prepare(App* app);
void guest_apply(App* app, const GuestWindowAction* action);
void guest_make_link(App* app);
void guest_end(App* app, NetAccess* access);
void guest_update_locked(App* app);

// piccolo:// links
void handle_links(App* app);
