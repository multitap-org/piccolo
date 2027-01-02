#include "net_caps_ui.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

static const Str CAP_LABELS[NET_CAP_COUNT] = {Str::cap_gamepad, Str::cap_stream, Str::cap_settings, Str::cap_share};

const char* net_caps_ui_label(const Localization* strings, NetCaps cap)
{
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        if (cap == (1u << i))
        {
            return piccolo_text(strings, CAP_LABELS[i]);
        }
    }
    return piccolo_text(strings, Str::cap_none);
}

void net_caps_ui_list(const Localization* strings, NetCaps caps, char* out, size_t size)
{
    size_t used = 0;
    out[0] = '\0';
    for (uint32_t i = 0; i < NET_CAP_COUNT && used < size; i++)
    {
        if ((caps & (1u << i)) == 0)
        {
            continue;
        }
        int written = std::snprintf(out + used, size - used, "%s%s", used > 0 ? ", " : "",
                                    piccolo_text(strings, CAP_LABELS[i]));
        used += written > 0 ? static_cast<size_t>(written) : 0;
    }
    if (used == 0)
    {
        std::snprintf(out, size, "%s", piccolo_text(strings, Str::cap_none));
    }
}

const char* net_caps_ui_kind(const Localization* strings, NetAppKind kind)
{
    switch (kind)
    {
    case NetAppKind::piccolo:
        return piccolo_text(strings, Str::kind_piccolo);
    case NetAppKind::piccoletto:
        return piccolo_text(strings, Str::kind_piccoletto);
    case NetAppKind::piccolino:
        return piccolo_text(strings, Str::kind_piccolino);
    }
    return piccolo_text(strings, Str::kind_piccolo);
}

void net_caps_ui_draw_chips(const Localization* strings, NetAppKind kind, bool signed_build)
{
    retro_ui_dim_text(net_caps_ui_kind(strings, kind), nullptr);
    if (!signed_build)
    {
        retro_ui_same_line();
        retro_ui_text_colored(NET_CAPS_UI_UNSIGNED_TEXT, piccolo_text(strings, Str::unsigned_build));
    }
}

bool net_caps_ui_checkboxes(const char* id, const Localization* strings, NetCaps choices, bool signed_build,
                            NetCaps* value, NetCaps* asked, NetCaps shown_caps, const char* greyed_help, uint32_t per_row)
{
    if (shown_caps == 0)
    {
        shown_caps = choices;
    }
    bool changed = false;
    retro_ui_push_id(id);
    float left = retro_ui_cursor_x();
    float half = std::floor((retro_ui_width_left() - retro_ui_item_spacing()) * 0.5f);
    uint32_t shown = 0;
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        NetCaps bit = 1u << i;
        if ((shown_caps & bit) == 0)
        {
            continue;
        }
        bool greyed = (choices & bit) == 0;
        if (shown % per_row != 0)
        {
            retro_ui_same_line_at(left + half + retro_ui_item_spacing());
        }
        bool ticked = (*value & bit) != 0;
        retro_ui_push_index(i);
        retro_ui_begin_disabled(greyed);
        bool pressed = retro_ui_check("cap", piccolo_text(strings, CAP_LABELS[i]), &ticked);
        retro_ui_end_disabled();
        if (greyed && greyed_help != nullptr)
        {
            retro_ui_disabled_item_tooltip(greyed_help);
        }
        if (pressed && !greyed)
        {
            if (!ticked)
            {
                *value &= ~bit;
                changed = true;
            }
            else if (!signed_build && (bit & (NET_CAP_SHARE | NET_CAP_SETTINGS)) != 0)
            {
                *asked = bit;   // the red question first (net_caps_ui_unsigned)
            }
            else
            {
                *value |= bit;
                changed = true;
            }
        }
        retro_ui_pop_id();
        shown++;
    }
    retro_ui_pop_id();
    return changed;
}

void net_caps_ui_unsigned_text(const Localization* strings, const char* name, NetCaps cap, char* out, size_t size)
{
    std::snprintf(out, size, "%s %s\n\n%s\n\n%s", name, piccolo_text(strings, Str::unsigned_runs),
                  piccolo_text(strings, cap == NET_CAP_SETTINGS ? Str::unsigned_settings : Str::unsigned_share),
                  piccolo_text(strings, Str::unsigned_trust));
}

NetCaps net_caps_ui_unsigned(NetCapsUnsignedAsk* ask, const Localization* strings)
{
    if (ask->cap == 0)
    {
        return 0;
    }
    char text[1024];
    net_caps_ui_unsigned_text(strings, ask->name.c_str(), ask->cap, text, sizeof(text));
    RetroUiQuestion question = {};
    question.id = "unsigned_build";
    question.title = piccolo_text(strings, Str::unsigned_build);
    question.text = text;
    question.yes = piccolo_text(strings, Str::unsigned_grant);
    question.no = piccolo_text(strings, Str::unsigned_cancel);
    question.width_share = RETRO_UI_MODAL_SHARE;
    // The theme's red twin, for this question only (Andrés: a red hue that
    // matches the theme). Escape (a pad's CANCEL) answers CANCEL.
    RetroUiPalette red;
    retro_ui_danger_palette(retro_ui_palette(), &red);
    retro_ui_push_palette(&red);
    RetroUiAnswer answer = retro_ui_question(&question, true);
    retro_ui_pop_palette();
    if (answer == RetroUiAnswer::none)
    {
        return 0;
    }
    NetCaps granted = answer == RetroUiAnswer::yes ? ask->cap : 0;
    ask->cap = 0;
    return granted;
}

// Green while it is connected or online, none otherwise.
uint32_t net_caps_ui_device_light(bool connected, int32_t online)
{
    return connected || online == 1 ? NET_LIGHT_GOOD : 0;
}

// A light: a square two thirds of the font tall, in the middle of a line
// `height` tall, then the next item on the same line.
void net_caps_ui_light(uint32_t argb, float height)
{
    float size = std::floor(retro_ui_font_size() * 2.0f / 3.0f);
    size = size < 2.0f ? 2.0f : size;
    retro_ui_canvas(size, height);
    retro_ui_canvas_rect(0.0f, std::floor((height - size) * 0.5f), size, size, argb);
    retro_ui_same_line();
}

// A question answered YES or NO, NO picked: a stray ACCEPT changes nothing.
RetroUiAnswer net_caps_ui_question(const Localization* strings, const char* id, const char* title, const char* text,
                                   bool asking)
{
    RetroUiQuestion question = {};
    question.id = id;
    question.title = title;
    question.text = text;
    question.yes = piccolo_text(strings, Str::net_forget_yes);
    question.no = piccolo_text(strings, Str::net_forget_no);
    question.width_share = RETRO_UI_MODAL_SHARE;
    question.no_first = true;
    return retro_ui_question(&question, asking);
}
