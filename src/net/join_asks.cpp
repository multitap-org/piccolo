// A netplay room's asks to join, on the host (join_asks.h).

#include "join_asks.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "game_rooms.h"

void join_asks_take(JoinAsks* asks, const NetAccess* access)
{
    asks->asks.clear();
    if (access == nullptr)
    {
        return;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetAccessPeer* asking = net_access_guest_asking(access, peer);
        if (asking == nullptr)
        {
            continue;
        }
        JoinAsk ask;
        ask.peer = peer;
        std::memcpy(ask.key, asking->key, sizeof(ask.key));
        std::snprintf(ask.name, sizeof(ask.name), "%s", asking->guest_name[0] != '\0' ? asking->guest_name : "?");
        std::snprintf(ask.game, sizeof(ask.game), "%s", join_asks_other_game(access, asking));
        ask.since = asking->since;
        // Oldest first: the card answers the one that has waited longest.
        size_t at = asks->asks.size();
        while (at > 0 && asks->asks[at - 1].since > ask.since)
        {
            at--;
        }
        asks->asks.insert(asks->asks.begin() + static_cast<std::ptrdiff_t>(at), ask);
    }
}

const char* join_asks_other_game(const NetAccess* access, const NetAccessPeer* asking)
{
    if (!access->netplay || asking->guest_game.name[0] == '\0' ||
        game_rooms_same_game(&access->netplay_room.game, &asking->guest_game))
    {
        return "";
    }
    return asking->guest_game.name;
}

const JoinAsk* join_asks_card(const JoinAsks* asks)
{
    return asks->asks.empty() ? nullptr : &asks->asks[0];
}

bool join_asks_hold(JoinAsks* asks, bool in_game, bool held, uint64_t now_ms, JoinAsk* accepted)
{
    const JoinAsk* card = join_asks_card(asks);
    if (card == nullptr || !in_game)
    {
        input_hold_reset(&asks->hold);
        asks->hold_peer = NET_NO_PEER;
        return false;
    }
    if (card->peer != asks->hold_peer || std::memcmp(card->key, asks->hold_key, sizeof(asks->hold_key)) != 0)
    {
        // A new card: a START already down when it shows isn't a hold of it.
        input_hold_reset(&asks->hold);
        asks->hold.fired = held;
        asks->hold_peer = card->peer;
        std::memcpy(asks->hold_key, card->key, sizeof(asks->hold_key));
    }
    // As long as HOLD START TO REMAP's hold (REMAP_PROMPT_HOLD_MS, the pairing request's card's too).
    if (!input_hold_update(&asks->hold, held, now_ms, INPUT_LONG_PRESS_MS))
    {
        return false;
    }
    *accepted = *card;
    return true;
}

static double left_seconds(const JoinAsk* ask, double now)
{
    double left = NET_ACCESS_ASK_SECONDS - (now - ask->since);
    if (left < 0.0)
    {
        return 0.0;
    }
    return left > NET_ACCESS_ASK_SECONDS ? NET_ACCESS_ASK_SECONDS : left;
}

float join_asks_bar(const JoinAsk* ask, double now)
{
    return static_cast<float>(left_seconds(ask, now) / NET_ACCESS_ASK_SECONDS);
}

uint32_t join_asks_seconds_left(const JoinAsk* ask, double now)
{
    return static_cast<uint32_t>(std::ceil(left_seconds(ask, now)));
}

float join_asks_hold_fill(const JoinAsks* asks, uint64_t now_ms)
{
    const InputHold* hold = &asks->hold;
    if (hold->since_ms == 0 || hold->fired || now_ms < hold->since_ms)
    {
        return 0.0f;
    }
    float fill = static_cast<float>(now_ms - hold->since_ms) / static_cast<float>(INPUT_LONG_PRESS_MS);
    return fill > 1.0f ? 1.0f : fill;
}
