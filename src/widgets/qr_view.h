#pragma once

// A text as a QR code, drawn on a retroui canvas: dark modules on white with the
// quiet zone scanners want (4 modules), each module a whole number of pixels.
//
// REMOTE PLAY > INVITE shows its link as one (Andrés, 2026-12-04).

#include <cstdint>
#include <string>

constexpr int32_t  QR_VIEW_MAX_VERSION = 10;   // 57 x 57 modules: a link of ~150 characters
constexpr uint32_t QR_VIEW_BUFFER = ((QR_VIEW_MAX_VERSION * 4 + 17) * (QR_VIEW_MAX_VERSION * 4 + 17) + 7) / 8 + 1;

struct QrView
{
    std::string text;               // what `modules` encodes ("" = nothing yet)
    bool        ok = false;         // encoded (false: too long for QR_VIEW_MAX_VERSION)
    uint8_t     modules[QR_VIEW_BUFFER] = {};
};

// Encodes `text`, only when it changed. False if it doesn't fit.
bool qr_view_set_text(QrView* view, const char* text);

// At the cursor, in a white square `side` pixels wide, as big as whole modules
// fit. Nothing if it isn't encoded.
void qr_view_draw_in(const QrView* view, float side);

// For drawing it elsewhere (the QUICK MENU's touch_ui): its modules across
// (0: not encoded), and whether one is dark. The quiet zone is the caller's.
int32_t qr_view_size(const QrView* view);
bool    qr_view_dark(const QrView* view, int32_t x, int32_t y);
