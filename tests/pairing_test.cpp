// Checks the pairing process of TOOLS > PAIR (pairing.h) with no window and
// no network: PAIR A DEVICE following FILE TRANSFER's connection (a wrong
// code, the ticks of DONE, a connection that dropped), the time-outs, and the
// NetAccess's events for GENERATE PAIRING CODE.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "net_host.h"
#include "net_noise.h"
#include "pairing.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint64_t NOW = 10000;

// A Pairing typing a code for a device on this network, PAIR pressed at NOW.
static void start_typing(Pairing* pairing)
{
    *pairing = {};
    NetShareLinkFound found;
    found.name = "LIVING ROOM";
    found.kind = NetAppKind::piccolo;
    NetShareLink link;   // never started: nothing is connected
    pairing_start_with_device(pairing, &found, &link, NOW);
    // As if the link took the connect, as a started one does
    // (test_one_frame_refusal makes the real call).
    pairing->connection_started = true;
}

static NetShareLinkFound found_at(const char* name, const char* ip, uint16_t port)
{
    NetShareLinkFound found;
    found.name = name;
    net_address_from_text(ip, port, &found.address);
    return found;
}

static NetShareLinkStatus connecting_status()
{
    NetShareLinkStatus link;
    link.state = NetShareLinkState::connecting;
    link.code_needed = true;
    link.host_name = "LIVING ROOM";
    return link;
}

static NetShareLinkStatus ready_status(bool signed_build, bool newly_paired)
{
    NetShareLinkStatus link;
    link.state = NetShareLinkState::ready;
    link.host_name = "LIVING ROOM";
    link.host_kind = NetAppKind::piccolo;
    link.host_signed = signed_build;
    link.host_uses = NET_CAP_GAMEPAD | NET_CAP_STREAM | NET_CAP_SHARE | NET_CAP_SETTINGS;
    link.caps = NET_CAP_SHARE;
    link.newly_paired = newly_paired;
    link.device = 0;
    link.host_key[0] = 7;
    return link;
}

static NetAccessEvent request_event(uint32_t peer, const char* name, const char* code, NetCaps caps)
{
    NetAccessEvent event;
    event.type = NetAccessEventType::pairing_requested;
    event.peer = peer;
    std::snprintf(event.info.name, sizeof(event.info.name), "%s", name);
    event.info.kind = NetAppKind::piccoletto;
    event.info.uses = NET_CAP_GAMEPAD | NET_CAP_SHARE;
    event.signed_build = true;
    std::snprintf(event.code, sizeof(event.code), "%s", code);
    event.caps = caps;
    return event;
}

static void test_follow()
{
    // The press stamps when the try began; follows leave it.
    Pairing pairing;
    start_typing(&pairing);
    check(pairing.phase == PairDevicePhase::typing && pairing.host_name == "LIVING ROOM", "start with a device types");
    check(pairing.device_since_ms == NOW, "typing is stamped by the press");
    check(pairing_follow(&pairing, nullptr, NOW + 50) == PairingFollowed::nothing, "no link: nothing followed");
    check(pairing.device_since_ms == NOW, "the stamp stays");

    // A wrong code: checking goes back to typing.
    NetShareLinkStatus link = connecting_status();
    pairing_follow(&pairing, &link, NOW);
    pairing.phase = PairDevicePhase::checking;
    PairingFollowed followed = pairing_follow(&pairing, &link, NOW + 100);
    check(followed == PairingFollowed::code_wrong, "a wrong code is reported");
    check(pairing.phase == PairDevicePhase::typing && pairing.wrong, "a wrong code goes back to typing");

    // Ready: done, with the default ticks of a signed build...
    link = ready_status(true, true);
    pairing_follow(&pairing, &link, NOW + 200);
    check(pairing.phase == PairDevicePhase::done, "ready ends in done");
    check(pairing.ticks == (link.host_uses & NET_CAPS_ALL), "a signed build gets all it uses");
    check(pairing.given == NET_CAP_SHARE && pairing.device == 0 && pairing.device_key[0] == 7,
          "done keeps what it gave and its key");
    check(pairing.newly_paired, "done knows it is new");
    // ...what it lets us use is refreshed while done.
    link.caps = NET_CAP_SHARE | NET_CAP_STREAM;
    pairing_follow(&pairing, &link, NOW + 300);
    check(pairing.given == (NET_CAP_SHARE | NET_CAP_STREAM), "done follows what the device grants");

    // ...and an unsigned build gets no FILE TRANSFER or SETTINGS.
    start_typing(&pairing);
    link = connecting_status();
    pairing_follow(&pairing, &link, NOW);
    link = ready_status(false, true);
    pairing_follow(&pairing, &link, NOW + 10);
    check(pairing.phase == PairDevicePhase::done, "an unsigned build ends in done");
    check((pairing.ticks & NET_CAPS_UNSIGNED_OFF) == 0 && (pairing.ticks & NET_CAP_GAMEPAD) != 0,
          "an unsigned build: no FILE TRANSFER or SETTINGS");

    // A device that was paired before: the grants stored for it.
    start_typing(&pairing);
    link = connecting_status();
    pairing_follow(&pairing, &link, NOW);
    link = ready_status(true, false);
    NetTrustedDevice known;
    known.grants = NET_CAP_STREAM;
    link.paired_devices.push_back(known);
    pairing_follow(&pairing, &link, NOW + 10);
    check(pairing.phase == PairDevicePhase::done && pairing.ticks == NET_CAP_STREAM, "a known device keeps its grants");

    // Idle after connecting: failed, back to the list, with the notice.
    start_typing(&pairing);
    link = connecting_status();
    pairing_follow(&pairing, &link, NOW);
    link = NetShareLinkStatus();
    link.state = NetShareLinkState::idle;
    followed = pairing_follow(&pairing, &link, NOW + 500);
    check(followed == PairingFollowed::failed, "idle after connecting is a failure");
    check(pairing.phase == PairDevicePhase::list && pairing.host_name.empty(), "a failure goes back to the list");
    check(pairing.notice == PairNotice::failed && pairing.notice_ms == NOW + 500, "a failure gives its notice");
    check(pairing.refusal == NetClientRefusal::none && pairing_notice_text(&pairing) == Str::pair_failed,
          "no reason given: PAIRING FAILED");

    // Refused with a reason: the reason is kept past the list, in words.
    start_typing(&pairing);
    link = connecting_status();
    pairing_follow(&pairing, &link, NOW);
    link = NetShareLinkStatus();
    link.state = NetShareLinkState::idle;
    link.refusal = NetClientRefusal::refused;
    followed = pairing_follow(&pairing, &link, NOW + 600);
    check(followed == PairingFollowed::failed && pairing.phase == PairDevicePhase::list, "a refusal goes back to the list");
    check(pairing.notice == PairNotice::refused && pairing.refusal == NetClientRefusal::refused,
          "a refusal keeps its reason");
    check(pairing_notice_text(&pairing) == Str::net_refused_refused, "a refusal's card says why");
    // Our own five wrong codes: the host's last word.
    start_typing(&pairing);
    link = connecting_status();
    pairing_follow(&pairing, &link, NOW);
    link = NetShareLinkStatus();
    link.state = NetShareLinkState::idle;
    link.refusal = NetClientRefusal::wrong_code;
    pairing_follow(&pairing, &link, NOW + 700);
    check(pairing_notice_text(&pairing) == Str::net_refused_wrong_code, "too many wrong codes typed: its words");
    // A new try clears the last reason.
    pairing.refusal = NetClientRefusal::host_offline;
    pairing_start_with_code(&pairing, NOW);
    check(pairing.refusal == NetClientRefusal::none, "a new try clears the last reason");

    // Idle while the link never took the connect (not started): nothing
    // of this try has happened, the idle isn't its end.
    start_typing(&pairing);
    pairing.connection_started = false;
    followed = pairing_follow(&pairing, &link, NOW);
    check(followed == PairingFollowed::nothing && pairing.phase == PairDevicePhase::typing,
          "idle before connecting is not a failure");
}

// A LAN refusal that lands within one frame (a device that isn't pairing
// answers pairing_closed in a few ms): the link went connecting -> idle
// between two follows, so no follow ever saw connecting. The try still ends
// on its reason instead of waiting 5 minutes. Needs a started link: only one
// that took the connect makes its next idle this try's end.
static void test_one_frame_refusal()
{
    NetKeypair key;
    check(net_keypair_generate(&key), "one frame: a key");
    NetDeviceInfo info;
    net_device_info_set_name(&info, "PAIRING TEST");
    NetShareLink* link = new NetShareLink();
    // Never written: nothing pairs here (the file is only read, missing = no devices).
    check(net_share_link_start(link, &key, &info, "pairing_test_devices.cfg"), "one frame: link started");
    NetShareLinkFound found = found_at("LIVING ROOM", "127.0.0.1", 9);

    Pairing pairing;
    pairing_start_with_device(&pairing, &found, link, NOW);
    NetShareLinkStatus status;
    status.state = NetShareLinkState::idle;   // as the next frame copies it: already refused
    status.refusal = NetClientRefusal::pairing_closed;
    PairingFollowed followed = pairing_follow(&pairing, &status, NOW);
    check(followed == PairingFollowed::failed && pairing.phase == PairDevicePhase::list,
          "one frame: a refusal before any follow saw connecting ends the try");
    check(pairing.notice == PairNotice::refused && pairing.refusal == NetClientRefusal::pairing_closed,
          "one frame: the refusal keeps its reason");

    net_share_link_stop(link);
    delete link;
}

static void test_expire()
{
    NetShareLink link;   // never started
    // A step that waits too long.
    Pairing pairing;
    start_typing(&pairing);
    pairing_follow(&pairing, nullptr, NOW);
    check(!pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS - 1), "typing waits until its time");
    check(pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS), "typing times out");
    check(pairing.phase == PairDevicePhase::list && pairing.notice == PairNotice::timed_out, "typing times out to the list");

    // The 5 minutes count from the press, typing included (u33-clock), not
    // from the first follow: here the window drew a minute late.
    start_typing(&pairing);
    pairing_follow(&pairing, nullptr, NOW + 60000);
    check(pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS),
          "typing times out 5 minutes after PAIR, however late the first follow");
    pairing = {};
    pairing_start_with_code(&pairing, NOW);
    pairing_follow(&pairing, nullptr, NOW + 60000);
    check(pairing.device_since_ms == NOW, "ENTER A CODE is stamped by the press");
    check(pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS),
          "ENTER A CODE times out 5 minutes after the press");

    // A request is the NetAccess's to time out: it closes it, earlier than
    // anything stamped here, and only its `closed` comes. That end, about
    // PAIRING_WAIT_MS after the last ask, says PAIRING TIMED OUT (it used to
    // go silently: piccolo's own timer never got there first).
    pairing = {};
    NetAccessEvent event = request_event(3, "PHONE", "123456789", NET_CAP_GAMEPAD);
    pairing_take_request(&pairing, &event, NOW);
    check(pairing.request.since_ms == NOW && pairing.request.asked_ms == NOW, "the request is stamped when it comes");
    check(!pairing_expire(&pairing, &link, NOW * 1000) && pairing.request.active, "no timer of ours ends a request");
    uint64_t ran_out = NOW + PAIRING_WAIT_MS - PAIRING_REQUEST_EXPIRY_SLACK_MS;
    pairing_request_gone(&pairing, 3, ran_out);
    check(!pairing.request.active && pairing.notice == PairNotice::timed_out && pairing.notice_ms == ran_out,
          "a request the NetAccess timed out gives the timed-out notice");
    // Gone earlier: the device cancelled or left, no notice.
    pairing = {};
    pairing_take_request(&pairing, &event, NOW);
    pairing_request_gone(&pairing, 3, ran_out - 1);
    check(!pairing.request.active && pairing.notice == PairNotice::none, "a request cancelled in time: no notice");
    // A new code after a wrong one: the NetAccess's wait starts again, ours too.
    pairing = {};
    pairing_take_request(&pairing, &event, NOW);
    NetAccessEvent again = event;
    again.retry = true;
    pairing_take_request(&pairing, &again, NOW + 60000);
    check(pairing.request.since_ms == NOW && pairing.request.asked_ms == NOW + 60000,
          "a new code restarts the wait, not the card");
    pairing_request_gone(&pairing, 3, ran_out);
    check(pairing.notice == PairNotice::none, "a request asked again: its wait counts from the new code");

    // Our code: the NetAccess's too (code_expired, test_events); no timer here.
    pairing = {};
    pairing.shown.active = true;
    pairing.shown.grants = NET_CAP_SHARE;
    check(!pairing_expire(&pairing, &link, NOW * 1000) && pairing.shown.active, "no timer of ours ends the shown code");
    pairing_code_expired(&pairing, NOW + PAIRING_WAIT_MS);
    check(!pairing.shown.active && pairing.notice == PairNotice::timed_out, "our code times out on the NetAccess's word");
    check(pairing.shown.grants == NET_CAP_SHARE, "the ticks stay for the next code");
    check(pairing.shown.gone == PairNotice::timed_out, "a code timed out: the window says so");
    check(pairing_shown_gone_text(&pairing) == Str::pair_timed_out, "a code timed out: PAIRING TIMED OUT");
    pairing_new_code(&pairing, nullptr);
    check(pairing.shown.gone == PairNotice::none, "NEW CODE: the timed-out line goes");
    pairing.shown.gone = PairNotice::timed_out;
    pairing_end_shown(&pairing, nullptr);
    check(pairing.shown.gone == PairNotice::none && pairing.shown.grants == NET_CAP_SHARE,
          "leaving the mode forgets why the code went, keeps the ticks");

    // Nothing waiting: nothing expires, however late.
    pairing = {};
    check(!pairing_expire(&pairing, &link, NOW * 1000), "nothing waiting, nothing expires");
}

static void test_events()
{
    Pairing pairing;
    NetAccessEvent first = request_event(3, "PHONE", "111111111", NET_CAP_GAMEPAD);
    pairing_take_request(&pairing, &first, NOW);
    check(pairing.request.active && pairing.request.fresh && pairing.request.peer == 3, "a request is taken");
    check(std::strcmp(pairing.request.name, "PHONE") == 0 && pairing.request.grants == NET_CAP_GAMEPAD,
          "the request keeps its name and default ticks");

    // One at a time.
    NetAccessEvent other = request_event(4, "TABLET", "222222222", NET_CAP_SHARE);
    pairing_take_request(&pairing, &other, NOW);
    check(pairing.request.peer == 3 && std::strcmp(pairing.request.name, "PHONE") == 0, "one request at a time");

    // A retry from the same peer: a new code, the ticks as the user set them.
    pairing_set_request_grants(&pairing, nullptr, 3, NET_CAP_GAMEPAD | NET_CAP_SHARE);
    pairing.request.fresh = false;
    NetAccessEvent retry = request_event(3, "PHONE", "333333333", NET_CAP_GAMEPAD);
    retry.retry = true;
    pairing_take_request(&pairing, &retry, NOW);
    check(std::strcmp(pairing.request.code, "333333333") == 0 && pairing.request.retry && pairing.request.fresh,
          "a retry brings the new code");
    check(pairing.request.grants == (NET_CAP_GAMEPAD | NET_CAP_SHARE), "a retry keeps the ticks");
    pairing_set_request_grants(&pairing, nullptr, 9, NET_CAP_STREAM);
    check(pairing.request.grants == (NET_CAP_GAMEPAD | NET_CAP_SHARE), "ticks for another peer are not stored");

    // The request is gone (another peer's end changes nothing).
    pairing_request_gone(&pairing, 4, NOW);
    check(pairing.request.active, "another peer's end leaves the request");
    pairing_request_gone(&pairing, 3, NOW);
    check(!pairing.request.active, "the request is gone");

    // Paired from a request.
    pairing = {};
    pairing_take_request(&pairing, &first, NOW);
    NetAccessEvent paired;
    paired.type = NetAccessEventType::paired;
    paired.peer = 3;
    paired.info.kind = NetAppKind::piccoletto;
    paired.caps = NET_CAP_GAMEPAD;
    pairing_paired(&pairing, &paired, "PHONE 2");
    check(pairing.code_done && !pairing.request.active && pairing.done_name == "PHONE 2", "paired from a request");
    check(pairing.done_here == NET_CAP_GAMEPAD && !pairing.done_there_known && pairing.done_peer == 3,
          "paired: what it may use here, its answer not yet");
    check((pairing.news & PAIRING_NEWS_PAIRED) != 0, "paired is news for the window");

    // It says what it lets us use.
    NetAccessEvent granted;
    granted.type = NetAccessEventType::granted;
    granted.peer = 8;
    granted.caps = NET_CAP_STREAM;
    pairing_granted(&pairing, &granted);
    check(!pairing.done_there_known, "another peer's grants are not ours");
    granted.peer = 3;
    pairing_granted(&pairing, &granted);
    check(pairing.done_there_known && pairing.done_there == NET_CAP_STREAM, "granted fills the other direction");

    // Paired from the shown code.
    pairing = {};
    pairing.shown.active = true;
    paired.peer = 5;
    pairing_paired(&pairing, &paired, "TABLET");
    check(pairing.code_done && !pairing.shown.active && pairing.done_peer == 5, "paired from the shown code");

    // Paired with nothing waiting for it: ignored.
    pairing = {};
    pairing_paired(&pairing, &paired, "TABLET");
    check(!pairing.code_done && pairing.news == 0, "paired with nothing waiting is ignored");

    // Our code expires: the notice, and the window is told when nothing else is up.
    pairing = {};
    pairing.shown.active = true;
    pairing.shown.grants = NET_CAP_STREAM;
    pairing_code_expired(&pairing, NOW);
    check(!pairing.shown.active && pairing.shown.grants == NET_CAP_STREAM, "an expired code ends and keeps its ticks");
    check(pairing.notice == PairNotice::timed_out && pairing.notice_ms == NOW, "an expired code gives its notice");
    check(pairing.shown.gone == PairNotice::timed_out && pairing.news == 0,
          "an expired code: the window stays on it, saying so");
    pairing = {};
    pairing.shown.active = true;
    pairing_take_request(&pairing, &first, NOW);
    pairing_code_expired(&pairing, NOW);
    check(pairing.news == 0 && pairing.shown.gone == PairNotice::timed_out,
          "an expired code behind a request: said once the request is done");
    pairing = {};
    pairing_code_expired(&pairing, NOW);
    check(pairing.notice == PairNotice::none, "no shown code, nothing expires");

    // A device typed too many wrong codes for ours: the code stays, the notice says so.
    pairing.shown.active = true;
    pairing_failed(&pairing, NOW + 1);
    check(pairing.notice == PairNotice::too_many_wrong && pairing.notice_ms == NOW + 1,
          "a device's wrong codes give the too-many notice");
    check(pairing.shown.active, "a device's wrong codes leave the shown code");
    check(pairing_notice_text(&pairing) == Str::net_refused_wrong_code, "too many wrong: its words");

    // Our code guessed at too often: it ends, with the same notice.
    pairing = {};
    pairing.shown.active = true;
    pairing.shown.grants = NET_CAP_STREAM;
    pairing_code_ended(&pairing, NOW + 2);
    check(!pairing.shown.active && pairing.shown.grants == NET_CAP_STREAM, "an ended code goes and keeps its ticks");
    check(pairing.notice == PairNotice::too_many_wrong && pairing.notice_ms == NOW + 2,
          "an ended code gives the too-many notice");
    check(pairing.shown.gone == PairNotice::too_many_wrong, "an ended code: the window says why");
    check(pairing_shown_gone_text(&pairing) == Str::net_refused_wrong_code, "an ended code: its words");

    // Networking stopped: the request goes, the shown code's ticks stay.
    pairing = {};
    pairing_take_request(&pairing, &first, NOW);
    pairing.shown.active = true;
    pairing.shown.grants = NET_CAP_SHARE;
    pairing_network_stopped(&pairing);
    check(!pairing.request.active && !pairing.shown.active, "network stopped: the request and the code go");
    check(pairing.shown.grants == NET_CAP_SHARE, "network stopped: the shown code's ticks stay");
}

static void test_state()
{
    // Without a NetAccess only the state changes.
    Pairing pairing;
    pairing_show_code(&pairing, nullptr);
    check(!pairing.shown.active, "no network, no code");
    check(pairing.shown.grants == PAIRING_SHOWN_DEFAULT, "the shown ticks start at the default");
    pairing_set_shown_grants(&pairing, nullptr, NET_CAP_GAMEPAD);
    check(pairing.shown.grants == NET_CAP_GAMEPAD, "the shown ticks are stored");
    pairing_set_ticks(&pairing, NET_CAP_SHARE);
    check(pairing.ticks == NET_CAP_SHARE, "the last screen's ticks are stored");

    // A new window starts clean, but for what came from the network.
    NetAccessEvent event = request_event(3, "PHONE", "123456789", NET_CAP_GAMEPAD);
    pairing_take_request(&pairing, &event, NOW);
    pairing_failed(&pairing, NOW);
    pairing.news = PAIRING_NEWS_PAIRED;
    pairing.phase = PairDevicePhase::typing;
    pairing_reset_for_window(&pairing);
    check(pairing.phase == PairDevicePhase::list && pairing.shown.grants == PAIRING_SHOWN_DEFAULT,
          "a new window starts at the list");
    check(pairing.request.active && pairing.notice == PairNotice::too_many_wrong && pairing.news == PAIRING_NEWS_PAIRED,
          "a new window keeps the request, the notice and the news");

    pairing_refuse_request(&pairing, nullptr);
    check(!pairing.request.active, "refusing ends the request");
    pairing.code_done = true;
    pairing_end_done(&pairing);
    check(!pairing.code_done, "PAIRED WITH is dismissed");
}

static void test_texts()
{
    // Every refusal has its words, the same for PAIR and FILE TRANSFER.
    check(pairing_refusal_text(NetClientRefusal::not_paired) == Str::net_refused_not_paired, "text: not paired");
    check(pairing_refusal_text(NetClientRefusal::pairing_closed) == Str::net_refused_pairing_closed,
          "text: pairing closed");
    check(pairing_refusal_text(NetClientRefusal::wrong_code) == Str::net_refused_wrong_code, "text: wrong code");
    check(pairing_refusal_text(NetClientRefusal::refused) == Str::net_refused_refused, "text: refused");
    check(pairing_refusal_text(NetClientRefusal::unknown_host) == Str::net_refused_unknown_host, "text: unknown host");
    check(pairing_refusal_text(NetClientRefusal::connection) == Str::net_refused_connection, "text: connection");
    check(pairing_refusal_text(NetClientRefusal::beacon_unreachable) == Str::net_refused_beacon_unreachable, "text: beacon");
    check(pairing_refusal_text(NetClientRefusal::host_offline) == Str::net_refused_host_offline, "text: offline");
    check(pairing_refusal_text(NetClientRefusal::no_route) == Str::net_refused_no_route, "text: no route");
    check(pairing_refusal_text(NetClientRefusal::guest_full) == Str::net_refused_guest_full, "text: guest full");
    check(pairing_refusal_text(NetClientRefusal::guest_link) == Str::net_refused_guest_link, "text: guest link");
    check(pairing_refusal_text(NetClientRefusal::guest_kicked) == Str::net_refused_guest_kicked, "text: guest kicked");
    check(pairing_refusal_text(NetClientRefusal::none) == Str::net_refused_connection, "text: no reason");
    // PAIR A DEVICE: a device that still lists us (we forgot it, it wasn't told) asks to be cleared there.
    check(pairing_try_refusal_text(NetClientRefusal::unknown_host) == Str::pair_remove_first, "try: still known there");
    check(pairing_try_refusal_text(NetClientRefusal::refused) == Str::net_refused_refused, "try: other reasons as they are");
    Pairing known;
    known.notice = PairNotice::refused;
    known.refusal = NetClientRefusal::unknown_host;
    check(pairing_notice_text(&known) == Str::pair_remove_first, "try: the card says it too");
}

static void test_forget()
{
    // FORGET's result: only a new here_only gives the notice, once.
    Pairing pairing;
    NetShareLinkStatus link;
    pairing_note_forget(&pairing, nullptr, NOW);
    pairing_note_forget(&pairing, &link, NOW);
    check(pairing.notice == PairNotice::none, "forget: no FORGET, no notice");
    link.forget_result = NetClientForget::told;
    link.forget_count = 1;
    pairing_note_forget(&pairing, &link, NOW + 1);
    check(pairing.notice == PairNotice::none && pairing.forget_seen == 1, "forget: told gives no notice");
    link.forget_result = NetClientForget::here_only;
    link.forget_count = 2;
    pairing_note_forget(&pairing, &link, NOW + 2);
    check(pairing.notice == PairNotice::forget_here_only && pairing.notice_ms == NOW + 2, "forget: here only gives the notice");
    check(pairing_notice_text(&pairing) == Str::pair_forget_here_only, "forget: its words");
    pairing.notice = PairNotice::none;
    pairing_note_forget(&pairing, &link, NOW + 3);
    check(pairing.notice == PairNotice::none, "forget: the same result shows once");
    pairing_reset_for_window(&pairing);
    pairing_note_forget(&pairing, &link, NOW + 4);
    check(pairing.notice == PairNotice::none, "forget: opening the window doesn't show it again");
    link.forget_count = 3;
    pairing_note_forget(&pairing, &link, NOW + 5);
    check(pairing.notice == PairNotice::forget_here_only, "forget: a new count shows again");
}

static void test_pick()
{
    // Two devices both called PICCOLO, a third on the same machine as the
    // second (another port): the pick is the address, not the row or the name.
    NetShareLinkStatus link;
    link.state = NetShareLinkState::idle;
    link.found.push_back(found_at("PICCOLO", "192.168.1.20", 55420));
    link.found.push_back(found_at("PICCOLO", "192.168.1.21", 55420));
    link.found.push_back(found_at("PICCOLO", "192.168.1.21", 55421));
    Pairing pairing;
    pairing_pick(&pairing, &link.found[1]);
    const NetShareLinkFound* picked = pairing_picked(&pairing, &link);
    check(picked == &link.found[1], "the picked device is found by its address");

    // The first device stops answering: the rows move up, the pick stays on its device.
    link.found.erase(link.found.begin());
    pairing_follow(&pairing, &link, NOW);
    picked = pairing_picked(&pairing, &link);
    check(pairing.picked && picked == &link.found[0], "a reordered list keeps the pick on its device");
    check(picked != nullptr && picked->address.port == 55420, "the same address and port, not the neighbour's port");

    // The picked device goes: the pick goes, nobody else takes it.
    link.found.erase(link.found.begin());
    pairing_follow(&pairing, &link, NOW + 10);
    check(!pairing.picked && pairing_picked(&pairing, &link) == nullptr, "a device that left drops the pick");

    // Back to the list: no pick.
    pairing_pick(&pairing, &link.found[0]);
    pairing_reset_device(&pairing);
    check(!pairing.picked, "back to the list, the pick goes");
}

int main()
{
    // net_address_from_text needs the network set up on Windows (WSAStartup).
    if (!net_init())
    {
        std::printf("FAIL net_init\n");
        return 1;
    }
    test_texts();
    test_pick();
    test_forget();
    test_follow();
    test_one_frame_refusal();
    test_expire();
    test_events();
    test_state();
    net_shutdown();
    if (g_failures == 0)
    {
        std::printf("pairing: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
