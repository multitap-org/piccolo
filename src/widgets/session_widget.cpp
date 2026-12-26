#include "session_widget.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "host_utf8.h"
#include "port_indicators.h"
#include "retro_ui.h"

// --- State ------------------------------------------------------------------

// Whose name a port gets: a remote device's before the pads here, a pad's
// before the keyboard's (which sits on port 1 beside whoever plays there).
static uint32_t chip_rank(const PortsViewChip* chip)
{
    if (chip->gone)
    {
        return 0;
    }
    if (chip->has_ping)
    {
        return 3;
    }
    return chip->adds ? 1 : 2;   // (`adds`: the keyboard)
}

static void player_of(const PortsViewColumn* column, SessionWidgetPlayer* player)
{
    *player = SessionWidgetPlayer{};
    const PortsViewChip* best = nullptr;
    uint32_t best_rank = 0;
    for (size_t i = 0; i < column->chips.size(); i++)
    {
        uint32_t rank = chip_rank(&column->chips[i]);
        if (rank > best_rank)
        {
            best = &column->chips[i];
            best_rank = rank;
        }
    }
    if (best == nullptr)
    {
        return;
    }
    player->plays = true;
    player->remote = best->has_ping;
    player->ping_known = best->ping_known;
    player->ping_ms = best->ping_ms;
    size_t length = host_utf8_cut(best->label.c_str(), best->label.size(), sizeof(player->name) - 1);
    std::memcpy(player->name, best->label.c_str(), length);
    player->name[length] = '\0';
}

void session_widget_update(SessionWidget* widget, const PortsView* ports, bool guests, uint64_t now_ms)
{
    bool remote = false;
    bool changed = false;
    uint32_t count = 0;
    for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
    {
        SessionWidgetPlayer player;
        if (p < ports->port_count)
        {
            player_of(&ports->ports[p], &player);
        }
        const SessionWidgetPlayer* before = &widget->players[p];
        changed = changed || player.plays != before->plays || player.remote != before->remote ||
                  std::strcmp(player.name, before->name) != 0;
        remote = remote || player.remote;
        count += player.plays ? 1 : 0;
        widget->players[p] = player;
    }
    if (remote && (changed || !widget->session))
    {
        widget->changed_ms = now_ms;
    }
    widget->session = remote;
    uint64_t changed_for = now_ms - widget->changed_ms;
    uint64_t asked_for = now_ms - widget->asked_ms;
    widget->asked = widget->asked_ms != 0 && asked_for < SESSION_WIDGET_NAMES_MS + SESSION_WIDGET_SMALL_MS;
    if (!widget->asked)
    {
        widget->asked_ms = 0;
    }
    bool alone = count == 1 && !guests;   // the owner, on another device
    bool stays = remote && (!alone || changed_for < SESSION_WIDGET_NAMES_MS + SESSION_WIDGET_SMALL_MS);
    widget->shown = stays || widget->asked;
    widget->names = (remote && changed_for < SESSION_WIDGET_NAMES_MS) || (widget->asked && asked_for < SESSION_WIDGET_NAMES_MS);
}

void session_widget_show(SessionWidget* widget, uint64_t now_ms)
{
    widget->asked_ms = now_ms;
}

// --- Drawing ----------------------------------------------------------------

// Retro pixels.
constexpr float MARGIN_X  = 6.0f;
constexpr float MARGIN_Y  = 8.0f;
constexpr float BADGE     = 17.0f;
constexpr float GAP       = 5.0f;    // under each other
constexpr float ROW_GAP   = 10.0f;   // side by side
constexpr float TEXT_GAP  = 4.0f;    // badge to words, and around the words on their plate
constexpr float LINE      = 7.0f;
constexpr float NAME_ROOM = 96.0f;   // a longer name is cut

constexpr uint32_t OVER_PICTURE_ALPHA = 0xB8;
constexpr uint32_t PLATE_ALPHA = 0xD0;

// The first character of the device's name.
static void initial_of(const char* name, char* out, size_t out_size)
{
    const char* end = name;
    size_t length = host_utf8_next(&end) == 0 ? 0 : static_cast<size_t>(end - name);
    if (length == 0 || length >= out_size)
    {
        std::snprintf(out, out_size, "?");
        return;
    }
    std::memcpy(out, name, length);
    out[length] = '\0';
}

// Shortens `text` until it fits, whole characters at a time.
static void cut_to(char* text, float width)
{
    size_t length = std::strlen(text);
    while (length > 0 && retro_ui_layer_text_width(text) > width)
    {
        length = host_utf8_cut(text, length, length - 1);
        text[length] = '\0';
    }
}

static void draw_player(const SessionWidgetPlayer* player, uint32_t color, const char* words, float x, float y,
                        float words_width, bool plate, uint32_t alpha, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    float badge = BADGE * block;
    float words_x = x + badge + TEXT_GAP * block;
    if (plate)
    {
        retro_ui_layer_face(x + badge, y, words_width + 2.0f * TEXT_GAP * block, badge,
                            retro_ui_color_set_alpha(palette->panel_dark, PLATE_ALPHA));
    }
    retro_ui_layer_face(x, y, badge, badge, retro_ui_color_set_alpha(color, alpha));
    char initial[8] = {};
    initial_of(player->name, initial, sizeof(initial));
    float initial_x = x + std::floor((badge - retro_ui_layer_text_width(initial)) / 2.0f);
    float middle = y + std::floor((BADGE - LINE) / 2.0f) * block;
    retro_ui_layer_text(initial_x, middle, initial, retro_ui_color_on(color));
    // On the plate as the cards' words; else white over a shadow, on the black or on the picture.
    float words_y = player->remote ? y : middle;
    if (!plate)
    {
        retro_ui_layer_text(words_x + block, words_y + block, words, 0xFF000000u);
    }
    retro_ui_layer_text(words_x, words_y, words, plate ? retro_ui_text_on(palette->panel_dark) : 0xFFFFFFFFu);
    if (player->remote)
    {
        port_indicators_draw_ping(words_x, y + badge - block, block, player->ping_known, player->ping_ms, 0xFF39435Cu);
    }
}

void session_widget_draw(const SessionWidget* widget, const SessionWidgetView* view, RetroUiFont* pixel_font, int32_t scale)
{
    if (!view->shown || !widget->shown)
    {
        return;
    }
    float block = static_cast<float>(scale > 0 ? scale : 1);
    bool names = widget->names;
    retro_ui_begin_layer("##session_widget", pixel_font, scale, false);
    float x = MARGIN_X * block;
    float y = view->top + MARGIN_Y * block;
    for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
    {
        const SessionWidgetPlayer* player = &widget->players[p];
        if (!player->plays)
        {
            continue;
        }
        char words[16 + SESSION_WIDGET_NAME_MAX] = {};
        int written = std::snprintf(words, sizeof(words), view->port, p + 1);
        if (names && written > 0 && static_cast<size_t>(written) < sizeof(words))
        {
            size_t used = static_cast<size_t>(written);
            std::snprintf(words + used, sizeof(words) - used, " %s", player->name);
            cut_to(words, NAME_ROOM * block);
        }
        float words_width = std::ceil(retro_ui_layer_text_width(words));
        if (player->remote)
        {
            words_width = std::fmax(words_width, port_indicators_ping_width(block));
        }
        float width = (BADGE + 2.0f * TEXT_GAP) * block + words_width;
        if (view->row && x > MARGIN_X * block && x + width > view->width)
        {
            x = MARGIN_X * block;   // it doesn't fit beside the others: the next line
            y += (BADGE + GAP) * block;
        }
        bool over_picture = !view->row && x + width > view->picture_left;
        draw_player(player, retro_ui_player_color(p), words, x, y, words_width, names,
                    over_picture && !names ? OVER_PICTURE_ALPHA : 0xFFu, block);
        if (view->row)
        {
            x += width + (ROW_GAP - TEXT_GAP) * block;
        }
        else
        {
            y += (BADGE + GAP) * block;
        }
    }
    retro_ui_end_layer();
}
