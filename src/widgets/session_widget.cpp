#include "session_widget.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "host_utf8.h"
#include "pixel_font.h"
#include "port_indicators.h"
#include "retro_ui.h"

// --- State ------------------------------------------------------------------

static void copy_name(char* out, const char* name)
{
    size_t length = host_utf8_cut(name, std::strlen(name), SESSION_WIDGET_NAME_SIZE - 1);
    std::memcpy(out, name, length);
    out[length] = '\0';
}

// Who a port shows: a remote device, before whoever plays there from here.
static void player_of(const PortsViewColumn* column, const char* remote_name, const char* here, SessionWidgetPlayer* player)
{
    for (size_t i = 0; i < column->chips.size() && !player->remote; i++)
    {
        const PortsViewChip* chip = &column->chips[i];
        if (chip->gone)
        {
            continue;
        }
        player->plays = true;
        player->remote = chip->has_ping;
        player->ping_known = chip->ping_known;
        player->ping_ms = chip->ping_ms;
    }
    if (player->plays)
    {
        copy_name(player->name, player->remote ? remote_name : here);
    }
}

void session_widget_add_player(SessionWidgetPeople* people, uint32_t port, const char* name)
{
    if (port < PORTS_VIEW_MAX_PORTS)
    {
        copy_name(people->players[port], name);
        people->playing = true;
    }
}

void session_widget_add_watcher(SessionWidgetPeople* people, const char* name)
{
    if (people->watching < SESSION_WIDGET_WATCHERS_MAX)
    {
        copy_name(people->watchers[people->watching], name);
    }
    people->watching++;
}

void session_widget_update(SessionWidget* widget, const PortsView* ports, const SessionWidgetPeople* people, const char* here,
                           uint64_t now_ms)
{
    bool remote = people->watching > 0;
    bool changed = people->watching != widget->watching;
    widget->watching = people->watching;
    for (uint32_t w = 0; w < SESSION_WIDGET_WATCHERS_MAX; w++)
    {
        changed = changed || std::strcmp(people->watchers[w], widget->watchers[w]) != 0;
        copy_name(widget->watchers[w], people->watchers[w]);
    }
    uint32_t count = 0;
    for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
    {
        SessionWidgetPlayer player;
        if (p < ports->port_count)
        {
            player_of(&ports->ports[p], people->players[p], here, &player);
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
    bool alone = count <= 1 && !people->guests;   // the owner, on another device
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
constexpr float LETTER    = static_cast<float>(PIXEL_FONT_GLYPH_HEIGHT);
constexpr float ABOVE     = static_cast<float>(PIXEL_FONT_MARK_ROWS);   // the accents' rows, over a letter
constexpr float NAME_ROOM = 96.0f;   // the port and the name: longer, cut

constexpr uint32_t WATCHER_COLOR = 0xFF5C5C5Cu;   // no theme's player has it
// In the color's top byte (retro_ui_color_set_alpha).
constexpr uint32_t SOLID_ALPHA = 0xFF000000u;
constexpr uint32_t OVER_PICTURE_ALPHA = 0xB8000000u;
constexpr uint32_t PLATE_ALPHA = 0xD0000000u;

// The first character of the name.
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

static void draw_badge(const SessionWidgetPlayer* player, uint32_t color, const char* initial, const char* words, float x,
                       float y, float words_width, bool plate, uint32_t alpha, float block)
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
    // Centered by the letters themselves, in whole blocks: a text's width ends
    // with the gap to the next letter, and its line starts with the accents' rows.
    float letters = retro_ui_layer_text_width(initial) - block;
    float initial_x = x + std::floor((badge - letters) / (2.0f * block)) * block;
    float middle = y + (std::floor((BADGE - LETTER) / 2.0f) - ABOVE) * block;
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

// One frame's drawing: where the next badge goes.
struct Flow
{
    const SessionWidgetView* view = nullptr;
    float block = 1.0f;
    bool  names = false;
    float x = 0.0f;
    float y = 0.0f;
};

// The next badge, `label` beside it (and the name, while they show).
static void place_badge(Flow* flow, const SessionWidgetPlayer* player, uint32_t color, const char* initial, const char* label)
{
    float block = flow->block;
    bool named = flow->names && player->name[0] != '\0';
    char whole[16 + SESSION_WIDGET_NAME_SIZE] = {};
    std::snprintf(whole, sizeof(whole), "%s%s%s", label, named ? " " : "", named ? player->name : "");
    char words[sizeof(whole)] = {};
    retro_ui_layer_text_fit(whole, NAME_ROOM * block, words, sizeof(words));
    float words_width = std::ceil(retro_ui_layer_text_width(words));
    if (player->remote)
    {
        words_width = std::fmax(words_width, port_indicators_ping_width(block));
    }
    float width = (BADGE + 2.0f * TEXT_GAP) * block + words_width;
    bool row = flow->view->row;
    if (row && flow->x > MARGIN_X * block && flow->x + width > flow->view->width)
    {
        flow->x = MARGIN_X * block;   // it doesn't fit beside the others: the next line
        flow->y += (BADGE + GAP) * block;
    }
    bool over_picture = !row && flow->x + width > flow->view->picture_left;
    draw_badge(player, color, initial, words, flow->x, flow->y, words_width, flow->names,
               over_picture && !flow->names ? OVER_PICTURE_ALPHA : SOLID_ALPHA, block);
    if (row)
    {
        flow->x += width + (ROW_GAP - TEXT_GAP) * block;
    }
    else
    {
        flow->y += (BADGE + GAP) * block;
    }
}

void session_widget_draw(const SessionWidget* widget, const SessionWidgetView* view, RetroUiFont* pixel_font, int32_t scale)
{
    if (!view->shown || !widget->shown)
    {
        return;
    }
    Flow flow;
    flow.view = view;
    flow.block = static_cast<float>(scale > 0 ? scale : 1);
    flow.names = widget->names;
    flow.x = MARGIN_X * flow.block;
    flow.y = view->top + MARGIN_Y * flow.block;
    retro_ui_begin_layer("##session_widget", pixel_font, scale, false);
    char initial[12] = {};   // "+" and any count
    for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
    {
        const SessionWidgetPlayer* player = &widget->players[p];
        if (player->plays)
        {
            char port[16] = {};
            std::snprintf(port, sizeof(port), view->port, p + 1);
            initial_of(player->name, initial, sizeof(initial));
            place_badge(&flow, player, retro_ui_player_color(p), initial, port);
        }
    }
    uint32_t watching = widget->watching;
    for (uint32_t w = 0; w < watching && w < SESSION_WIDGET_WATCHERS_MAX; w++)
    {
        SessionWidgetPlayer watcher;   // no port, no bars
        if (w + 1 == SESSION_WIDGET_WATCHERS_MAX && watching > SESSION_WIDGET_WATCHERS_MAX)
        {
            std::snprintf(initial, sizeof(initial), "+%u", watching - w);   // the rest, together
        }
        else
        {
            copy_name(watcher.name, widget->watchers[w]);
            initial_of(watcher.name, initial, sizeof(initial));
        }
        place_badge(&flow, &watcher, WATCHER_COLOR, initial, view->watching);
    }
    retro_ui_end_layer();
}
