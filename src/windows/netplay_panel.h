#pragma once

// NETPLAY's pages drawn in the one panel, on phones, TVs and consoles
// (netplay_pages.h says which page is which). The same state, actions, rules
// and texts as the desktop's window (netplay_window.h, netplay_text.h); only
// the drawing is another one, on the side panel (side_panel.h).

#include <cstdint>

#include "netplay_window.h"
#include "retro_ui_font.h"

void netplay_panel_draw(NetplayWindow* window, const NetplayWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                        NetplayWindowAction* action);
