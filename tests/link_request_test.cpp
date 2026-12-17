// The link request card (link_request.h): it shows after the game keeps
// trying the cable, P1's START held accepts, it times out, asks again at
// most once a minute, and CANCEL silences it until the game changes.

#include <cstdio>

#include "link_request.h"

static int failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        failures++;
    }
}

// Runs frames of 16 ms from `*now` for `ms`, the game trying every frame when
// `trying`, P1's START held when `held`; true if a frame accepted.
static bool run(LinkRequest* request, LinkRequestInput* input, uint64_t* now, uint64_t ms, bool trying, bool held)
{
    bool accepted = false;
    for (uint64_t t = 0; t < ms; t += 16)
    {
        *now += 16;
        input->now_ms = *now;
        input->wanted += trying ? 1 : 0;
        input->start_held = held;
        accepted = link_request_update(request, input).accepted || accepted;
    }
    return accepted;
}

int main()
{
    LinkRequest request = {};
    LinkRequestInput input = {};
    input.wanted = 40;   // tries before this game: the first read is only a baseline
    input.may_ask = true;
    input.in_game = true;
    uint64_t now = 1000;

    // One read: nothing (the count it found isn't a try).
    run(&request, &input, &now, 16, false, false);
    check(!request.card, "baseline: no card");

    // Nothing tried: no card. The first try: the card (Super Mario Bros.
    // Deluxe's VS GAME clocks one byte and waits).
    run(&request, &input, &now, 3000, false, false);
    check(!request.card, "no tries: no card");
    run(&request, &input, &now, 16, true, false);
    check(request.card, "one try: the card");
    check(link_request_seconds_left(&request) == 10, "the card starts at 10 s");

    // START held under 1 s: nothing; the countdown stops while it's held.
    uint64_t counted = request.counted_ms;
    run(&request, &input, &now, 500, true, true);
    check(request.card && request.counted_ms == counted, "START held: the countdown stops");
    run(&request, &input, &now, 16, true, false);   // let go early: nothing happens

    // Held 1 s: accepted, the card goes.
    bool accepted = run(&request, &input, &now, 1100, true, true);
    check(accepted && !request.card, "START held 1 s: accepted");
    run(&request, &input, &now, 16, true, false);

    // Left alone it times out. A game that keeps trying gets no second card;
    // quiet 3 s, then a try: the card again (no minute to wait).
    LinkRequest timed = {};
    LinkRequestInput timed_input = input;
    uint64_t t_now = 1000;
    run(&timed, &timed_input, &t_now, 16, false, false);
    run(&timed, &timed_input, &t_now, 3100, true, false);
    check(timed.card, "second game: the card");
    run(&timed, &timed_input, &t_now, 10100, true, false);
    check(!timed.card, "10 s: the card goes");
    run(&timed, &timed_input, &t_now, 30000, true, false);
    check(!timed.card, "still trying every frame: no second card");
    run(&timed, &timed_input, &t_now, 2000, false, false);
    run(&timed, &timed_input, &t_now, 16, true, false);
    check(!timed.card, "quiet 2 s, then a try: not yet");
    run(&timed, &timed_input, &t_now, 3100, false, false);
    run(&timed, &timed_input, &t_now, 16, true, false);
    check(timed.card, "quiet 3 s, then a try: the card again");

    // The countdown runs only in GAME.
    uint64_t before = timed.counted_ms;
    timed_input.in_game = false;
    run(&timed, &timed_input, &t_now, 2000, true, false);
    check(timed.card && timed.counted_ms == before, "a menu up: the countdown waits");
    timed_input.in_game = true;

    // CANCEL: never again this game; a new game asks again.
    link_request_silence(&timed);
    run(&timed, &timed_input, &t_now, 5000, false, false);
    run(&timed, &timed_input, &t_now, 70000, true, false);
    check(!timed.card, "silenced: no card");
    link_request_game_changed(&timed);
    run(&timed, &timed_input, &t_now, 3100, true, false);
    check(timed.card, "another game: it asks again");

    // A lone try, the game then waiting: the card stays its 10 s.
    LinkRequest lone = {};
    LinkRequestInput lone_input = input;
    uint64_t l_now = 1000;
    run(&lone, &lone_input, &l_now, 16, false, false);
    run(&lone, &lone_input, &l_now, 16, true, false);
    run(&lone, &lone_input, &l_now, 9000, false, false);
    check(lone.card, "one try, then waiting: the card stays");
    run(&lone, &lone_input, &l_now, 1100, false, false);
    check(!lone.card, "one try, then waiting: gone after 10 s");
    // The game asks again (VS GAME pressed again, PLEASE WAIT entered again).
    run(&lone, &lone_input, &l_now, 3000, false, false);
    run(&lone, &lone_input, &l_now, 16, true, false);
    check(lone.card, "asked again after the card went: the card again");

    // ACCEPT, then the consoles stop: the next ask shows it again.
    LinkRequest acc = {};
    LinkRequestInput acc_input = input;
    uint64_t a_now = 1000;
    run(&acc, &acc_input, &a_now, 16, false, false);
    run(&acc, &acc_input, &a_now, 16, true, false);
    bool acc_ok = run(&acc, &acc_input, &a_now, 1100, false, true);
    acc_input.may_ask = false;   // the consoles run
    run(&acc, &acc_input, &a_now, 20000, false, false);
    acc_input.may_ask = true;    // one stopped: the cable is free again
    run(&acc, &acc_input, &a_now, 16, true, false);
    check(acc_ok && acc.card, "accepted, consoles stopped, the game asks: the card again");

    // Not when it may not ask (a console runs), nor over a remap card.
    LinkRequest blocked = {};
    LinkRequestInput blocked_input = input;
    blocked_input.blocked = true;
    uint64_t b_now = 1000;
    run(&blocked, &blocked_input, &b_now, 4000, true, false);
    check(!blocked.card, "a remap card up: no card");
    blocked_input.blocked = false;
    blocked_input.may_ask = false;
    run(&blocked, &blocked_input, &b_now, 4000, true, false);
    check(!blocked.card, "may not ask: no card");

    // START already down when the card shows isn't a hold of it.
    LinkRequest down = {};
    LinkRequestInput down_input = input;
    uint64_t d_now = 1000;
    run(&down, &down_input, &d_now, 16, false, false);
    bool early = run(&down, &down_input, &d_now, 5000, true, true);
    check(down.card && !early, "START held from before the card: not accepted");

    // DEBUG's card: no game needed, it counts down on its own.
    LinkRequest debug = {};
    LinkRequestInput debug_input = {};
    uint64_t g_now = 1000;
    link_request_debug_card(&debug, g_now);
    run(&debug, &debug_input, &g_now, 5000, false, false);
    check(debug.card, "debug card: up without a game");
    run(&debug, &debug_input, &g_now, 5100, false, false);
    check(!debug.card, "debug card: gone after 10 s");

    if (failures == 0)
    {
        std::printf("link request: all checks passed\n");
        return 0;
    }
    return 1;
}
