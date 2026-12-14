#pragma once

// TOOLS > SECOND CONSOLE (link-poc, a proof of concept): the second console's
// picture in a small window over the game, movable, that stays up while the
// game runs. The second console is the same core and game, run by a second
// host on its own thread and linked to the game by the link cable
// (app_second.h); piccolo's port 4 plays it.
//
//   +- SECOND CONSOLE ----------------- X +
//   | +---------------------------------+ |
//   | |                                 | |
//   | |   the second console's picture  | |
//   | |                                 | |
//   | +---------------------------------+ |
//   | PORT 4 PLAYS IT. NO SOUND.          |
//   +-------------------------------------+
//
// Its X stops the second console. Split like every window: second_window_state
// fills what it shows (no GUI), second_window_draw draws it and records its
// X, second_window_apply acts on it (no GUI).

#include <cstdint>

#include "localization.h"
#include "retro_ui_font.h"

struct SecondWindow
{
    bool open = false;
};

enum class SecondWindowStatus
{
    starting,   // its core and game are loading
    running,
    failed,     // they could not load
};

struct SecondWindowState
{
    const Localization* strings = nullptr;
    SecondWindowStatus  status = SecondWindowStatus::starting;
    uint64_t texture = 0;          // the picture's texture (VideoTexture::ui_texture); 0 = no picture yet
    float    u_max = 1.0f;         // the part of it the picture fills
    float    v_max = 1.0f;
    uint32_t width = 160;          // the picture's size in its own pixels
    uint32_t height = 144;
    bool     fake_picture = false; // MENU > DEBUG's preview: stripes instead of a texture
};

struct SecondWindowAction
{
    bool closed = false;   // its X
};

void second_window_open(SecondWindow* window);

void second_window_state(SecondWindowState* state, const Localization* strings, SecondWindowStatus status,
                         uint64_t texture, float u_max, float v_max, uint32_t width, uint32_t height);
// Draws the window while open.
void second_window_draw(const SecondWindow* window, const SecondWindowState* state, RetroUiFont* pixel_font,
                        int32_t scale, SecondWindowAction* action);
void second_window_apply(SecondWindow* window, const SecondWindowAction* action);
