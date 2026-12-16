#pragma once

// START on a link console's port (Andrés, 2026-12-16): while a game runs with
// the cable, a pad on port N (N >= 2) whose console N could start (PORT
// MANAGER would offer ▶ GBC N there) opens the same choice as that button
// ("GAME BOY COLOR 2 / <PAD> PLAYS ON IT. WHICH GAME?") with START, instead
// of sending START to the game (port N of a one-port core goes nowhere).
//
// The START that just joined a port opens nothing (a join is a join), and
// nothing opens while a menu or window is up; those presses are spent, not
// kept for later. START never reaches the game on such a port.
//
// Plain data, no App: the app (app_link_ui.cpp) fills `offers` each frame.

#include <cstdint>

constexpr uint32_t LINK_START_MAX_PORTS = 8;

struct LinkStart
{
    bool start_down[LINK_START_MAX_PORTS] = {};   // START held on the port last frame
};

// `pad_buttons`: each port's RetroPad bits (bit N = RETRO_DEVICE_ID_JOYPAD_N);
// START is taken out of the ports in `offers`. `joined_port`: the port a
// controller joined this frame (-1: none). `may_open`: no menu or window is up.
// Returns the port (0-based) whose START went down and opens the choice, or -1.
int32_t link_start_update(LinkStart* state, uint16_t* pad_buttons, uint32_t port_count, const bool* offers,
                          int32_t joined_port, bool may_open);
