#include "pairing.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL_log.h>

#include "net_client.h"
#include "piccolo_text.h"

// The library's clocks are seconds, piccolo's SDL_GetTicks() milliseconds.
static double seconds(uint64_t ms)
{
    return static_cast<double>(ms) / 1000.0;
}

static uint64_t milliseconds(double seconds)
{
    return seconds > 0.0 ? static_cast<uint64_t>(std::llround(seconds * 1000.0)) : 0;
}

// --- PAIR A DEVICE's connection ---------------------------------------------
// NetPairTry reaches FILE TRANSFER's NetShareLink through these (net_pair_flow.h:
// NetPairLinkCalls). Built for each call that may use them: the link, and
// BEACON SERVER for ENTER A CODE.

struct PairLink
{
    NetShareLink* link = nullptr;
    const char*   beacon = nullptr;   // nullptr: not pairing through the beacon now
};

static bool link_connect(void* user, NetAddress address)
{
    PairLink* pair_link = static_cast<PairLink*>(user);
    return net_share_link_started(pair_link->link) && net_share_link_connect(pair_link->link, address, true);
}

static bool link_pair_beacon(void* user, const char* code)
{
    PairLink* pair_link = static_cast<PairLink*>(user);
    if (!net_share_link_started(pair_link->link))
    {
        return false;
    }
    if (pair_link->beacon != nullptr)
    {
        net_share_link_set_beacon(pair_link->link, pair_link->beacon);   // as FILE TRANSFER does
    }
    return net_share_link_pair_beacon(pair_link->link, code);
}

static bool link_enter_code(void* user, const char* code)
{
    PairLink* pair_link = static_cast<PairLink*>(user);
    return net_share_link_started(pair_link->link) && net_share_link_enter_code(pair_link->link, code);
}

static void link_close(void* user)
{
    PairLink* pair_link = static_cast<PairLink*>(user);
    if (net_share_link_started(pair_link->link))
    {
        net_share_link_disconnect(pair_link->link);
    }
}

static NetPairLinkCalls link_calls(PairLink* pair_link)
{
    NetPairLinkCalls calls;
    calls.user = pair_link;
    calls.connect = link_connect;
    calls.pair_beacon = link_pair_beacon;
    calls.enter_code = link_enter_code;
    calls.close = link_close;
    return calls;
}

// --- Texts ------------------------------------------------------------------

// The words of a library key; `fallback` for a key strings.txt lacks
// (pairing_test checks every key the library gives finds its own).
static Str key_text(const char* key, Str fallback)
{
    Str text = fallback;
    piccolo_text_find(key, &text);
    return text;
}

Str pairing_refusal_text(NetClientRefusal refusal)
{
    return key_text(net_client_refusal_key(refusal), Str::net_refused_connection);
}

Str pairing_try_notice_text(const Pairing* pairing)
{
    return key_text(net_pair_try_notice_key(&pairing->try_), Str::net_pair_failed);
}

Str pairing_shown_gone_text(const Pairing* pairing)
{
    // The showing side's words for that notice (as its card).
    NetPairOffer said;
    said.notice = pairing->shown_gone;
    return key_text(net_pair_offer_notice_key(&said), Str::net_pair_timed_out);
}

Str pairing_wrong_code_text()
{
    return key_text(net_pair_wrong_code_key(), Str::net_pair_wrong_code);
}

bool pairing_notice_card(const Pairing* pairing, Str* text, uint64_t* since_ms)
{
    // The latest of the three: each side keeps its own until its next start.
    // (Its words looked up only when asked: a walk of the strings table.)
    enum class Source : uint8_t
    {
        none,
        attempt,
        offer,
        forget,
    };
    Source source = Source::none;
    uint64_t latest = 0;
    if (pairing->try_.notice != NetPairNotice::none)
    {
        source = Source::attempt;
        latest = milliseconds(pairing->try_.notice_at);
    }
    uint64_t offer_at = milliseconds(pairing->offer.notice_at);
    if (pairing->offer.notice != NetPairNotice::none && (source == Source::none || offer_at >= latest))
    {
        source = Source::offer;
        latest = offer_at;
    }
    if (pairing->forget_notice_ms != 0 && (source == Source::none || pairing->forget_notice_ms >= latest))
    {
        source = Source::forget;
        latest = pairing->forget_notice_ms;
    }
    *since_ms = latest;
    if (text != nullptr && source == Source::attempt)
    {
        *text = pairing_try_notice_text(pairing);
    }
    else if (text != nullptr && source == Source::offer)
    {
        *text = key_text(net_pair_offer_notice_key(&pairing->offer), Str::net_pair_failed);
    }
    else if (text != nullptr && source == Source::forget)
    {
        *text = Str::pair_forget_here_only;
    }
    return source != Source::none;
}

// --- State ------------------------------------------------------------------

// The try back to its list, its notice kept, the connection untouched.
static void reset_try(NetPairTry* t)
{
    NetPairNotice notice = t->notice;
    NetClientRefusal refusal = t->refusal;
    double notice_at = t->notice_at;
    *t = {};
    t->notice = notice;
    t->refusal = refusal;
    t->notice_at = notice_at;
}

void pairing_reset_device(Pairing* pairing)
{
    reset_try(&pairing->try_);
    pairing_unpick(pairing);
    pairing->ticks = 0;
}

void pairing_reset_for_window(Pairing* pairing)
{
    NetPairTry kept_try = pairing->try_;
    NetPairOffer offer = pairing->offer;   // the request (none while closed: a request opens the window) and its notice
    uint64_t forget_notice_ms = pairing->forget_notice_ms;
    uint32_t forget_seen = pairing->forget_seen;   // (a result already shown stays shown)
    uint32_t news = pairing->news;
    *pairing = {};
    reset_try(&kept_try);
    pairing->try_ = kept_try;
    pairing->offer = offer;
    net_pair_offer_end_done(&pairing->offer);
    pairing->offer.shown_grants = PAIRING_SHOWN_DEFAULT;
    pairing->forget_notice_ms = forget_notice_ms;
    pairing->forget_seen = forget_seen;
    pairing->news = news;
}

void pairing_note_forget(Pairing* pairing, const NetShareLinkStatus* link, uint64_t now_ms)
{
    if (link == nullptr || link->forget_count == pairing->forget_seen)
    {
        return;
    }
    pairing->forget_seen = link->forget_count;
    if (link->forget_result == NetClientForget::here_only)
    {
        pairing->forget_notice_ms = now_ms;
    }
}

// --- Following the connection -----------------------------------------------

// What a device just paired may use here at first: what it uses that we
// offer, without FILE TRANSFER and SETTINGS for an unsigned build.
static NetCaps default_ticks(NetCaps uses, bool signed_build)
{
    NetCaps ticks = uses & NET_CAPS_ALL;
    if (!signed_build)
    {
        ticks &= ~NET_CAPS_UNSIGNED_OFF;
    }
    return ticks;
}

NetPairTryNews pairing_take_client_event(Pairing* pairing, const NetClientEvent* event,
                                         const NetShareLinkStatus* status, uint64_t now_ms)
{
    NetPairTryNews news = net_pair_try_take(&pairing->try_, event, seconds(now_ms));
    if (news != NetPairTryNews::paired)
    {
        return news;
    }
    const NetPairTry* t = &pairing->try_;
    pairing->ticks = default_ticks(t->host.uses, t->host_signed);
    // A device that knew us (paired before): its grants as they are.
    for (size_t i = 0; !t->newly_paired && status != nullptr && i < status->paired_devices.size(); i++)
    {
        if (std::memcmp(status->paired_devices[i].key, t->host_key, NET_KEY_SIZE) == 0)
        {
            pairing->ticks = status->paired_devices[i].grants;
        }
    }
    return news;
}

// Which of a frame's answers the window must act on: an end over everything.
static int32_t news_rank(NetPairTryNews news)
{
    switch (news)
    {
    case NetPairTryNews::none:
        return 0;
    case NetPairTryNews::code_asked:
        return 1;
    case NetPairTryNews::code_wrong:
        return 2;
    case NetPairTryNews::paired:
        return 3;
    case NetPairTryNews::ended:
        return 4;
    }
    return 0;
}

NetPairTryNews pairing_follow(Pairing* pairing, NetShareLink* link, const NetShareLinkStatus* status,
                              uint64_t now_ms)
{
    NetPairTryNews result = NetPairTryNews::none;
    if (net_share_link_started(link))
    {
        net_share_link_take_events(link, &pairing->events);
        for (size_t i = 0; i < pairing->events.size(); i++)
        {
            NetPairTryNews news = pairing_take_client_event(pairing, &pairing->events[i], status, now_ms);
            result = news_rank(news) > news_rank(result) ? news : result;
        }
        pairing->events.clear();
    }
    if (status == nullptr)
    {
        return result;
    }
    if (pairing->try_.step == NetPairStep::done && status->state == NetShareLinkState::ready)
    {
        pairing->try_.caps = status->caps;   // what it lets us use, as it changes
    }
    // A device that stopped answering leaves the list: its pick goes with
    // it, so PAIR never asks whichever device took its row.
    if (pairing->try_.step == NetPairStep::list && pairing->picked && pairing_picked(pairing, status) == nullptr)
    {
        pairing_unpick(pairing);
    }
    return result;
}

// --- PAIR A DEVICE's presses ------------------------------------------------

void pairing_pick(Pairing* pairing, const NetShareLinkFound* found)
{
    pairing->picked = true;
    pairing->picked_address = found->address;
}

void pairing_unpick(Pairing* pairing)
{
    pairing->picked = false;
    pairing->picked_address = {};
}

const NetShareLinkFound* pairing_picked(const Pairing* pairing, const NetShareLinkStatus* link)
{
    for (size_t i = 0; pairing->picked && link != nullptr && i < link->found.size(); i++)
    {
        if (net_address_equal(link->found[i].address, pairing->picked_address))
        {
            return &link->found[i];
        }
    }
    return nullptr;
}

// The 5 minutes count from PAIR, the time spent typing included (Andrés,
// u33-clock): the start's `now` is the press. Started first, this side's
// wait always ends before the other side's request (its clock starts when
// our ask lands).
bool pairing_start_with_device(Pairing* pairing, const NetShareLinkFound* found, NetShareLink* link, uint64_t now_ms)
{
    PairLink pair_link;
    pair_link.link = link;
    NetPairLinkCalls calls = link_calls(&pair_link);
    return net_pair_try_start_device(&pairing->try_, &calls, found, seconds(now_ms));
}

void pairing_start_with_code(Pairing* pairing, uint64_t now_ms)
{
    net_pair_try_start_code(&pairing->try_, seconds(now_ms));
}

void pairing_submit_code(Pairing* pairing, const char* typed, NetShareLink* link, const char* beacon)
{
    PairLink pair_link;
    pair_link.link = link;
    pair_link.beacon = beacon;
    NetPairLinkCalls calls = link_calls(&pair_link);
    net_pair_try_submit(&pairing->try_, &calls, typed);
}

void pairing_set_ticks(Pairing* pairing, NetCaps ticks)
{
    pairing->ticks = ticks;
}

void pairing_apply_ticks(Pairing* pairing, NetShareLink* link, const NetShareLinkStatus* status)
{
    // The last screen's ticks: what the device just paired may use here
    // (told to it at once: one pairing, both ways).
    if (!net_share_link_started(link) || pairing->try_.step != NetPairStep::done)
    {
        return;
    }
    // By key, in the status as it is now: the list may have changed
    // since this device connected, and its index with it.
    int32_t index = -1;
    for (size_t i = 0; status != nullptr && i < status->paired_devices.size(); i++)
    {
        if (std::memcmp(status->paired_devices[i].key, pairing->try_.host_key, NET_KEY_SIZE) == 0)
        {
            index = static_cast<int32_t>(i);
        }
    }
    if (index >= 0)
    {
        net_share_link_set_grants(link, static_cast<uint32_t>(index), pairing->ticks);
        SDL_Log("Pair: \"%s\" may use here: %s", pairing->try_.host.name, net_caps_name(pairing->ticks).c_str());
    }
    else
    {
        SDL_Log("Pair: \"%s\" is no longer in the list, its ticks are not applied", pairing->try_.host.name);
    }
}

void pairing_leave_device(Pairing* pairing, NetShareLink* link, bool share_open)
{
    PairLink pair_link;
    pair_link.link = link;
    NetPairLinkCalls calls = link_calls(&pair_link);
    // A code given up closes; paired: FILE TRANSFER connects again when used.
    net_pair_try_leave(&pairing->try_, &calls, share_open);
    pairing_unpick(pairing);
    pairing->ticks = 0;
}

// --- GENERATE PAIRING CODE's presses ----------------------------------------

void pairing_show_code(Pairing* pairing, NetAccess* access, uint64_t now_ms)
{
    net_pair_offer_show(&pairing->offer, access, seconds(now_ms));
}

void pairing_new_code(Pairing* pairing, NetAccess* access, uint64_t now_ms)
{
    pairing->shown_gone = NetPairNotice::none;
    pairing_show_code(pairing, access, now_ms);
}

void pairing_end_shown(Pairing* pairing, NetAccess* access)
{
    net_pair_offer_end_shown(&pairing->offer, access);
    pairing->shown_gone = NetPairNotice::none;
}

void pairing_end_done(Pairing* pairing)
{
    net_pair_offer_end_done(&pairing->offer);
}

void pairing_set_request_grants(Pairing* pairing, NetAccess* access, uint32_t peer, NetCaps grants)
{
    net_pair_offer_set_request_grants(&pairing->offer, access, peer, grants);
}

void pairing_set_shown_grants(Pairing* pairing, NetAccess* access, NetCaps grants)
{
    net_pair_offer_set_shown_grants(&pairing->offer, access, grants);
}

void pairing_refuse_request(Pairing* pairing, NetAccess* access)
{
    net_pair_offer_refuse(&pairing->offer, access);
}

void pairing_network_stopped(Pairing* pairing)
{
    net_pair_offer_network_stopped(&pairing->offer);
}

// --- Time-outs --------------------------------------------------------------

bool pairing_expire(Pairing* pairing, NetShareLink* link, uint64_t now_ms)
{
    // Only PAIR A DEVICE's wait is ours. GENERATE PAIRING CODE's request and
    // shown code are timed by the NetAccess, which starts its clock before
    // piccolo hears of them: their ends come as events (request_expired,
    // code_expired).
    PairLink pair_link;
    pair_link.link = link;
    NetPairLinkCalls calls = link_calls(&pair_link);
    if (!net_pair_try_expire(&pairing->try_, &calls, seconds(now_ms)))
    {
        return false;
    }
    pairing_unpick(pairing);
    pairing->ticks = 0;
    return true;
}

// --- Events from the network (NetAccess) ------------------------------------

uint32_t pairing_take_access_event(Pairing* pairing, const NetAccessEvent* event, const char* name, uint64_t now_ms)
{
    bool was_shown = pairing->offer.shown;
    uint32_t news = net_pair_offer_take(&pairing->offer, event, seconds(now_ms));
    if ((news & NET_PAIR_NEWS_PAIRED) != 0)
    {
        pairing->done_name = name;
        pairing->news |= PAIRING_NEWS_PAIRED;
    }
    else if (was_shown && !pairing->offer.shown)
    {
        // Our code went by itself (ran out, or guessed at too often): the
        // window stays on its mode and says why, with NEW CODE (c16), also
        // behind a request or PAIRED WITH (said once they're done).
        pairing->shown_gone = pairing->offer.notice;
    }
    return news;
}
