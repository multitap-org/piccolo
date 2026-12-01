#include "pairing.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL_log.h>

#include "net_client.h"
#include "piccolo_text.h"

static void set_notice(Pairing* pairing, PairNotice notice, uint64_t now_ms)
{
    pairing->notice = notice;
    pairing->notice_ms = now_ms;
}

// --- Texts ------------------------------------------------------------------

Str pairing_refusal_text(NetClientRefusal refusal)
{
    // multitap-net names each refusal's words (net_client_refusal_key:
    // "net_refused_not_paired"), the same keys piccoletto uses; strings.txt
    // has one entry per key (pairing_test checks every refusal finds its own).
    Str text = Str::net_refused_connection;
    piccolo_text_find(net_client_refusal_key(refusal), &text);
    return text;
}

Str pairing_try_refusal_text(NetClientRefusal refusal)
{
    // Welcomed without a code by a device whose key we don't have: it still
    // lists us (a FORGET here it never heard of), so it didn't ask for the
    // code, and its key can't be trusted without it.
    if (refusal == NetClientRefusal::unknown_host)
    {
        return Str::pair_remove_first;
    }
    return pairing_refusal_text(refusal);
}

Str pairing_notice_text(const Pairing* pairing)
{
    switch (pairing->notice)
    {
    case PairNotice::timed_out:
        return Str::pair_timed_out;
    case PairNotice::refused:
        return pairing_try_refusal_text(pairing->refusal);
    case PairNotice::too_many_wrong:
        return Str::net_refused_wrong_code;   // the same words the typer gets (piccoletto's too)
    case PairNotice::forget_here_only:
        return Str::pair_forget_here_only;
    case PairNotice::none:
    case PairNotice::failed:
        break;
    }
    return Str::pair_failed;
}

Str pairing_shown_gone_text(const Pairing* pairing)
{
    if (pairing->shown.gone == PairNotice::too_many_wrong)
    {
        return Str::net_refused_wrong_code;   // as its notice
    }
    return Str::pair_timed_out;
}

// --- State ------------------------------------------------------------------

void pairing_reset_device(Pairing* pairing)
{
    pairing->phase = PairDevicePhase::list;
    pairing_unpick(pairing);
    pairing->internet = false;
    pairing->wrong = false;
    pairing->host_name.clear();
    pairing->host_kind = NetAppKind::piccolo;
    pairing->host_signed = false;
    pairing->host_uses = 0;
    pairing->given = 0;
    pairing->ticks = 0;
    pairing->device = -1;
    std::memset(pairing->device_key, 0, sizeof(pairing->device_key));
    pairing->newly_paired = false;
    pairing->connection_started = false;
    pairing->device_since_ms = 0;
}

void pairing_reset_for_window(Pairing* pairing)
{
    PairRequest request = pairing->request;   // (none while closed: a request opens the window)
    PairNotice notice = pairing->notice;
    uint64_t notice_ms = pairing->notice_ms;
    uint32_t news = pairing->news;
    uint32_t forget_seen = pairing->forget_seen;   // (a result already shown stays shown)
    *pairing = {};
    pairing->request = request;
    pairing->notice = notice;
    pairing->notice_ms = notice_ms;
    pairing->news = news;
    pairing->forget_seen = forget_seen;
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
        set_notice(pairing, PairNotice::forget_here_only, now_ms);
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

PairingFollowed pairing_follow(Pairing* pairing, const NetShareLinkStatus* link, uint64_t now_ms)
{
    // When GENERATE PAIRING CODE's waiting steps began (pairing_expire's
    // timeouts). PAIR A DEVICE's is stamped by its start.
    if (pairing->request.active && pairing->request.since_ms == 0)
    {
        pairing->request.since_ms = now_ms;   // (a card slides in from then too)
    }
    if (pairing->shown.active && pairing->shown.since_ms == 0)
    {
        pairing->shown.since_ms = now_ms;
    }
    if (link == nullptr)
    {
        return PairingFollowed::nothing;
    }
    if (pairing->phase == PairDevicePhase::list)
    {
        // A device that stopped answering leaves the list: its pick goes
        // with it, so PAIR never asks whichever device took its row.
        if (pairing->picked && pairing_picked(pairing, link) == nullptr)
        {
            pairing_unpick(pairing);
        }
        return PairingFollowed::nothing;
    }
    if (pairing->phase == PairDevicePhase::done)
    {
        pairing->given = link->state == NetShareLinkState::ready ? link->caps : pairing->given;
        return PairingFollowed::nothing;
    }
    PairingFollowed followed = PairingFollowed::nothing;
    // Typing or checking: the outcome, from FILE TRANSFER's connection.
    if (link->state == NetShareLinkState::connecting)
    {
        if (link->code_needed && pairing->phase == PairDevicePhase::checking)
        {
            // The code was wrong: the device shows a new one, typed again.
            pairing->phase = PairDevicePhase::typing;
            pairing->wrong = true;
            followed = PairingFollowed::code_wrong;
        }
        if (link->code_needed && !link->host_name.empty())
        {
            pairing->host_name = link->host_name;   // across the internet: now we know who
        }
    }
    else if (link->state == NetShareLinkState::ready)
    {
        // Ours: connecting set the state under the link's lock before this
        // step began, so a ready now is this connection's. Without
        // newly_paired the device already knew us (paired before).
        pairing->phase = PairDevicePhase::done;
        pairing->newly_paired = link->newly_paired;
        pairing->host_name = link->host_name;
        pairing->host_kind = link->host_kind;
        pairing->host_signed = link->host_signed;
        pairing->host_uses = link->host_uses;
        pairing->given = link->caps;
        pairing->device = link->device;
        std::memcpy(pairing->device_key, link->host_key, NET_KEY_SIZE);
        pairing->ticks = default_ticks(link->host_uses, link->host_signed);
        if (!link->newly_paired && link->device >= 0 && static_cast<size_t>(link->device) < link->paired_devices.size())
        {
            pairing->ticks = link->paired_devices[static_cast<size_t>(link->device)].grants;   // as it is
        }
    }
    else if (pairing->connection_started && link->state == NetShareLinkState::idle)
    {
        // (Whether a follow saw connecting or not: a refusal can land
        // between two frames' copies of the status.)
        // Refused, gone, too many wrong codes, or cancelled on the other
        // side: the link says which, when it knows.
        NetClientRefusal refusal = link->refusal;
        pairing_reset_device(pairing);
        pairing->refusal = refusal;
        set_notice(pairing, refusal != NetClientRefusal::none ? PairNotice::refused : PairNotice::failed, now_ms);
        followed = PairingFollowed::failed;
    }
    return followed;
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
// u33-clock): stamped by the press, not by the first follow, which runs
// only once the window draws. Started first, this side's wait always ends
// before the other side's request (its clock starts when our ask lands).
static void start_waiting(Pairing* pairing, uint64_t now_ms)
{
    pairing->device_since_ms = now_ms;
}

void pairing_start_with_device(Pairing* pairing, const NetShareLinkFound* found, NetShareLink* link, uint64_t now_ms)
{
    // On this network: the device pops its code up for us to type.
    pairing->refusal = NetClientRefusal::none;   // a new try: the last one's reason goes
    pairing->connection_started = false;
    pairing->internet = false;
    pairing->phase = PairDevicePhase::typing;
    pairing->host_name = found->name;
    pairing->host_kind = found->kind;
    start_waiting(pairing, now_ms);
    if (net_share_link_started(link))
    {
        pairing->connection_started = net_share_link_connect(link, found->address, true);
    }
}

void pairing_start_with_code(Pairing* pairing, uint64_t now_ms)
{
    // Across the internet: the code first, then the connection.
    pairing->refusal = NetClientRefusal::none;
    pairing->connection_started = false;   // the code first: pairing_submit_code connects
    pairing->internet = true;
    pairing->phase = PairDevicePhase::typing;
    pairing->host_name.clear();
    start_waiting(pairing, now_ms);
}

void pairing_submit_code(Pairing* pairing, const char* typed, NetShareLink* link, const char* beacon)
{
    if (!net_pair_code_valid(typed) || !net_share_link_started(link))
    {
        return;
    }
    if (pairing->internet && !pairing->connection_started)
    {
        net_share_link_set_beacon(link, beacon);   // as FILE TRANSFER does
        if (net_share_link_pair_beacon(link, typed))
        {
            pairing->connection_started = true;
            pairing->phase = PairDevicePhase::checking;
            pairing->wrong = false;
        }
    }
    else if (net_share_link_enter_code(link, typed))
    {
        pairing->phase = PairDevicePhase::checking;
        pairing->wrong = false;
    }
}

void pairing_set_ticks(Pairing* pairing, NetCaps ticks)
{
    pairing->ticks = ticks;
}

void pairing_apply_ticks(Pairing* pairing, NetShareLink* link, const NetShareLinkStatus* status)
{
    // The last screen's ticks: what the device just paired may use here
    // (told to it at once: one pairing, both ways).
    if (!net_share_link_started(link) || pairing->device < 0)
    {
        return;
    }
    // By key, in the status as it is now: the list may have changed
    // since this device connected, and its index with it.
    int32_t index = -1;
    for (size_t i = 0; status != nullptr && i < status->paired_devices.size(); i++)
    {
        if (std::memcmp(status->paired_devices[i].key, pairing->device_key, NET_KEY_SIZE) == 0)
        {
            index = static_cast<int32_t>(i);
        }
    }
    if (index >= 0)
    {
        net_share_link_set_grants(link, static_cast<uint32_t>(index), pairing->ticks);
        SDL_Log("Pair: \"%s\" may use here: %s", pairing->host_name.c_str(), net_caps_name(pairing->ticks).c_str());
    }
    else
    {
        SDL_Log("Pair: \"%s\" is no longer in the list, its ticks are not applied", pairing->host_name.c_str());
    }
}

void pairing_leave_device(Pairing* pairing, NetShareLink* link, bool share_open)
{
    bool started = net_share_link_started(link);
    bool waiting = pairing->phase == PairDevicePhase::typing || pairing->phase == PairDevicePhase::checking;
    if (started && (waiting || (pairing->phase == PairDevicePhase::done && !share_open)))
    {
        net_share_link_disconnect(link);   // a code given up; or paired: FILE TRANSFER connects again when used
    }
    pairing_reset_device(pairing);
}

// --- GENERATE PAIRING CODE's presses ----------------------------------------

void pairing_show_code(Pairing* pairing, NetAccess* access)
{
    if (access != nullptr && !pairing->shown.active &&
        net_access_show_code(access, pairing->shown.grants, pairing->shown.code))
    {
        pairing->shown.active = true;
        pairing->shown.since_ms = 0;
    }
}

void pairing_new_code(Pairing* pairing, NetAccess* access)
{
    pairing->shown.gone = PairNotice::none;
    pairing_show_code(pairing, access);
}

void pairing_end_shown(Pairing* pairing, NetAccess* access)
{
    if (access != nullptr && pairing->shown.active)
    {
        net_access_end_code(access);
    }
    NetCaps grants = pairing->shown.grants;
    pairing->shown = {};
    pairing->shown.grants = grants;   // the ticks stay for the next code
}

void pairing_end_done(Pairing* pairing)
{
    pairing->code_done = false;
}

void pairing_set_request_grants(Pairing* pairing, NetAccess* access, uint32_t peer, NetCaps grants)
{
    // The request drawn is still the one showing.
    if (!pairing->request.active || pairing->request.peer != peer)
    {
        return;
    }
    pairing->request.grants = grants;
    if (access != nullptr)
    {
        net_access_set_pairing_grants(access, pairing->request.peer, pairing->request.grants);
    }
}

void pairing_set_shown_grants(Pairing* pairing, NetAccess* access, NetCaps grants)
{
    pairing->shown.grants = grants;
    if (access != nullptr && pairing->shown.active)
    {
        net_access_set_shown_grants(access, pairing->shown.grants);
    }
}

void pairing_refuse_request(Pairing* pairing, NetAccess* access)
{
    if (access != nullptr)
    {
        net_access_refuse_pairing(access, pairing->request.peer);
    }
    pairing->request = {};
}

// --- Time-outs --------------------------------------------------------------

static bool expired(uint64_t since_ms, uint64_t now_ms)
{
    return since_ms != 0 && now_ms >= since_ms && now_ms - since_ms >= PAIRING_WAIT_MS;
}

uint32_t pairing_expire(Pairing* pairing, NetShareLink* link, NetAccess* access, uint64_t now_ms)
{
    uint32_t timed_out = 0;
    if ((pairing->phase == PairDevicePhase::typing || pairing->phase == PairDevicePhase::checking) &&
        expired(pairing->device_since_ms, now_ms))
    {
        SDL_Log("Pair: waiting for the code timed out");
        pairing_leave_device(pairing, link, true);
        set_notice(pairing, PairNotice::timed_out, now_ms);
        timed_out |= PAIRING_EXPIRED_DEVICE;
    }
    if (pairing->request.active && expired(pairing->request.since_ms, now_ms))
    {
        // Refused: the device stops asking (it may ask again).
        SDL_Log("Pair: the request from \"%s\" timed out", pairing->request.name);
        pairing_refuse_request(pairing, access);
        set_notice(pairing, PairNotice::timed_out, now_ms);
        timed_out |= PAIRING_EXPIRED_REQUEST;
    }
    if (pairing->shown.active && expired(pairing->shown.since_ms, now_ms))
    {
        SDL_Log("Pair: the pairing code timed out");
        pairing_end_shown(pairing, access);
        pairing->shown.gone = PairNotice::timed_out;   // the window says it, with NEW CODE
        set_notice(pairing, PairNotice::timed_out, now_ms);
        timed_out |= PAIRING_EXPIRED_SHOWN;
    }
    return timed_out;
}

// --- Events from the network (NetAccess) ------------------------------------

void pairing_take_request(Pairing* pairing, const NetAccessEvent* event)
{
    PairRequest* request = &pairing->request;
    if (request->active && request->peer != event->peer)
    {
        return;   // one at a time
    }
    bool same = request->active && request->peer == event->peer;
    request->active = true;
    request->retry = event->retry;
    request->peer = event->peer;
    std::snprintf(request->name, sizeof(request->name), "%s", event->info.name);
    request->kind = event->info.kind;
    request->signed_build = event->signed_build;
    request->uses = event->info.uses;
    std::snprintf(request->code, sizeof(request->code), "%s", event->code);
    if (!same)
    {
        request->grants = event->caps;   // the default ticks, until the user changes them
    }
    request->fresh = true;
}

void pairing_paired(Pairing* pairing, const NetAccessEvent* event, const char* name)
{
    bool from_request = pairing->request.active && pairing->request.peer == event->peer;
    // Not the request's: the shown code's (it ends once a device paired with it).
    bool from_shown = !from_request && pairing->shown.active;
    if (!from_request && !from_shown)
    {
        return;
    }
    pairing->request = {};
    pairing->shown.active = false;
    pairing->code_done = true;
    pairing->done_name = name;
    pairing->done_kind = event->info.kind;
    pairing->done_here = event->caps;
    pairing->done_there = 0;
    pairing->done_there_known = false;
    pairing->done_peer = event->peer;
    pairing->news |= PAIRING_NEWS_PAIRED;
}

void pairing_granted(Pairing* pairing, const NetAccessEvent* event)
{
    if (pairing->code_done && event->peer == pairing->done_peer)
    {
        pairing->done_there = event->caps;
        pairing->done_there_known = true;
    }
}

// The shown code is gone on the NetAccess (its time ran out, or it was guessed
// at too many times): the window leaves the code and shows why.
static void shown_code_gone(Pairing* pairing, PairNotice notice, uint64_t now_ms)
{
    if (!pairing->shown.active)
    {
        return;
    }
    NetCaps grants = pairing->shown.grants;
    pairing->shown = {};
    pairing->shown.grants = grants;
    pairing->shown.gone = notice;   // GENERATE PAIRING CODE says it, with NEW CODE
    set_notice(pairing, notice, now_ms);
}

void pairing_code_expired(Pairing* pairing, uint64_t now_ms)
{
    shown_code_gone(pairing, PairNotice::timed_out, now_ms);
}

void pairing_code_ended(Pairing* pairing, uint64_t now_ms)
{
    shown_code_gone(pairing, PairNotice::too_many_wrong, now_ms);
}

void pairing_network_stopped(Pairing* pairing)
{
    pairing->request = {};
    NetCaps grants = pairing->shown.grants;
    pairing->shown = {};
    pairing->shown.grants = grants;
}

void pairing_failed(Pairing* pairing, uint64_t now_ms)
{
    set_notice(pairing, PairNotice::too_many_wrong, now_ms);
}

void pairing_request_gone(Pairing* pairing, uint32_t peer)
{
    if (pairing->request.active && pairing->request.peer == peer)
    {
        pairing->request = {};
    }
}
