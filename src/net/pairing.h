#pragma once

// The pairing process of TOOLS > PAIR..., with no GUI: which step it is in,
// with whom, the request received, the code we show, the permissions both
// ways, the device's key, the time-outs and the outcome notice. The window
// (pair_window.h) shows it and passes the presses on; a request can be
// answered from a card over the game with the window closed, and the
// network's events (app_net.cpp) land here.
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
// Every waiting step gives up after PAIRING_WAIT_MS (5 minutes at most): back
// to its start, with the timed-out notice. PAIR A DEVICE's wait is timed here
// (pairing_expire), from the press; GENERATE PAIRING CODE's request and shown
// code by the NetAccess, whose events end them. PAIR A DEVICE refused by the other
// side keeps the reason (`refusal`): its notice and the list say it in words
// (pairing_try_refusal_text); without a reason it is the failed notice.
//
// The network's events change only this struct. What the window does about
// them (opening on a pairing) it learns from `news`: bits the events set,
// which pair_window_update reads and clears on its next call, each consumed
// once. A shown code that runs out leaves the window open on it, saying so
// (PairShown::gone), with NEW CODE.

#include <cstdint>
#include <string>

#include "net_access.h"
#include "net_pairing.h"
#include "net_service.h"
#include "net_share_link.h"
#include "piccolo_strings.h"   // generated: enum class Str (the texts are ids here, no GUI)

constexpr uint64_t PAIRING_WAIT_MS = static_cast<uint64_t>(NET_PAIR_WAIT_SECONDS) * 1000;   // a waiting step gives up after this (net_pairing.h)
// A request gone this close to PAIRING_WAIT_MS after its last ask is taken
// for the NetAccess's time-out (pairing_request_gone): the event reaches us a
// little after the NetAccess's clock started (a frame, a busy loop).
constexpr uint64_t PAIRING_REQUEST_EXPIRY_SLACK_MS = 5000;
// GENERATE PAIRING CODE's ticks before anyone typed it (the mockup's): all we
// offer but GAMEPAD (someone across the internet playing with our pads is
// rarely what's meant).
constexpr NetCaps PAIRING_SHOWN_DEFAULT = NET_CAP_STREAM | NET_CAP_SETTINGS | NET_CAP_SHARE;

enum class PairDevicePhase : uint8_t
{
    list,       // DISCOVER DEVICES
    typing,     // TYPE THE CODE SHOWN ON ...
    checking,   // the code typed is being checked
    done,       // PAIRED WITH: the ticks for it
};

// Why the last pairing step went back to its start, as a notification card.
enum class PairNotice : uint8_t
{
    none,
    timed_out,   // PAIRING TIMED OUT
    failed,      // PAIRING FAILED: PAIR A DEVICE ended with no reason given
    refused,     // PAIR A DEVICE ended on the other side's answer: Pairing::refusal says which
    too_many_wrong,   // TOO MANY WRONG PAIRING ATTEMPTS: our shown code was ended, or a device typed 5 wrong codes for it
    forget_here_only,   // FORGET (DEVICES) couldn't tell the device: REMOVE THIS DEVICE ON IT TOO
};

// GENERATE PAIRING CODE's own code, shown before anyone typed it.
struct PairShown
{
    bool     active = false;
    char     code[NET_PAIR_CODE_DIGITS + 1] = {};
    NetCaps  grants = PAIRING_SHOWN_DEFAULT;
    // Why the last code went by itself (timed_out, too_many_wrong; none: no
    // code went): the window stays on it, says so (PAIRING TIMED OUT) and
    // offers NEW CODE instead of making one at once.
    PairNotice gone = PairNotice::none;
};

// A device asking to pair on this network (NetAccessEventType::pairing_requested).
struct PairRequest
{
    bool        active = false;
    bool        fresh = false;     // just came (or came back with a new code): the window is raised for it
    bool        retry = false;     // the last code typed there was wrong (a new one now)
    uint32_t    peer = 0;
    char        name[NET_DEVICE_NAME_MAX + 1] = {};
    NetAppKind  kind = NetAppKind::piccolo;
    bool        signed_build = false;
    NetCaps     uses = 0;
    char        code[NET_PAIR_CODE_DIGITS + 1] = {};
    NetCaps     grants = 0;        // the ticks
    uint64_t    since_ms = 0;      // when it came: its card slides in from then
    uint64_t    asked_ms = 0;      // its last ask (a new code too): the NetAccess's wait restarts there
};

// Bits of Pairing::news.
constexpr uint32_t PAIRING_NEWS_PAIRED = 1u << 0;         // a device paired (code_done): the window opens on GENERATE PAIRING CODE

struct Pairing
{
    // PAIR A DEVICE.
    PairDevicePhase phase = PairDevicePhase::list;
    // DISCOVER DEVICES' pick, by address and port: the list's rows move as
    // devices come and go, and every install is called PICCOLO, so neither a
    // row nor a name says which device was meant. Dropped when that address
    // leaves the list (pairing_follow).
    bool            picked = false;
    NetAddress      picked_address;
    bool            internet = false;       // typing / checking across the internet (no device picked)
    bool            wrong = false;          // the last code was wrong: WRONG CODE...
    std::string     host_name;              // typing / checking / done: who
    NetAppKind      host_kind = NetAppKind::piccolo;
    bool            host_signed = false;
    NetCaps         host_uses = 0;
    NetCaps         given = 0;              // done: what it lets us use
    NetCaps         ticks = 0;              // done: what it may use here
    int32_t         device = -1;            // done: its index in the status' `paired` when it connected (>= 0: a device was paired)
    uint8_t         device_key[NET_KEY_SIZE] = {};   // done: its key; DONE looks the index up again (the list may have changed)
    bool            newly_paired = false;
    // The link took this try's connect (its call returned true; it was
    // connecting from that moment, under its lock): its next idle is this
    // try's end. Set by the call, not by a follow seeing connecting, which a
    // refusal within one frame skips (connecting -> idle between two follows).
    bool            connection_started = false;
    uint64_t        device_since_ms = 0;    // typing / checking since: the PAIR / ENTER A CODE press (its start stamps it)
    // Why the last try ended (none: no reason, or a new try started). Kept
    // past the reset to the list, so the list can say it until PAIR again.
    NetClientRefusal refusal = NetClientRefusal::none;

    // GENERATE PAIRING CODE.
    PairShown       shown;
    PairRequest     request;
    bool            code_done = false;      // PAIRED WITH: who, and the two directions
    std::string     done_name;
    NetAppKind      done_kind = NetAppKind::piccolo;
    NetCaps         done_here = 0;
    NetCaps         done_there = 0;
    bool            done_there_known = false;
    uint32_t        done_peer = 0;

    PairNotice      notice = PairNotice::none;
    uint64_t        notice_ms = 0;          // when it came: its card shows for a few seconds
    // The last FORGET's count (NetShareLinkStatus::forget_count) pairing_note_forget saw:
    // a different one is a new result, shown once.
    uint32_t        forget_seen = 0;

    uint32_t        news = 0;               // PAIRING_NEWS_*: set by the network's events, consumed by the window
};

// What pairing_follow found that the window must answer.
enum class PairingFollowed : uint8_t
{
    nothing,
    code_wrong,   // checking went back to typing: the boxes are emptied and take the keyboard
    failed,       // PAIR A DEVICE went back to its list (PAIRING FAILED): the window's picks go too
};

// --- Texts ---------------------------------------------------------------------

// Why a connection to another device ended, in words: the one mapping for
// PAIR and FILE TRANSFER, through multitap-net's key for each refusal
// (net_client_refusal_key), the keys piccoletto uses too, so the words can't
// drift. `none` (and a key strings.txt lacks) falls back to COULDN'T CONNECT.
Str pairing_refusal_text(NetClientRefusal refusal);
// Why a PAIR A DEVICE try ended: the refusal's words, except unknown_host,
// which there means the device still lists this one (we forgot it, it
// wasn't told): REMOVE THIS DEVICE ON IT FIRST, piccoletto's words.
Str pairing_try_refusal_text(NetClientRefusal refusal);
// The notice's words (its card): for `refused`, the try's
// (pairing_try_refusal_text).
Str pairing_notice_text(const Pairing* pairing);
// Why our shown code went by itself (PairShown::gone), in words: PAIRING
// TIMED OUT, or the too-many-wrong notice's.
Str pairing_shown_gone_text(const Pairing* pairing);

// --- The state ---------------------------------------------------------------

// PAIR A DEVICE back to its list.
void pairing_reset_device(Pairing* pairing);
// Everything back to its start, but the request, the notice and what news is
// waiting (the window opens: nothing of an earlier step stays).
void pairing_reset_for_window(Pairing* pairing);

// Every frame the window is open, before it reacts: follows PAIR A DEVICE's
// typing / checking / done from FILE TRANSFER's connection (`link`; nullptr:
// nothing). A failed one goes back to its list with its notice. On the list,
// a pick whose address left the list is dropped. The window answers what is
// returned.
PairingFollowed pairing_follow(Pairing* pairing, const NetShareLinkStatus* link, uint64_t now_ms);

// FORGET's end (DEVICES): when the link's forget_count is not the one seen last, a
// result that only reached our own list (here_only) gives the notice REMOVE THIS
// DEVICE ON IT TOO, once; told gives none. Called every frame, the window open or not.
void pairing_note_forget(Pairing* pairing, const NetShareLinkStatus* link, uint64_t now_ms);

// --- PAIR A DEVICE's presses, on FILE TRANSFER's connection -------------------
// (`link` not started: only the state changes.)

// A device picked in DISCOVER DEVICES (kept by its address).
void pairing_pick(Pairing* pairing, const NetShareLinkFound* found);
void pairing_unpick(Pairing* pairing);
// The device picked, in `link`'s list as it is now; nullptr if none is
// picked or it is no longer there.
const NetShareLinkFound* pairing_picked(const Pairing* pairing, const NetShareLinkStatus* link);

// PAIR on a device found on this network: it pops its code up for us to type.
// `now_ms`: the press, where PAIRING_WAIT_MS counts from (typing included).
void pairing_start_with_device(Pairing* pairing, const NetShareLinkFound* found, NetShareLink* link, uint64_t now_ms);
// PAIR on ENTER A CODE: across the internet, the code first, then the
// connection. `now_ms` as above.
void pairing_start_with_code(Pairing* pairing, uint64_t now_ms);
// PAIR (or Enter) with the code typed; `beacon`: BEACON SERVER.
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
void pairing_show_code(Pairing* pairing, NetAccess* access);
// NEW CODE, after the last one went by itself (PairShown::gone): another one.
void pairing_new_code(Pairing* pairing, NetAccess* access);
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

// --- Time-outs ----------------------------------------------------------------

// Every frame, after the presses: PAIR A DEVICE waiting past PAIRING_WAIT_MS
// since its press goes back to its list with the timed-out notice (the link
// closed). True if it did. (GENERATE PAIRING CODE's waits are the NetAccess's:
// pairing_code_expired, pairing_request_gone.)
bool pairing_expire(Pairing* pairing, NetShareLink* link, uint64_t now_ms);

// --- The NetAccess's events for GENERATE PAIRING CODE (under the network lock) --

// A device asks on this network: a request (one at a time: another one asks
// again on its own once this one is done). Asking again from the same peer
// keeps the ticks. `now_ms`: when it came (its card; its wait, which the
// NetAccess restarts at every ask).
void pairing_take_request(Pairing* pairing, const NetAccessEvent* event, uint64_t now_ms);
// A device paired (`name`: as the list calls it now): PAIRED WITH, if it was
// the request or our shown code (news: PAIRING_NEWS_PAIRED).
void pairing_paired(Pairing* pairing, const NetAccessEvent* event, const char* name);
// The device just paired says what it lets us use there.
void pairing_granted(Pairing* pairing, const NetAccessEvent* event);
// The shown code's time ran out on the NetAccess: the timed-out notice.
void pairing_code_expired(Pairing* pairing, uint64_t now_ms);
// The shown code got too many wrong guesses in total and the NetAccess ended
// it (NET_PAIR_SHOWN_CODE_MAX_FAILURES): the too-many-wrong notice (the
// library asks that the user be told why); the user shows a new one.
void pairing_code_ended(Pairing* pairing, uint64_t now_ms);
// A request ended without pairing (it cancelled, left, failed, or the
// NetAccess's wait ran out: then the timed-out notice, told apart by its
// age, PAIRING_REQUEST_EXPIRY_SLACK_MS).
void pairing_request_gone(Pairing* pairing, uint32_t peer, uint64_t now_ms);
// A device typed too many wrong codes for the code shown (the code stays):
// the too-many-wrong notice, the same words as a code ended for it.
void pairing_failed(Pairing* pairing, uint64_t now_ms);
// Networking stopped (turned off, or the listener restarted): the request
// and the shown code belonged to the NetAccess that's gone.
void pairing_network_stopped(Pairing* pairing);
