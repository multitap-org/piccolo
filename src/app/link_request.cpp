// The link request card's decisions (link_request.h).

#include "link_request.h"

// A frame longer than this counts as this much (a stall, a breakpoint).
constexpr uint64_t MAX_STEP_MS = 250;

void link_request_game_changed(LinkRequest* request)
{
    uint64_t seen = request->seen;
    bool seen_any = request->seen_any;
    *request = {};
    request->seen = seen;
    request->seen_any = seen_any;
}

void link_request_silence(LinkRequest* request)
{
    request->silenced = true;
    request->card = false;
    request->trying_since_ms = 0;
}

void link_request_debug_card(LinkRequest* request, uint64_t now_ms)
{
    request->card = true;
    request->debug = true;
    request->card_since_ms = now_ms;
    request->counted_ms = 0;
    input_hold_reset(&request->hold);
}

static void card_gone(LinkRequest* request, uint64_t now_ms)
{
    request->card = false;
    request->debug = false;
    request->card_gone_ms = now_ms;
    request->trying_since_ms = 0;
    input_hold_reset(&request->hold);
}

LinkRequestResult link_request_update(LinkRequest* request, const LinkRequestInput* input)
{
    LinkRequestResult result = {};
    uint64_t now = input->now_ms;
    uint64_t step = request->last_ms != 0 && now > request->last_ms ? now - request->last_ms : 0;
    step = step > MAX_STEP_MS ? MAX_STEP_MS : step;
    request->last_ms = now;

    // The game's tries since the last frame.
    bool tried = request->seen_any && input->wanted != request->seen;
    request->seen = input->wanted;
    request->seen_any = true;
    if (tried)
    {
        if (request->trying_since_ms == 0 || now - request->last_try_ms > LINK_REQUEST_GAP_MS)
        {
            request->trying_since_ms = now;
        }
        request->last_try_ms = now;
    }
    else if (request->trying_since_ms != 0 && now - request->last_try_ms > LINK_REQUEST_GAP_MS)
    {
        request->trying_since_ms = 0;   // it stopped trying
    }

    if (request->card)
    {
        // A real card goes with what let it ask (EXPERIMENTAL FEATURES off, a
        // console started from PORT MANAGER meanwhile); DEBUG's stays.
        if (!request->debug && !input->may_ask)
        {
            card_gone(request, now);
            return result;
        }
        bool held = (input->in_game || request->debug) && input->start_held;
        if (input_hold_update(&request->hold, held, now, LINK_REQUEST_HOLD_MS))
        {
            result.accepted = true;
            card_gone(request, now);
            return result;
        }
        if ((input->in_game || request->debug) && !held)
        {
            request->counted_ms += step;
        }
        if (request->counted_ms >= LINK_REQUEST_CARD_MS)
        {
            card_gone(request, now);
        }
        return result;
    }

    bool again = request->card_gone_ms == 0 || now - request->card_gone_ms >= LINK_REQUEST_AGAIN_MS;
    // Tries spanning 3 s, the last one just now (not a pause after them).
    bool trying = request->trying_since_ms != 0 && request->last_try_ms == now &&
                  request->last_try_ms - request->trying_since_ms >= LINK_REQUEST_TRYING_MS;
    if (trying && again && !request->silenced && input->may_ask && input->in_game && !input->blocked)
    {
        request->card = true;
        request->card_since_ms = now;
        request->counted_ms = 0;
        // A START already down when it shows (the game's own) isn't a hold of it.
        input_hold_reset(&request->hold);
        request->hold.fired = input->start_held;
    }
    return result;
}

uint32_t link_request_seconds_left(const LinkRequest* request)
{
    uint64_t left = request->counted_ms < LINK_REQUEST_CARD_MS ? LINK_REQUEST_CARD_MS - request->counted_ms : 0;
    return static_cast<uint32_t>((left + 999) / 1000);
}

float link_request_bar(const LinkRequest* request)
{
    uint64_t left = request->counted_ms < LINK_REQUEST_CARD_MS ? LINK_REQUEST_CARD_MS - request->counted_ms : 0;
    return static_cast<float>(left) / static_cast<float>(LINK_REQUEST_CARD_MS);
}

float link_request_hold_fill(const LinkRequest* request, uint64_t now_ms)
{
    if (request->hold.since_ms == 0 || request->hold.fired || now_ms < request->hold.since_ms)
    {
        return 0.0f;
    }
    float fill = static_cast<float>(now_ms - request->hold.since_ms) / static_cast<float>(LINK_REQUEST_HOLD_MS);
    return fill > 1.0f ? 1.0f : fill;
}
