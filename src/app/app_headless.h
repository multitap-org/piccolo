#pragma once

// HEADLESS MODE (headless.h; Andrés, 2026-12-25): a connected device takes its
// console off piccolo's screen, and once every console is away the window goes
// to the tray or shows white noise. Its state is in AppRemote (app_net_remote.h).
// (app_headless.cpp)

#include <cstdint>

struct App;

void headless_tell(App* app);
void headless_back(App* app, bool pause);
// GO HEADLESS in a game alone: `peer`'s pads take port 1.
void headless_take_port1(App* app, uint32_t peer);
// The game is played elsewhere only, with piccolo's window away or on white
// noise: no sound here, and its menus don't pause the game.
bool headless_game_away(const App* app);
// This device no longer sees the game (it left, or, still `connected`, it
// stopped its stream or lost STREAM): its GO HEADLESS ends. A game alone
// pauses, since nobody plays it, unless the device goes on with its pad
// (GAMEPAD, on piccolo's screen).
void headless_peer_gone(App* app, uint32_t peer, bool connected);
// Every loop, after net_follow_stream_sources: GO HEADLESS takes the asking
// device's console off piccolo's screen (Andrés, 2026-12-25); once they are
// all away, the window goes to the tray, or shows white noise with MINIMIZE
// TO TRAY off (SETTINGS > NETWORK > STREAMING). It comes back when asked
// here, when a device gives its console back, and, with RESTORE
// AUTOMATICALLY, when the device that used GO HEADLESS disconnects.
void headless_follow(App* app);
