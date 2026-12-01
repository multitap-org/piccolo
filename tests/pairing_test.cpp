// Checks the pairing process of TOOLS > PAIR (pairing.h) with no window and
// no network: piccolo's part around multitap-net's steps (net_pair_flow.h,
// tested there: multitap_net_pair_flow). PAIR A DEVICE fed its connection's
// events (a wrong code, the ticks of DONE, a refusal, a connection that
// dropped), the time-outs, the NetAccess's events for GENERATE PAIRING CODE,
// the pick by address, FORGET's notice, and every text by the library's keys.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "net_host.h"
#include "net_noise.h"
#include "pairing.h"
#include "piccolo_text.h"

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

static double seconds(uint64_t ms)
{
    return static_cast<double>(ms) / 1000.0;
}

// The English words of a text (strings.txt).
static bool english_is(Str id, const char* words)
{
    return std::strcmp(piccolo_strings_table()[text_id(id)].english, words) == 0;
}

// The notice card's words now (Str::count: no card).
static Str card_text(const Pairing* pairing)
{
    Str text = Str::count;
    uint64_t since = 0;
    if (!pairing_notice_card(pairing, &text, &since))
    {
        return Str::count;
    }
    return text;
}

// A Pairing typing a code for a device on this network, PAIR pressed at NOW,
// as pairing_start_with_device leaves it once the link took the connect
// (test_link makes the real call).
static void start_typing(Pairing* pairing)
{
    *pairing = {};
    pairing->try_.step = NetPairStep::typing;
    pairing->try_.connection_started = true;
    pairing->try_.since = seconds(NOW);
    std::snprintf(pairing->try_.host.name, sizeof(pairing->try_.host.name), "%s", "LIVING ROOM");
}

static NetShareLinkFound found_at(const char* name, const char* ip, uint16_t port)
{
    NetShareLinkFound found;
    found.name = name;
    net_address_from_text(ip, port, &found.address);
    return found;
}

static NetClientEvent code_needed(bool retry)
{
    NetClientEvent event;
    event.type = NetClientEventType::code_needed;
    event.retry = retry;
    std::snprintf(event.host.name, sizeof(event.host.name), "%s", "LIVING ROOM");
    event.host_key[0] = 7;
    return event;
}

static NetClientEvent ready_event(bool signed_build, bool newly_paired)
{
    NetClientEvent event;
    event.type = NetClientEventType::ready;
    std::snprintf(event.host.name, sizeof(event.host.name), "%s", "LIVING ROOM");
    event.host.kind = NetAppKind::piccolo;
    event.host.uses = NET_CAP_GAMEPAD | NET_CAP_STREAM | NET_CAP_SHARE | NET_CAP_SETTINGS;
    event.host_signed = signed_build;
    event.caps = NET_CAP_SHARE;
    event.newly_paired = newly_paired;
    event.host_key[0] = 7;
    return event;
}

static NetClientEvent end_event(NetClientEventType type, NetClientRefusal refusal)
{
    NetClientEvent event;
    event.type = type;
    event.refusal = refusal;
    return event;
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

static NetAccessEvent access_event(NetAccessEventType type, uint32_t peer)
{
    NetAccessEvent event;
    event.type = type;
    event.peer = peer;
    return event;
}

static void test_follow()
{
    NetShareLink idle_link;   // never started: no events
    // The press stamps when the try began; follows leave it.
    Pairing pairing;
    start_typing(&pairing);
    check(pairing.try_.step == NetPairStep::typing && std::strcmp(pairing.try_.host.name, "LIVING ROOM") == 0,
          "start with a device types");
    check(pairing_follow(&pairing, &idle_link, nullptr, NOW + 50) == NetPairTryNews::none, "no link: nothing followed");
    check(pairing.try_.since == seconds(NOW), "the stamp stays");

    // The device asks for the code; then a wrong code: checking goes back to typing.
    NetClientEvent event = code_needed(false);
    check(pairing_take_client_event(&pairing, &event, nullptr, NOW) == NetPairTryNews::code_asked &&
              pairing.try_.code_asked,
          "the device asks for the code");
    pairing.try_.step = NetPairStep::checking;
    check(pairing_take_client_event(&pairing, &event, nullptr, NOW + 100) == NetPairTryNews::code_wrong,
          "a wrong code is reported");
    check(pairing.try_.step == NetPairStep::typing && pairing.try_.wrong, "a wrong code goes back to typing");

    // Ready: done, with the default ticks of a signed build...
    NetShareLinkStatus status;
    status.state = NetShareLinkState::ready;
    event = ready_event(true, true);
    check(pairing_take_client_event(&pairing, &event, &status, NOW + 200) == NetPairTryNews::paired,
          "ready is reported");
    check(pairing.try_.step == NetPairStep::done, "ready ends in done");
    check(pairing.ticks == (event.host.uses & NET_CAPS_ALL), "a signed build gets all it uses");
    check(pairing.try_.caps == NET_CAP_SHARE && pairing.try_.host_key[0] == 7, "done keeps what it gave and its key");
    check(pairing.try_.newly_paired, "done knows it is new");
    // ...what it lets us use is refreshed while done (by the link's caps events).
    event = NetClientEvent();
    event.type = NetClientEventType::caps;
    event.caps = NET_CAP_SHARE | NET_CAP_STREAM;
    pairing_take_client_event(&pairing, &event, &status, NOW + 300);
    check(pairing.try_.caps == (NET_CAP_SHARE | NET_CAP_STREAM), "done follows what the device grants");

    // ...and an unsigned build gets no FILE TRANSFER or SETTINGS.
    start_typing(&pairing);
    event = ready_event(false, true);
    pairing_take_client_event(&pairing, &event, &status, NOW + 10);
    check(pairing.try_.step == NetPairStep::done, "an unsigned build ends in done");
    check((pairing.ticks & NET_CAPS_UNSIGNED_OFF) == 0 && (pairing.ticks & NET_CAP_GAMEPAD) != 0,
          "an unsigned build: no FILE TRANSFER or SETTINGS");

    // A device that was paired before: the grants stored for it, found by its key.
    start_typing(&pairing);
    NetTrustedDevice other;
    other.grants = NET_CAP_GAMEPAD;   // another device's (key 0)
    NetTrustedDevice known;
    known.key[0] = 7;
    known.grants = NET_CAP_STREAM;
    status.paired_devices.push_back(other);
    status.paired_devices.push_back(known);
    event = ready_event(true, false);
    pairing_take_client_event(&pairing, &event, &status, NOW + 10);
    check(pairing.try_.step == NetPairStep::done && pairing.ticks == NET_CAP_STREAM, "a known device keeps its grants");

    // Closed while waiting: failed, back to the list, with the notice.
    start_typing(&pairing);
    event = end_event(NetClientEventType::closed, NetClientRefusal::none);
    check(pairing_take_client_event(&pairing, &event, nullptr, NOW + 500) == NetPairTryNews::ended,
          "a closed connection is a failure");
    check(pairing.try_.step == NetPairStep::list && pairing.try_.host.name[0] == '\0', "a failure goes back to the list");
    check(pairing.try_.notice == NetPairNotice::failed && pairing.try_.notice_at == seconds(NOW + 500),
          "a failure gives its notice");
    check(pairing.try_.refusal == NetClientRefusal::none && card_text(&pairing) == Str::net_pair_failed,
          "no reason given: PAIRING FAILED");

    // Refused with a reason: the reason is kept past the list, in words.
    start_typing(&pairing);
    event = end_event(NetClientEventType::refused, NetClientRefusal::refused);
    check(pairing_take_client_event(&pairing, &event, nullptr, NOW + 600) == NetPairTryNews::ended &&
              pairing.try_.step == NetPairStep::list,
          "a refusal goes back to the list");
    check(pairing.try_.notice == NetPairNotice::refused && pairing.try_.refusal == NetClientRefusal::refused,
          "a refusal keeps its reason");
    check(card_text(&pairing) == Str::net_refused_refused && pairing_try_notice_text(&pairing) == Str::net_refused_refused,
          "a refusal's card and the list say why");
    // Our own five wrong codes: the host's last word.
    start_typing(&pairing);
    event = end_event(NetClientEventType::refused, NetClientRefusal::wrong_code);
    pairing_take_client_event(&pairing, &event, nullptr, NOW + 700);
    check(card_text(&pairing) == Str::net_refused_wrong_code, "too many wrong codes typed: its words");
    // A new try clears the last reason.
    pairing_start_with_code(&pairing, NOW);
    check(pairing.try_.refusal == NetClientRefusal::none && pairing.try_.notice == NetPairNotice::none,
          "a new try clears the last reason");

    // A status alone never ends the try (the end is the connection's event,
    // never a guess from a polled state).
    start_typing(&pairing);
    status = NetShareLinkStatus();
    status.state = NetShareLinkState::idle;
    status.refusal = NetClientRefusal::refused;
    check(pairing_follow(&pairing, &idle_link, &status, NOW) == NetPairTryNews::none &&
              pairing.try_.step == NetPairStep::typing,
          "an idle status is not a failure");
}

// A LAN refusal that lands within one frame (a device that isn't pairing
// answers pairing_closed in a few ms): the connection's events come in order
// and all are taken, so the try ends on its reason with no code_needed ever
// seen, instead of waiting 5 minutes. (The real one-frame run is
// multitap_net_pair_flow's test_try_real.) Here, also the real calls on a
// started link: PAIR takes the connect, CANCEL closes it.
static void test_link()
{
    NetKeypair key;
    check(net_keypair_generate(&key), "link: a key");
    NetDeviceInfo info;
    net_device_info_set_name(&info, "PAIRING TEST");
    NetShareLink* link = new NetShareLink();
    // Never written: nothing pairs here (the file is only read, missing = no devices).
    check(net_share_link_start(link, &key, &info, "pairing_test_devices.cfg"), "link: started");
    NetShareLinkFound found = found_at("LIVING ROOM", "127.0.0.1", 9);

    Pairing pairing;
    check(pairing_start_with_device(&pairing, &found, link, NOW), "link: PAIR takes the connect");
    check(pairing.try_.step == NetPairStep::typing && pairing.try_.connection_started &&
              pairing.try_.since == seconds(NOW),
          "link: typing from the press, the connection started");
    NetClientEvent event = end_event(NetClientEventType::refused, NetClientRefusal::pairing_closed);
    check(pairing_take_client_event(&pairing, &event, nullptr, NOW) == NetPairTryNews::ended &&
              pairing.try_.step == NetPairStep::list,
          "one frame: a refusal before any code_needed ends the try");
    check(pairing.try_.notice == NetPairNotice::refused && pairing.try_.refusal == NetClientRefusal::pairing_closed,
          "one frame: the refusal keeps its reason");

    // PAIR again, CANCEL: back to the list (the link closes the connection).
    check(pairing_start_with_device(&pairing, &found, link, NOW + 1), "link: PAIR again");
    pairing_leave_device(&pairing, link, false);
    check(pairing.try_.step == NetPairStep::list && !pairing.picked, "link: CANCEL goes back to the list");

    net_share_link_stop(link);
    delete link;

    // A link that isn't running can't take the connect: COULDN'T CONNECT at once.
    NetShareLink stopped;
    pairing = {};
    check(!pairing_start_with_device(&pairing, &found, &stopped, NOW), "no link: PAIR fails");
    check(pairing.try_.step == NetPairStep::list && pairing.try_.notice == NetPairNotice::refused &&
              pairing.try_.refusal == NetClientRefusal::connection,
          "no link: the list says it couldn't connect");
}

static void test_expire()
{
    NetShareLink link;   // never started
    // A step that waits too long.
    Pairing pairing;
    start_typing(&pairing);
    pairing_follow(&pairing, &link, nullptr, NOW);
    check(!pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS - 1), "typing waits until its time");
    check(pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS), "typing times out");
    check(pairing.try_.step == NetPairStep::list && pairing.try_.notice == NetPairNotice::timed_out,
          "typing times out to the list");
    check(card_text(&pairing) == Str::net_pair_timed_out, "typing timed out: PAIRING TIMED OUT");

    // The 5 minutes count from the press, typing included (u33-clock), not
    // from the first follow: here the window drew a minute late.
    start_typing(&pairing);
    pairing_follow(&pairing, &link, nullptr, NOW + 60000);
    check(pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS),
          "typing times out 5 minutes after PAIR, however late the first follow");
    pairing = {};
    pairing_start_with_code(&pairing, NOW);
    pairing_follow(&pairing, &link, nullptr, NOW + 60000);
    check(pairing.try_.since == seconds(NOW), "ENTER A CODE is stamped by the press");
    check(pairing_expire(&pairing, &link, NOW + PAIRING_WAIT_MS), "ENTER A CODE times out 5 minutes after the press");

    // A request is the NetAccess's to time out: it says so (request_expired,
    // before its `closed`), and that end says PAIRING TIMED OUT.
    pairing = {};
    NetAccessEvent event = request_event(3, "PHONE", "123456789", NET_CAP_GAMEPAD);
    pairing_take_access_event(&pairing, &event, "?", NOW);
    check(pairing.offer.request_since == seconds(NOW), "the request is stamped when it comes");
    check(!pairing_expire(&pairing, &link, NOW * 1000) && pairing.offer.request, "no timer of ours ends a request");
    NetAccessEvent expired = access_event(NetAccessEventType::request_expired, 4);
    pairing_take_access_event(&pairing, &expired, "?", NOW + 1);
    check(pairing.offer.request && pairing.offer.notice == NetPairNotice::none, "another peer's time-out is not ours");
    expired.peer = 3;
    pairing_take_access_event(&pairing, &expired, "?", NOW + 2);
    check(!pairing.offer.request && pairing.offer.notice == NetPairNotice::timed_out &&
              pairing.offer.notice_at == seconds(NOW + 2),
          "a request the NetAccess timed out gives the timed-out notice");
    check(card_text(&pairing) == Str::net_pair_timed_out, "a request timed out: PAIRING TIMED OUT");
    NetAccessEvent closed = access_event(NetAccessEventType::closed, 3);
    pairing_take_access_event(&pairing, &closed, "?", NOW + 3);
    check(pairing.offer.notice == NetPairNotice::timed_out, "its `closed` after it changes nothing");
    // Gone otherwise (cancelled, left), however late: no notice.
    pairing = {};
    pairing_take_access_event(&pairing, &event, "?", NOW);
    pairing_take_access_event(&pairing, &closed, "?", NOW + PAIRING_WAIT_MS);
    check(!pairing.offer.request && pairing.offer.notice == NetPairNotice::none, "a request cancelled: no notice");

    // Our code: the NetAccess's too (code_expired); no timer here.
    pairing = {};
    pairing.offer.shown = true;
    pairing.offer.shown_grants = NET_CAP_SHARE;
    check(!pairing_expire(&pairing, &link, NOW * 1000) && pairing.offer.shown, "no timer of ours ends the shown code");
    NetAccessEvent code_expired = access_event(NetAccessEventType::code_expired, 0);
    pairing_take_access_event(&pairing, &code_expired, "?", NOW + PAIRING_WAIT_MS);
    check(!pairing.offer.shown && pairing.offer.notice == NetPairNotice::timed_out,
          "our code times out on the NetAccess's word");
    check(pairing.offer.shown_grants == NET_CAP_SHARE, "the ticks stay for the next code");
    check(pairing.shown_gone == NetPairNotice::timed_out, "a code timed out: the window says so");
    check(pairing_shown_gone_text(&pairing) == Str::net_pair_timed_out, "a code timed out: PAIRING TIMED OUT");
    pairing_new_code(&pairing, nullptr, NOW);
    check(pairing.shown_gone == NetPairNotice::none, "NEW CODE: the timed-out line goes");
    pairing.shown_gone = NetPairNotice::timed_out;
    pairing_end_shown(&pairing, nullptr);
    check(pairing.shown_gone == NetPairNotice::none && pairing.offer.shown_grants == NET_CAP_SHARE,
          "leaving the mode forgets why the code went, keeps the ticks");

    // Nothing waiting: nothing expires, however late.
    pairing = {};
    check(!pairing_expire(&pairing, &link, NOW * 1000), "nothing waiting, nothing expires");
}

static void test_events()
{
    Pairing pairing;
    NetAccessEvent first = request_event(3, "PHONE", "111111111", NET_CAP_GAMEPAD);
    pairing_take_access_event(&pairing, &first, "?", NOW);
    check(pairing.offer.request && pairing.offer.request_fresh && pairing.offer.request_peer == 3, "a request is taken");
    check(std::strcmp(pairing.offer.request_info.name, "PHONE") == 0 && pairing.offer.request_grants == NET_CAP_GAMEPAD,
          "the request keeps its name and default ticks");

    // One at a time.
    NetAccessEvent other = request_event(4, "TABLET", "222222222", NET_CAP_SHARE);
    pairing_take_access_event(&pairing, &other, "?", NOW);
    check(pairing.offer.request_peer == 3 && std::strcmp(pairing.offer.request_info.name, "PHONE") == 0,
          "one request at a time");

    // A retry from the same peer: a new code, the ticks as the user set them,
    // the card where it was.
    pairing_set_request_grants(&pairing, nullptr, 3, NET_CAP_GAMEPAD | NET_CAP_SHARE);
    pairing.offer.request_fresh = false;
    NetAccessEvent retry = request_event(3, "PHONE", "333333333", NET_CAP_GAMEPAD);
    retry.retry = true;
    pairing_take_access_event(&pairing, &retry, "?", NOW + 60000);
    check(std::strcmp(pairing.offer.request_code, "333333333") == 0 && pairing.offer.request_retry &&
              pairing.offer.request_fresh,
          "a retry brings the new code");
    check(pairing.offer.request_grants == (NET_CAP_GAMEPAD | NET_CAP_SHARE), "a retry keeps the ticks");
    check(pairing.offer.request_since == seconds(NOW), "a retry doesn't move the card");
    pairing_set_request_grants(&pairing, nullptr, 9, NET_CAP_STREAM);
    check(pairing.offer.request_grants == (NET_CAP_GAMEPAD | NET_CAP_SHARE), "ticks for another peer are not stored");

    // The request is gone (another peer's end changes nothing).
    NetAccessEvent closed = access_event(NetAccessEventType::closed, 4);
    pairing_take_access_event(&pairing, &closed, "?", NOW);
    check(pairing.offer.request, "another peer's end leaves the request");
    closed.peer = 3;
    pairing_take_access_event(&pairing, &closed, "?", NOW);
    check(!pairing.offer.request, "the request is gone");

    // Paired from a request.
    pairing = {};
    pairing_take_access_event(&pairing, &first, "?", NOW);
    NetAccessEvent paired = access_event(NetAccessEventType::paired, 3);
    paired.info.kind = NetAppKind::piccoletto;
    paired.caps = NET_CAP_GAMEPAD;
    pairing_take_access_event(&pairing, &paired, "PHONE 2", NOW);
    check(pairing.offer.done && !pairing.offer.request && pairing.done_name == "PHONE 2", "paired from a request");
    check(pairing.offer.done_here == NET_CAP_GAMEPAD && !pairing.offer.done_there_known && pairing.offer.done_peer == 3,
          "paired: what it may use here, its answer not yet");
    check((pairing.news & PAIRING_NEWS_PAIRED) != 0, "paired is news for the window");

    // It says what it lets us use.
    NetAccessEvent granted = access_event(NetAccessEventType::granted, 8);
    granted.caps = NET_CAP_STREAM;
    pairing_take_access_event(&pairing, &granted, "?", NOW);
    check(!pairing.offer.done_there_known, "another peer's grants are not ours");
    granted.peer = 3;
    pairing_take_access_event(&pairing, &granted, "?", NOW);
    check(pairing.offer.done_there_known && pairing.offer.done_there == NET_CAP_STREAM,
          "granted fills the other direction");

    // Paired from the shown code: it ends.
    pairing = {};
    pairing.offer.shown = true;
    paired.peer = 5;
    pairing_take_access_event(&pairing, &paired, "TABLET", NOW);
    check(pairing.offer.done && !pairing.offer.shown && pairing.offer.done_peer == 5, "paired from the shown code");
    check(pairing.shown_gone == NetPairNotice::none, "a code used up didn't go by itself");

    // Paired from a request while a code is shown: the code stays up (the
    // library's choice: it is still live on the NetAccess).
    pairing = {};
    pairing.offer.shown = true;
    pairing_take_access_event(&pairing, &first, "?", NOW);
    paired.peer = 3;
    pairing_take_access_event(&pairing, &paired, "PHONE", NOW);
    check(pairing.offer.done && pairing.offer.done_peer == 3 && pairing.offer.shown,
          "paired from a request: the shown code stays");

    // Paired with nothing waiting for it: ignored.
    pairing = {};
    pairing_take_access_event(&pairing, &paired, "TABLET", NOW);
    check(!pairing.offer.done && pairing.news == 0, "paired with nothing waiting is ignored");

    // Our code expires: the notice, and the window stays on it.
    NetAccessEvent code_expired = access_event(NetAccessEventType::code_expired, 0);
    pairing = {};
    pairing.offer.shown = true;
    pairing.offer.shown_grants = NET_CAP_STREAM;
    pairing_take_access_event(&pairing, &code_expired, "?", NOW);
    check(!pairing.offer.shown && pairing.offer.shown_grants == NET_CAP_STREAM, "an expired code ends and keeps its ticks");
    check(pairing.offer.notice == NetPairNotice::timed_out && pairing.offer.notice_at == seconds(NOW),
          "an expired code gives its notice");
    check(pairing.shown_gone == NetPairNotice::timed_out && pairing.news == 0,
          "an expired code: the window stays on it, saying so");
    pairing = {};
    pairing.offer.shown = true;
    pairing_take_access_event(&pairing, &first, "?", NOW);
    pairing_take_access_event(&pairing, &code_expired, "?", NOW);
    check(pairing.news == 0 && pairing.shown_gone == NetPairNotice::timed_out,
          "an expired code behind a request: said once the request is done");
    pairing = {};
    pairing_take_access_event(&pairing, &code_expired, "?", NOW);
    check(pairing.offer.notice == NetPairNotice::none && pairing.shown_gone == NetPairNotice::none,
          "no shown code, nothing expires");

    // A device typed too many wrong codes for ours: the code stays, the notice says so.
    pairing.offer.shown = true;
    NetAccessEvent failed = access_event(NetAccessEventType::pairing_failed, 6);
    pairing_take_access_event(&pairing, &failed, "?", NOW + 1);
    check(pairing.offer.notice == NetPairNotice::too_many_wrong && pairing.offer.notice_at == seconds(NOW + 1),
          "a device's wrong codes give the too-many notice");
    check(pairing.offer.shown && pairing.shown_gone == NetPairNotice::none, "a device's wrong codes leave the shown code");
    check(card_text(&pairing) == Str::net_refused_wrong_code, "too many wrong: its words");

    // Our code guessed at too often: it ends, with the same notice.
    pairing = {};
    pairing.offer.shown = true;
    pairing.offer.shown_grants = NET_CAP_STREAM;
    NetAccessEvent ended = access_event(NetAccessEventType::code_ended, 0);
    pairing_take_access_event(&pairing, &ended, "?", NOW + 2);
    check(!pairing.offer.shown && pairing.offer.shown_grants == NET_CAP_STREAM, "an ended code goes and keeps its ticks");
    check(pairing.offer.notice == NetPairNotice::too_many_wrong && pairing.offer.notice_at == seconds(NOW + 2),
          "an ended code gives the too-many notice");
    check(pairing.shown_gone == NetPairNotice::too_many_wrong, "an ended code: the window says why");
    check(pairing_shown_gone_text(&pairing) == Str::net_refused_wrong_code, "an ended code: its words");

    // Networking stopped: the request goes, the shown code's ticks stay.
    pairing = {};
    pairing_take_access_event(&pairing, &first, "?", NOW);
    pairing.offer.shown = true;
    pairing.offer.shown_grants = NET_CAP_SHARE;
    pairing_network_stopped(&pairing);
    check(!pairing.offer.request && !pairing.offer.shown, "network stopped: the request and the code go");
    check(pairing.offer.shown_grants == NET_CAP_SHARE, "network stopped: the shown code's ticks stay");
}

static void test_state()
{
    // Without a NetAccess only the state changes.
    Pairing pairing;
    pairing_show_code(&pairing, nullptr, NOW);
    check(!pairing.offer.shown, "no network, no code");
    check(pairing.offer.shown_grants == 0, "the shown ticks start empty");
    pairing_set_shown_grants(&pairing, nullptr, NET_CAP_GAMEPAD);
    check(pairing.offer.shown_grants == NET_CAP_GAMEPAD, "the shown ticks are stored");
    pairing_set_ticks(&pairing, NET_CAP_SHARE);
    check(pairing.ticks == NET_CAP_SHARE, "the last screen's ticks are stored");

    // A new window starts clean, but for what came from the network.
    NetAccessEvent event = request_event(3, "PHONE", "123456789", NET_CAP_GAMEPAD);
    pairing_take_access_event(&pairing, &event, "?", NOW);
    NetAccessEvent failed = access_event(NetAccessEventType::pairing_failed, 6);
    pairing_take_access_event(&pairing, &failed, "?", NOW);
    pairing.news = PAIRING_NEWS_PAIRED;
    pairing.try_.step = NetPairStep::typing;
    pairing.try_.notice = NetPairNotice::timed_out;
    pairing.offer.done = true;
    pairing.offer.shown_grants = NET_CAP_GAMEPAD | NET_CAP_SHARE;   // ticked in the last window
    pairing_reset_for_window(&pairing);
    check(pairing.try_.step == NetPairStep::list && pairing.offer.shown_grants == 0 &&
              !pairing.offer.done && pairing.ticks == 0,
          "a new window starts at the list");
    check(pairing.offer.request && pairing.offer.notice == NetPairNotice::too_many_wrong &&
              pairing.try_.notice == NetPairNotice::timed_out && pairing.news == PAIRING_NEWS_PAIRED,
          "a new window keeps the request, the notices and the news");

    pairing_refuse_request(&pairing, nullptr);
    check(!pairing.offer.request, "refusing ends the request");
    pairing.offer.done = true;
    pairing_end_done(&pairing);
    check(!pairing.offer.done, "PAIRED WITH is dismissed");

    // The card is the latest notice of the three.
    pairing = {};
    pairing.try_.notice = NetPairNotice::failed;
    pairing.try_.notice_at = seconds(NOW + 10);
    pairing.offer.notice = NetPairNotice::timed_out;
    pairing.offer.notice_at = seconds(NOW + 5);
    Str text = Str::count;
    uint64_t since = 0;
    check(pairing_notice_card(&pairing, &text, &since) && text == Str::net_pair_failed && since == NOW + 10,
          "card: PAIR A DEVICE's, the later");
    pairing.forget_notice_ms = NOW + 20;
    check(pairing_notice_card(&pairing, &text, &since) && text == Str::pair_forget_here_only && since == NOW + 20,
          "card: FORGET's, the later");
    pairing.offer.notice_at = seconds(NOW + 30);
    check(pairing_notice_card(&pairing, &text, &since) && text == Str::net_pair_timed_out && since == NOW + 30,
          "card: GENERATE PAIRING CODE's, the later");
    pairing = {};
    check(!pairing_notice_card(&pairing, &text, &since), "card: none");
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

    // Every key the library gives finds its own words in strings.txt (no
    // fallback): each notice of PAIR A DEVICE with each refusal, the
    // showing side's, the wrong-code line.
    const NetPairNotice notices[] = {NetPairNotice::timed_out, NetPairNotice::failed, NetPairNotice::refused,
                                     NetPairNotice::too_many_wrong};
    const NetClientRefusal refusals[] = {
        NetClientRefusal::none,         NetClientRefusal::not_paired,         NetClientRefusal::pairing_closed,
        NetClientRefusal::wrong_code,   NetClientRefusal::refused,            NetClientRefusal::unknown_host,
        NetClientRefusal::connection,   NetClientRefusal::beacon_unreachable, NetClientRefusal::host_offline,
        NetClientRefusal::no_route,     NetClientRefusal::guest_full,         NetClientRefusal::guest_link,
        NetClientRefusal::guest_kicked,
    };
    Str found = Str::count;
    for (size_t n = 0; n < sizeof(notices) / sizeof(notices[0]); n++)
    {
        NetPairOffer offer;
        offer.notice = notices[n];
        check(piccolo_text_find(net_pair_offer_notice_key(&offer), &found), "key: the showing side's notice has words");
        for (size_t r = 0; r < sizeof(refusals) / sizeof(refusals[0]); r++)
        {
            NetPairTry attempt;
            attempt.notice = notices[n];
            attempt.refusal = refusals[r];
            check(piccolo_text_find(net_pair_try_notice_key(&attempt), &found), "key: the try's notice has words");
        }
    }
    check(piccolo_text_find(net_pair_wrong_code_key(), &found) && found == pairing_wrong_code_text(),
          "key: the wrong-code line has words");

    // PAIR A DEVICE: a device that still lists us (we forgot it, it wasn't told) asks to be cleared there.
    Pairing known;
    known.try_.notice = NetPairNotice::refused;
    known.try_.notice_at = seconds(NOW);
    known.try_.refusal = NetClientRefusal::unknown_host;
    check(pairing_try_notice_text(&known) == Str::net_pair_remove_first, "try: still known there");
    check(card_text(&known) == Str::net_pair_remove_first, "try: the card says it too");
    known.try_.refusal = NetClientRefusal::refused;
    check(pairing_try_notice_text(&known) == Str::net_refused_refused, "try: other reasons as they are");

    // The words stay piccolo's, as agreed (only the keys moved).
    check(english_is(Str::net_pair_timed_out, "PAIRING TIMED OUT"), "words: PAIRING TIMED OUT");
    check(english_is(Str::net_pair_failed, "PAIRING FAILED"), "words: PAIRING FAILED");
    check(english_is(Str::net_pair_remove_first, "REMOVE THIS DEVICE ON IT FIRST"), "words: REMOVE ... FIRST");
    check(english_is(Str::net_pair_wrong_code, "INCORRECT CODE, TYPE THE NEW ONE"), "words: INCORRECT CODE");
    check(english_is(Str::net_refused_refused, "HOST REFUSED PAIRING REQUEST"), "words: HOST REFUSED");
    check(english_is(Str::net_refused_wrong_code, "TOO MANY WRONG PAIRING ATTEMPTS"), "words: TOO MANY WRONG");
    check(english_is(Str::net_refused_not_paired, "DEVICE UNPAIRED, PAIR AGAIN"), "words: DEVICE UNPAIRED");
    check(english_is(Str::pair_forget_here_only, "REMOVE THIS DEVICE ON IT TOO"), "words: REMOVE ... TOO");
}

static void test_forget()
{
    // FORGET's result: only a new here_only gives the notice, once.
    Pairing pairing;
    NetShareLinkStatus link;
    pairing_note_forget(&pairing, nullptr, NOW);
    pairing_note_forget(&pairing, &link, NOW);
    check(pairing.forget_notice_ms == 0, "forget: no FORGET, no notice");
    link.forget_result = NetClientForget::told;
    link.forget_count = 1;
    pairing_note_forget(&pairing, &link, NOW + 1);
    check(pairing.forget_notice_ms == 0 && pairing.forget_seen == 1, "forget: told gives no notice");
    link.forget_result = NetClientForget::here_only;
    link.forget_count = 2;
    pairing_note_forget(&pairing, &link, NOW + 2);
    check(pairing.forget_notice_ms == NOW + 2, "forget: here only gives the notice");
    check(card_text(&pairing) == Str::pair_forget_here_only, "forget: its words");
    pairing.forget_notice_ms = 0;
    pairing_note_forget(&pairing, &link, NOW + 3);
    check(pairing.forget_notice_ms == 0, "forget: the same result shows once");
    pairing_reset_for_window(&pairing);
    pairing_note_forget(&pairing, &link, NOW + 4);
    check(pairing.forget_notice_ms == 0, "forget: opening the window doesn't show it again");
    link.forget_count = 3;
    pairing_note_forget(&pairing, &link, NOW + 5);
    check(pairing.forget_notice_ms == NOW + 5, "forget: a new count shows again");
}

static void test_pick()
{
    NetShareLink idle_link;   // never started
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
    pairing_follow(&pairing, &idle_link, &link, NOW);
    picked = pairing_picked(&pairing, &link);
    check(pairing.picked && picked == &link.found[0], "a reordered list keeps the pick on its device");
    check(picked != nullptr && picked->address.port == 55420, "the same address and port, not the neighbour's port");

    // The picked device goes: the pick goes, nobody else takes it.
    link.found.erase(link.found.begin());
    pairing_follow(&pairing, &idle_link, &link, NOW + 10);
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
    test_link();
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
