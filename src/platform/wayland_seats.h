#pragma once

// A Wayland desktop with several seats (Sway's `seat ... attach`): one pointer
// each, which is how two mice are two there. SDL takes X11 (Xwayland) on a
// desktop without fifo-v1, Sway among them, and there it can hide only one
// seat's pointer: the other's stays on the screen beside piccolo's own
// (Andrés, 2026-12-27). So with several seats piccolo asks SDL for Wayland.

// Before SDL_Init. SDL_VIDEO_DRIVER in the environment wins.
void wayland_seats_pick_driver();
