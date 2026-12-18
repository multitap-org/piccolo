#pragma once

// COPY where there's no clipboard (Andrés, 2026-12-17: piccolo under KMSDRM,
// no desktop): every COPY tries the clipboard first; when that fails, this
// card shows the text instead, whole and selectable, with its QR code to scan
// with a phone. One rule for every COPY (today: the invite link, from REMOTE
// PLAY and QUICK MENU).
//
//   +- INVITE LINK ---------------------------------------+
//   | THIS DEVICE HAS NO CLIPBOARD: SCAN IT, OR TYPE IT.   |
//   | [piccolo://join/...                               ]  |
//   |                 [QR]                                 |
//   |                                         [CLOSE]      |
//   +------------------------------------------------------+
//
// Later, not now: sending the text to a paired device for its clipboard.
//
// Split like every window: _state fills what it shows, _draw draws it and
// records CLOSE, _apply says whether it was closed.

#include <cstdint>

#include "localization.h"
#include "qr_view.h"
#include "retro_ui_font.h"

struct TextCardWindowState
{
    const Localization* strings = nullptr;
    const char*         title = "";
    const char*         text = "";
    QrView*             qr = nullptr;   // kept by the caller (encoded once per text)
};

struct TextCardWindowAction
{
    bool close = false;
};

void text_card_window_draw(const TextCardWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                           TextCardWindowAction* action);
bool text_card_window_apply(const TextCardWindowAction* action);
