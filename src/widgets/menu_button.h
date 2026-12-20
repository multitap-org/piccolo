#pragma once

// The floating ☰ over the game on a touch screen: it opens the QUICK MENU
// (Andrés, 2026-12-18). A widget of its own, not a part of the touch gamepad:
// it shows with the pad hidden too, at the pad's opacities. piccoletto's
// REMOTE PLAY has the same square at the same place (retroui's stats_hud).
//
// It sits at the top right. Where a button of the pad is already there, it
// moves left until it's free, so it is never under one.
//
// The fingers are the touch gamepad's (TouchFingers: the mouse too, on a desktop).
// menu_button_place says where, menu_button_update plays the fingers (no GUI),
// and menu_button_draw draws it.

#include "onscreen_pad.h"

struct MenuButton
{
    bool  shown = false;
    bool  held  = false;   // a finger is on it
    float x     = 0.0f;    // window pixels
    float y     = 0.0f;
    float size  = 0.0f;
};

// Every frame, after onscreen_pad_place. `playing`: a game runs with no menu up.
void menu_button_place(MenuButton* button, OnscreenPad* pad, bool playing, float width, float height);

// Before the pad sees the fingers: true when one comes up still on it.
bool menu_button_update(MenuButton* button, OnscreenPad* pad);

// Whether (x, y), window pixels, is on it: what lies under it leaves that finger alone.
bool menu_button_has(const MenuButton* button, float x, float y);

// Over the game and the pad, behind every window.
void menu_button_draw(const MenuButton* button, const PadLook* look, RetroUiFont* pixel_font);
