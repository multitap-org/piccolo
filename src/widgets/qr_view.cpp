#include "qr_view.h"

#include <cmath>

#include "qrcodegen.h"
#include "retro_ui_controls.h"

static_assert(QR_VIEW_BUFFER == qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VIEW_MAX_VERSION),
              "the QR buffer size matches qrcodegen's");

bool qr_view_set_text(QrView* view, const char* text)
{
    if (view->text == text)
    {
        return view->ok;
    }
    view->text = text;
    uint8_t temp[QR_VIEW_BUFFER];
    view->ok = qrcodegen_encodeText(text, temp, view->modules, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN,
                                    QR_VIEW_MAX_VERSION, qrcodegen_Mask_AUTO, true);
    return view->ok;
}

constexpr int32_t QUIET = 4;   // modules of white around it

void qr_view_draw_in(const QrView* view, float side)
{
    if (!view->ok)
    {
        return;
    }
    int32_t size = qr_view_size(view);
    float module = std::fmax(std::floor(side / static_cast<float>(size + QUIET * 2)), 1.0f);
    float start = std::floor((side - static_cast<float>(size) * module) * 0.5f);
    retro_ui_canvas(side, side);
    retro_ui_canvas_rect(0.0f, 0.0f, side, side, 0xFFFFFFFFu);
    for (int32_t y = 0; y < size; y++)
    {
        // Runs of dark modules on a row as one rectangle each.
        int32_t x = 0;
        while (x < size)
        {
            if (!qr_view_dark(view, x, y))
            {
                x++;
                continue;
            }
            int32_t first = x;
            while (x < size && qr_view_dark(view, x, y))
            {
                x++;
            }
            retro_ui_canvas_rect(start + static_cast<float>(first) * module, start + static_cast<float>(y) * module,
                                 static_cast<float>(x - first) * module, module, 0xFF000000u);
        }
    }
}

int32_t qr_view_size(const QrView* view)
{
    return view->ok ? static_cast<int32_t>(qrcodegen_getSize(view->modules)) : 0;
}

bool qr_view_dark(const QrView* view, int32_t x, int32_t y)
{
    return view->ok && qrcodegen_getModule(view->modules, x, y);
}
