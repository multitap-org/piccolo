#pragma once

// The pairing process of TOOLS > PAIR..., with no GUI. Its steps are
// multitap-net's (net_pair_flow.h, shared with piccoletto): NetPairTry for PAIR
// A DEVICE, NetPairOffer for GENERATE PAIRING CODE and a device's request. What
// stays piccolo's is around them: the device picked on the list, the ticks of
// PAIR A DEVICE's last screen, how a shown code that ran out is shown, PAIRED
// WITH's name as the list calls it, FORGET's notice, the texts (by the
// library's keys) and the window's news. The window (pair_window.h) shows it
// and passes the presses on; a request can be answered from a card over the
// game with the window closed, and the network's events (app_net.cpp) land here.
//
// The device that receives a pairing request has the code and grants (it
// shows the code with its PERMISSIONS ticks); the device that starts types it.
// One pairing sets both directions: the side that typed ticks what the other
// may use here on its last screen.
//
// PAIR A DEVICE (this piccolo starts; FILE TRANSFER's connection, NetShareLink):
//   list      the devices on this network that offer something we use, or
//             ENTER A CODE (across the internet)
//   typing    the code shown on the device (the picked one pops it up), or on
//             the other device (its GENERATE PAIRING CODE); a wrong code goes
//             back here, the device shows a new one
//   checking  the code typed is being checked
//   done      paired: the ticks for what the device may use here, and what it
//             lets us use; DONE sends the ticks
// It learns what happened from the connection's events
// (net_share_link_take_events), every frame, so a refusal within one frame is
// never lost.
//
// GENERATE PAIRING CODE (a device comes to this one; the NetAccess):
//   shown     our code, PERMISSIONS (whoever types it gets them, kept to what
//             it uses); it waits on this network and on the beacon
//   request   a device on this network picked us in its PAIR A DEVICE: its
//             name, kind and build, our code for it, PERMISSIONS (what it
//             uses; FILE TRANSFER and SETTINGS off for an unsigned build).
//             One at a time: another asks again on its own once this one is done.
//   done      paired: the two directions (what the device lets us use shows
//             once it says)
//
// Every waiting step gives up after NET_PAIR_WAIT_SECONDS (5 minutes): back to
// its start, with the timed-out notice. PAIR A DEVICE's wait is timed here
// (pairing_expire), from the press; GENERATE PAIRING CODE's request and shown
// code by the NetAccess, whose events end them (request_expired,
// code_expired). PAIR A DEVICE refused by the other side keeps the reason:
// its notice and the list say it in words; without a reason it is the failed
// notice. A shown code that runs out leaves the window open on it, saying so
// (shown_gone), with NEW CODE.
//
// The network's events change only this struct. What the window does about
// them (opening on a pairing) it learns from `news`: bits the events set,
// which pair_window_update reads and clears on its next call, each consumed
// once. Clocks here are SDL_GetTicks() milliseconds; the library's are those
// in seconds.

#include <cstdint>
#include <string>
#include <vector>

#include "net_access.h"
#include "net_pair_flow.h"
#include "net_pairing.h"
#include "net_service.h"
#include "net_share_link.h"
#include "piccolo_strings.h"   // generated: enum class Str (the texts are ids here, no GUI)

constexpr uint64_t PAIRING_WAIT_MS = static_cast<uint64_t>(NET_PAIR_WAIT_SECONDS) * 1000;   // a waiting step gives up after this (net_pairing.h)
// GENERATE PAIRING CODE's ticks before anyone typed it (the mockup's): all we
// offer but GAMEPAD (someone across the internet playing with our pads is
// rarely what's meant).
constexpr NetCaps PAIRING_SHOWN_DEFAULT = NET_CAP_STREAM | NET_CAP_SETTINGS | NET_CAP_SHARE;

// Bits of Pairing::news.
constexpr uint32_t PAIRING_NEWS_PAIRED = 1u << 0;         // a device paired (offer.done): the window opens on GENERATE PAIRING CODE

struct Pairing
{
    // PAIR A DEVICE: the steps (net_pair_flow.h).
    NetPairTry      try_;
    // DISCOVER DEVICES' pick, by address and port: the list's rows move as
    // devices come and go, and every install is called PICCOLO, so neither a
    // row nor a name says which device was meant. Dropped when that address
    // leaves the list (pairing_follow).
    bool            picked = false;
    NetAddress      picked_address;
    NetCaps         ticks = 0;              // done: what it may use here (DONE sends them)
    // The connection's events of one frame (net_share_link_take_events swaps
    // its buffer with this one: after the first frames neither allocates).
    std::vector<NetClientEvent> events;

    // GENERATE PAIRING CODE: the shown code, the request, PAIRED WITH.
    NetPairOffer    offer = {.shown_grants = PAIRING_SHOWN_DEFAULT};
    // Why the last shown code went by itself (timed_out, too_many_wrong;
    // none: no code went): the window stays on it, says so (PAIRING TIMED
    // OUT) and offers NEW CODE instead of making one at once (c16).
    NetPairNotice   shown_gone = NetPairNotice::none;
    std::string     done_name;              // PAIRED WITH: the device as the list calls it

    // FORGET (DEVICES) couldn't tell the device: REMOVE THIS DEVICE ON IT TOO,
    // a card from then (0: none). The last forget_count seen: a different one
    // is a new result, shown once.
    uint64_t        forget_notice_ms = 0;
    uint32_t        forget_seen = 0;

    uint32_t        news = 0;               // PAIRING_NEWS_*: set by the network's events, consumed by the window
};

// --- Texts ---------------------------------------------------------------------
// By the keys multitap-net gives (net_client_refusal_key, net_pair_try_notice_key,
// net_pair_offer_notice_key, net_pair_wrong_code_key), the same keys piccoletto
// uses, so the words can't drift; strings.txt has one entry per key.

// Why a connection to another device ended, in words: the one mapping for
// PAIR and FILE TRANSFER. `none` (and a key strings.txt lacks) falls back to
// COULDN'T CONNECT.
Str pairing_refusal_text(NetClientRefusal refusal);
// Why the last PAIR A DEVICE try ended (the list says it until PAIR again):
// a refusal's words, but REMOVE THIS DEVICE ON IT FIRST for unknown_host;
// PAIRING TIMED OUT, PAIRING FAILED.
Str pairing_try_notice_text(const Pairing* pairing);
// Why our shown code went by itself (shown_gone), in words: PAIRING TIMED
// OUT, or TOO MANY WRONG PAIRING ATTEMPTS.
Str pairing_shown_gone_text(const Pairing* pairing);
// The line under the boxes after a wrong code (NetPairTry::wrong).
Str pairing_wrong_code_text();
// The notice card: the latest of PAIR A DEVICE's notice, GENERATE PAIRING
// CODE's and FORGET's, when it came and its words (`text` nullptr: not
// looked up). False: none.
bool pairing_notice_card(const Pairing* pairing, Str* text, uint64_t* since_ms);

// --- The state ---------------------------------------------------------------

// PAIR A DEVICE back to its list (its notice stays), without touching the
// connection: the pick and the ticks go.
void pairing_reset_device(Pairing* pairing);
// Everything back to its start, but the request, the notices and what news is
// waiting (the window opens: nothing of an earlier step stays).
void pairing_reset_for_window(Pairing* pairing);

// One event of PAIR A DEVICE's connection (pairing_follow takes them; a test
// gives them itself): net_pair_try_take, and on `paired` the last screen's
// ticks: the default for what it uses (default_ticks), or, for a device that
// knew us, its grants stored in `status` (by key; nullptr: the default).
NetPairTryNews pairing_take_client_event(Pairing* pairing, const NetClientEvent* event,
                                         const NetShareLinkStatus* status, uint64_t now_ms);
// Every frame, the window open or not: the connection's events in order
// (`link` not started: none), and while done, what the device lets us use from
// `status` (the link passes no `caps` events). On the list, a pick whose
// address left `status`'s list is dropped (nullptr: kept). The window answers
// what is returned: ended if the try ended, else paired, code_wrong,
// code_asked, none.
NetPairTryNews pairing_follow(Pairing* pairing, NetShareLink* link, const NetShareLinkStatus* status,
                              uint64_t now_ms);

// FORGET's end (DEVICES): when the link's forget_count is not the one seen last, a
// result that only reached our own list (here_only) gives the notice REMOVE THIS
// DEVICE ON IT TOO, once; told gives none. Called every frame, the window open or not.
void pairing_note_forget(Pairing* pairing, const NetShareLinkStatus* link, uint64_t now_ms);

// --- PAIR A DEVICE's presses, on FILE TRANSFER's connection -------------------
// (`link` not started: its calls fail.)

// A device picked in DISCOVER DEVICES (kept by its address).
void pairing_pick(Pairing* pairing, const NetShareLinkFound* found);
void pairing_unpick(Pairing* pairing);
// The device picked, in `link`'s list as it is now; nullptr if none is
// picked or it is no longer there.
const NetShareLinkFound* pairing_picked(const Pairing* pairing, const NetShareLinkStatus* link);

// PAIR on a device found on this network: it pops its code up for us to type.
// `now_ms`: the press, where PAIRING_WAIT_MS counts from (typing included). A
// connect that can't start ends the try at once (refused, COULDN'T CONNECT):
// false.
bool pairing_start_with_device(Pairing* pairing, const NetShareLinkFound* found, NetShareLink* link, uint64_t now_ms);
// PAIR on ENTER A CODE: across the internet, the code first, then the
// connection. `now_ms` as above.
void pairing_start_with_code(Pairing* pairing, uint64_t now_ms);
// PAIR (or Enter) with the code typed; `beacon`: BEACON SERVER (set on the
// link before pairing through it, as FILE TRANSFER does).
void pairing_submit_code(Pairing* pairing, const char* typed, NetShareLink* link, const char* beacon);
// The ticks on the last screen changed.
void pairing_set_ticks(Pairing* pairing, NetCaps ticks);
// DONE: what the device just paired may use here, told to it by its key in
// `status` as it is now.
void pairing_apply_ticks(Pairing* pairing, NetShareLink* link, const NetShareLinkStatus* status);
// CANCEL, CLOSE, DONE: back to the list. A code given up closes the
// connection; a pairing done too, unless `share_open` (FILE TRANSFER uses it).
void pairing_leave_device(Pairing* pairing, NetShareLink* link, bool share_open);

// --- GENERATE PAIRING CODE's presses, on the NetAccess ------------------------
// (under the network lock; `access` nullptr: networking is off, only the state changes.)

// A code for this mode, with the ticks it has.
void pairing_show_code(Pairing* pairing, NetAccess* access, uint64_t now_ms);
// NEW CODE, after the last one went by itself (shown_gone): another one.
void pairing_new_code(Pairing* pairing, NetAccess* access, uint64_t now_ms);
// Our own code goes (its mode left, the window closed); its ticks stay for
// the next one. Why the last one went is forgotten too.
void pairing_end_shown(Pairing* pairing, NetAccess* access);
// PAIRED WITH is dismissed.
void pairing_end_done(Pairing* pairing);
// The ticks of the request from `peer` (still the one showing) changed.
void pairing_set_request_grants(Pairing* pairing, NetAccess* access, uint32_t peer, NetCaps grants);
// The shown code's ticks changed.
void pairing_set_shown_grants(Pairing* pairing, NetAccess* access, NetCaps grants);
// The request is refused (CANCEL, CLOSE): the device stops asking (it may ask again).
void pairing_refuse_request(Pairing* pairing, NetAccess* access);
// Networking stopped (turned off, or the listener restarted): the request
// and the shown code belonged to the NetAccess that's gone.
void pairing_network_stopped(Pairing* pairing);

// --- Time-outs ----------------------------------------------------------------

// Every frame, after the presses: PAIR A DEVICE waiting past PAIRING_WAIT_MS
// since its press goes back to its list with the timed-out notice (the link
// closed). True if it did. (GENERATE PAIRING CODE's waits are the NetAccess's:
// its events.)
bool pairing_expire(Pairing* pairing, NetShareLink* link, uint64_t now_ms);

// --- The NetAccess's events for GENERATE PAIRING CODE (under the network lock) --

// One NetAccess event (net_pair_offer_take: a request, paired, granted, a
// request's closed or time-out, too many wrong codes, our code's end; the rest
// are ignored). `name`: the device as the list calls it now (PAIRED WITH).
// PAIRED WITH sets PAIRING_NEWS_PAIRED; a shown code that went by itself sets
// shown_gone. Returns the library's NET_PAIR_NEWS_* bits.
uint32_t pairing_take_access_event(Pairing* pairing, const NetAccessEvent* event, const char* name, uint64_t now_ms);
