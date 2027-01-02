// NETPLAY's pages in the one panel (netplay_panel.h).

#include "netplay_panel.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "netplay_text.h"
#include "panel_strip.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"
#include "port_indicators.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "side_panel.h"
#include "touch_ui.h"

// Retro pixels.
constexpr float STEP = SIDE_PANEL_ROW + SIDE_PANEL_GAP;
constexpr float CARD_PAD = 5.0f;         // over and under a card's lines
constexpr float CARD_LINE_GAP = 4.0f;
constexpr float CARD_LIP = 2.0f;         // a raised card's lower edge, under its last line
constexpr float LIGHT = 5.0f;
constexpr float PART_GAP = 5.0f;         // between what shares a line
constexpr float PROGRESS_BAR = 4.0f;
constexpr int32_t QR_QUIET = 4;          // modules of white around the code

// What every page draws with.
struct PageDraw
{
    const TouchUi*            ui = nullptr;
    NetplayWindow*            window = nullptr;
    NetplayPanel*             panel = nullptr;
    const NetplayWindowState* state = nullptr;
    NetplayWindowAction*      action = nullptr;
    SidePanelFrame*           frame = nullptr;
    float x = 0.0f;
    float width = 0.0f;
    float y = 0.0f;              // where the next row goes
};

static const char* tr(const PageDraw* page, Str id)
{
    return piccolo_text(page->state->strings, id);
}

// --- Rows -------------------------------------------------------------------

// An item `height` tall. Its texts may be the caller's own buffers: the focused one's are kept for the help bar.
static bool draw_item(PageDraw* page, const char* id, float x, float width, float height, const SidePanelItem* entry)
{
    SidePanelFrame* frame = page->frame;
    NetplayPanel* panel = page->panel;
    const char* name = frame->help_name;
    const char* text = frame->help_text;
    frame->help_name = nullptr;
    bool pressed = side_panel_item(page->ui, &panel->side, frame, id, x, page->y, width, height, entry);
    if (frame->help_name == nullptr)
    {
        frame->help_name = name;
        frame->help_text = text;
        return pressed;
    }
    std::snprintf(panel->help_name, sizeof(panel->help_name), "%s", frame->help_name);
    frame->help_name = panel->help_name;
    if (frame->help_text != nullptr)
    {
        std::snprintf(panel->help_text, sizeof(panel->help_text), "%s", frame->help_text);
        frame->help_text = panel->help_text;
    }
    return pressed;
}

static bool draw_row(PageDraw* page, const char* id, const SidePanelItem* entry)
{
    bool pressed = draw_item(page, id, page->x, page->width, SIDE_PANEL_ROW, entry);
    page->y += STEP;
    return pressed;
}

// A page's first row has the focus, unless one of its own pages was just left: then the row that opens it.
static bool takes_focus(const PageDraw* page, NetplayPage opens, bool first)
{
    return page->panel->from == NetplayPage::none ? first : page->panel->from == opens;
}

// A row that opens a page; with a value, as any row of the panel that has one.
static void draw_page_row(PageDraw* page, const char* id, NetplayPage opens, Str label, const char* value, const char* help, bool first)
{
    SidePanelItem entry;
    entry.label = tr(page, label);
    entry.help = help;
    entry.value = value;
    entry.value_beside = true;
    entry.opens = value == nullptr;
    entry.focus_now = takes_focus(page, opens, first);
    if (draw_row(page, id, &entry))
    {
        netplay_panel_show(page->panel, opens);
    }
}

// The same with its value on a second line: a game's name is long.
static void draw_tall_page_row(PageDraw* page, const char* id, NetplayPage opens, Str label, const char* value, const char* help, bool first)
{
    SidePanelItem entry;
    entry.label = tr(page, label);
    entry.help = help;
    entry.value = value;
    entry.focus_now = takes_focus(page, opens, first);
    bool pressed = draw_item(page, id, page->x, page->width, SIDE_PANEL_VALUE_ROW, &entry);
    page->y += SIDE_PANEL_VALUE_ROW + SIDE_PANEL_GAP;
    if (pressed)
    {
        netplay_panel_show(page->panel, opens);
    }
}

static bool draw_button(PageDraw* page, const char* id, const char* label, const char* help, bool enabled, bool first, TouchButton style)
{
    SidePanelItem entry;
    entry.label = label;
    entry.help = help;
    entry.enabled = enabled;
    entry.centered = true;
    entry.style = style;
    entry.focus_now = first && page->panel->from == NetplayPage::none;
    return draw_row(page, id, &entry);
}

// One value of a list: the page above comes back when it's chosen.
static bool draw_value(PageDraw* page, uint32_t index, const char* label, const char* help, bool enabled, bool current)
{
    char id[16];
    std::snprintf(id, sizeof(id), "##value%u", index);
    SidePanelItem entry;
    entry.label = label;
    entry.help = help;
    entry.enabled = enabled;
    entry.chosen = current;
    entry.focus_now = current;
    if (!draw_row(page, id, &entry))
    {
        return false;
    }
    netplay_panel_back(page->panel);
    return true;
}

static float line_height(const PageDraw* page)
{
    return touch_ui_text_height(page->ui, TouchText::normal) + CARD_LINE_GAP;
}

static void draw_text(PageDraw* page, const char* text, uint32_t color)
{
    float height = touch_ui_text_wrapped(page->ui, page->x, page->y, page->width, text, color, TouchText::normal);
    page->y += height + CARD_LINE_GAP + SIDE_PANEL_GAP;
}

// A group's title, with what it is about at its right.
static void draw_title(PageDraw* page, const char* title, const char* side)
{
    const RetroUiPalette* palette = &page->ui->palette;
    page->y += SIDE_PANEL_GAP;
    float used = touch_ui_text(page->ui, page->x, page->y, title, palette->highlight, TouchText::normal) + SIDE_PANEL_MARGIN;
    float room = page->width - used;
    float width = touch_ui_text_width(page->ui, side, TouchText::normal);
    width = width < room ? width : room;
    touch_ui_text_fit(page->ui, page->x + page->width - width, page->y, width, side, palette->text_disabled, TouchText::normal);
    page->y += line_height(page);
}

// --- Cards ------------------------------------------------------------------

constexpr uint32_t CARD_LINES = 3;

// A device or a room: its name with a light and the ping, and up to CARD_LINES lines under it.
struct Card
{
    const char* name = "";
    const char* lines[CARD_LINES] = {};  // nullptr: none
    const char* help = nullptr;
    bool        enabled = true;
    bool        opens = false;
    bool        focus = false;
    bool        has_light = false;
    bool        lit = false;
    bool        asks = false;            // a device that wants to join: it stands out
    bool        has_ping = false;
    bool        ping_known = false;
    uint32_t    ping_ms = 0;
};

// The bars and the milliseconds, ending at `right`. Returns where they start.
static float draw_ping(const PageDraw* page, const Card* card, float right, float y, uint32_t color)
{
    const TouchUi* ui = page->ui;
    float scale = static_cast<float>(ui->scale);
    char text[32] = "--";
    if (card->ping_known)
    {
        std::snprintf(text, sizeof(text), tr(page, Str::rooms_ms), static_cast<unsigned>(card->ping_ms));
    }
    float at = right - touch_ui_text_width(ui, text, TouchText::normal);
    touch_ui_text(ui, at, y, text, color, TouchText::normal);
    float bars = port_indicators_ping_width(1.0f);
    at -= bars + PART_GAP;
    float bottom = y + touch_ui_text_height(ui, TouchText::normal);
    port_indicators_draw_ping(std::floor(at * scale), std::floor(bottom * scale), scale, card->ping_known, card->ping_ms,
                              ui->palette.panel_dark);
    return at - PART_GAP;
}

static bool draw_card(PageDraw* page, const char* id, const Card* card)
{
    const TouchUi* ui = page->ui;
    const RetroUiPalette* palette = &ui->palette;
    float line = line_height(page);
    uint32_t lines = 1;
    for (uint32_t i = 0; i < CARD_LINES; i++)
    {
        lines += card->lines[i] != nullptr ? 1u : 0u;
    }
    float height = std::ceil(2.0f * CARD_PAD + static_cast<float>(lines) * line - CARD_LINE_GAP + CARD_LIP);
    SidePanelItem entry;
    entry.name = card->name;
    entry.help = card->help;
    entry.enabled = card->enabled;
    entry.opens = card->opens;
    entry.focus_now = card->focus;
    bool pressed = draw_item(page, id, page->x, page->width, height, &entry);
    if (card->asks)
    {
        touch_ui_outline(ui, page->x, page->y, page->width, height, 1.0f, palette->lit);
    }
    uint32_t color = card->enabled ? retro_ui_rest_text(palette, page->frame->item_active) : palette->text_disabled;
    float left = page->x + SIDE_PANEL_TEXT_INSET;
    float right = page->x + page->width - SIDE_PANEL_TEXT_INSET;
    if (card->opens)
    {
        right -= touch_ui_text_width(ui, PIXEL_FONT_UTF8_ARROW_RIGHT, TouchText::normal) + PART_GAP;
    }
    float y = page->y + CARD_PAD;
    float name_right = card->has_ping ? draw_ping(page, card, right, y, color) : right;
    float name_x = left;
    if (card->has_light)
    {
        float light_y = y + std::floor((touch_ui_text_height(ui, TouchText::normal) - LIGHT) * 0.5f);
        touch_ui_rect(ui, left, light_y, LIGHT, LIGHT, card->lit ? PORT_LED_ON : palette->panel_dark);
        name_x += LIGHT + PART_GAP;
    }
    touch_ui_text_fit(ui, name_x, y, name_right - name_x, card->name, color, TouchText::normal);
    for (uint32_t i = 0; i < CARD_LINES; i++)
    {
        if (card->lines[i] != nullptr)
        {
            y += line;
            touch_ui_text_fit(ui, left, y, right - left, card->lines[i], color, TouchText::normal);
        }
    }
    page->y += height + SIDE_PANEL_GAP;
    return pressed;
}

// --- HOST THIS GAME ---------------------------------------------------------

// PLAYERS and SPECTATORS, a STREAM room's seats: kept for CREATE ROOM, taken at once by a live one.
static void draw_stream_seats(PageDraw* page, bool first)
{
    const GuestSession* session = page->state->session;
    constexpr uint32_t ROWS = 2;
    const char* ids[ROWS] = {"##players", "##spectators"};
    const Str labels[ROWS] = {Str::guests_players, Str::guests_spectators};
    const Str helps[ROWS] = {Str::netplay_players_help, Str::netplay_spectators_help};
    int32_t counts[ROWS] = {session->players, session->spectators};
    for (uint32_t i = 0; i < ROWS; i++)
    {
        char number[16] = {};
        std::snprintf(number, sizeof(number), "%d", static_cast<int>(counts[i]));
        SidePanelItem entry;
        entry.label = tr(page, labels[i]);
        entry.help = tr(page, helps[i]);
        entry.value = number;
        entry.focus_now = first && i == 0;
        int32_t step = side_panel_stepper(page->ui, &page->panel->side, page->frame, ids[i], page->x, page->y, page->width, &entry);
        page->y += STEP;
        if (step != 0)
        {
            counts[i] += step;
            page->action->hosted.seats_changed = true;
            page->action->hosted.players = counts[0];
            page->action->hosted.spectators = counts[1];
        }
    }
}

static void draw_host(PageDraw* page)
{
    const NetplayWindowState* state = page->state;
    const GuestSession* session = state->session;
    char running[320] = {};
    netplay_join_texts(state->running_game, running, sizeof(running));
    netplay_join_texts(state->running_core, running, sizeof(running));
    draw_text(page, running, page->ui->palette.text_disabled);
    GuestSessionMode mode = netplay_room_mode(session, &state->room);
    char help[512] = {};
    netplay_room_mode_help(session, &state->room, mode, help, sizeof(help));
    draw_page_row(page, "##mode", NetplayPage::mode, Str::guests_mode, tr(page, netplay_room_mode_name(mode)), help, true);
    if (!netplay_room_has_seats(session, &state->room))
    {
        draw_stream_seats(page, false);
    }
    bool listed = session->want_public;
    draw_page_row(page, "##room", NetplayPage::place, Str::guests_room, tr(page, netplay_room_place_name(listed)),
                  tr(page, netplay_room_place_help(session, &state->room, listed)), false);
    NetplayCreateButton create;
    netplay_create_button(state, &create);
    if (draw_button(page, "##create", create.label, create.help, create.enabled, false, TouchButton::primary))
    {
        page->action->hosted.press = create.press;
    }
}

static void draw_modes(PageDraw* page)
{
    const NetplayWindowState* state = page->state;
    GuestSessionMode now = netplay_room_mode(state->session, &state->room);
    for (uint32_t i = 0; i < NETPLAY_ROOM_MODES; i++)
    {
        GuestSessionMode mode = NETPLAY_ROOM_MODE_ORDER[i];
        char help[512] = {};
        netplay_room_mode_help(state->session, &state->room, mode, help, sizeof(help));
        bool offered = netplay_room_mode_offered(state->session, &state->room, mode);
        if (draw_value(page, i, tr(page, netplay_room_mode_name(mode)), help, offered, mode == now))
        {
            page->action->hosted.mode_changed = true;
            page->action->hosted.mode = mode;
        }
    }
}

static void draw_places(PageDraw* page)
{
    const NetplayWindowState* state = page->state;
    for (uint32_t i = 0; i < 2; i++)
    {
        bool listed = i == 1;
        const char* help = tr(page, netplay_room_place_help(state->session, &state->room, listed));
        if (draw_value(page, i, tr(page, netplay_room_place_name(listed)), help, true, state->session->want_public == listed))
        {
            page->action->hosted.public_changed = true;
            page->action->hosted.is_public = listed;
        }
    }
}

// --- YOUR ROOM --------------------------------------------------------------

// A device asking to join, and what to answer.
static void draw_ask(PageDraw* page, const NetplayRoomAsk* ask)
{
    char says[256] = {};
    char help[256] = {};
    netplay_ask_text(page->state, ask, says, sizeof(says));
    std::snprintf(help, sizeof(help), tr(page, Str::guests_ask_accept_tip), ask->name);
    Card card;
    card.name = ask->name;
    card.lines[0] = says;
    card.asks = true;
    card.has_ping = true;
    card.ping_known = ask->ping_known;
    card.ping_ms = ask->round_trip_ms;
    char id[24];
    std::snprintf(id, sizeof(id), "##ask%u", ask->peer);
    draw_card(page, id, &card);
    float half = std::floor((page->width - SIDE_PANEL_GAP) * 0.5f);
    SidePanelItem accept;
    accept.label = tr(page, Str::guests_ask_accept);
    accept.help = help;
    accept.centered = true;
    accept.style = TouchButton::primary;
    SidePanelItem refuse;
    refuse.label = tr(page, Str::guests_ask_refuse);
    refuse.help = tr(page, Str::guests_ask_refuse_tip);
    refuse.centered = true;
    std::snprintf(id, sizeof(id), "##accept%u", ask->peer);
    bool accepted = draw_item(page, id, page->x, half, SIDE_PANEL_ROW, &accept);
    std::snprintf(id, sizeof(id), "##refuse%u", ask->peer);
    bool refused = draw_item(page, id, page->x + page->width - half, half, SIDE_PANEL_ROW, &refuse);
    page->y += STEP;
    if (accepted || refused)
    {
        netplay_room_action_answer(&page->action->hosted, accepted, ask->peer, ask->key);
    }
}

// "GBA 2 · PLAYING"; `seat` NETPLAY_ROOM_SEAT_NAMES: what it does alone (a STREAM room has no seats with a name).
static void seat_line(const PageDraw* page, uint32_t seat, const char* doing, char* out, size_t out_size)
{
    out[0] = '\0';
    if (seat < NETPLAY_ROOM_SEAT_NAMES)
    {
        netplay_room_seat_name(&page->state->room, seat, out, out_size);
    }
    netplay_join_texts(doing, out, out_size);
}

static void fill_guest_card(PageDraw* page, const NetplayRoomGuest* guest, uint32_t seat, char* line, size_t line_size, Card* card)
{
    char doing[64] = {};
    netplay_guest_text(page->state, guest, doing, sizeof(doing));
    seat_line(page, seat, doing, line, line_size);
    card->name = guest->name;
    card->lines[0] = line;
    card->has_light = true;
    card->lit = guest->netplay_ready || guest->port != INPUT_NO_PORT;
    card->has_ping = true;
    card->ping_known = guest->ping_known;
    card->ping_ms = guest->round_trip_ms;
    if (guest->netplay_unverified)
    {
        card->help = tr(page, Str::guests_link_unverified_tip);
    }
}

static void draw_guest(PageDraw* page, uint32_t peer, uint32_t seat)
{
    const NetplayRoomGuest* guest = &page->state->room.guests[peer];
    char line[128] = {};
    Card card;
    card.help = tr(page, Str::netplay_player_help);
    fill_guest_card(page, guest, seat, line, sizeof(line), &card);
    card.opens = true;
    card.focus = page->panel->from == NetplayPage::player && page->panel->peer == peer;
    char id[24];
    std::snprintf(id, sizeof(id), "##guest%u", peer);
    if (draw_card(page, id, &card))
    {
        netplay_panel_show_player(page->panel, peer, guest->key);
    }
}

// This device's own, with the name its guests see.
static void draw_our_seat(PageDraw* page, uint32_t seat)
{
    char line[128] = {};
    seat_line(page, seat, tr(page, Str::guests_this_device), line, sizeof(line));
    Card card;
    card.name = page->state->room.our_name;
    card.lines[0] = line;
    card.has_light = true;
    card.lit = true;
    draw_card(page, "##ours", &card);
}

static void draw_free_seat(PageDraw* page, uint32_t seat)
{
    char line[64] = {};
    seat_line(page, seat, "", line, sizeof(line));
    Card card;
    card.name = tr(page, Str::guests_seat_free);
    card.lines[0] = line;
    card.enabled = false;
    card.has_light = true;
    char id[24];
    std::snprintf(id, sizeof(id), "##free%u", seat);
    draw_card(page, id, &card);
}

static void draw_players(PageDraw* page, bool seats)
{
    const NetplayRoomState* room = &page->state->room;
    draw_our_seat(page, seats ? 0 : NETPLAY_ROOM_SEAT_NAMES);
    for (uint32_t i = 1; seats && i <= room->room_seats; i++)
    {
        uint32_t peer = netplay_guest_in_seat(room, i);
        if (peer < NET_MAX_PEERS)
        {
            draw_guest(page, peer, i);
        }
        else
        {
            draw_free_seat(page, i);
        }
    }
    bool any = false;
    for (uint32_t peer = 0; !seats && peer < NET_MAX_PEERS; peer++)
    {
        if (room->guests[peer].present)
        {
            any = true;
            draw_guest(page, peer, NETPLAY_ROOM_SEAT_NAMES);
        }
    }
    if (!seats && !any && room->ask_count == 0)
    {
        draw_text(page, tr(page, Str::guests_none), page->ui->palette.text_disabled);
    }
}

static void draw_our_room(PageDraw* page)
{
    const NetplayWindowState* state = page->state;
    const GuestSession* session = state->session;
    bool seats = netplay_room_has_seats(session, &state->room);
    NetplayLinkButton link;
    netplay_link_button(state, &link);
    if (draw_button(page, "##link", link.label, link.help, link.enabled, true, TouchButton::primary))
    {
        netplay_link_pressed(state, &page->action->hosted);
    }
    bool has_link = netplay_room_has_link(session);
    SidePanelItem qr;
    qr.label = tr(page, Str::guests_show_qr);
    qr.help = has_link ? tr(page, Str::guests_show_qr_help) : link.help;
    qr.enabled = has_link;
    qr.centered = true;
    qr.focus_now = takes_focus(page, NetplayPage::qr, false);
    if (draw_row(page, "##qr", &qr))
    {
        netplay_panel_show(page->panel, NetplayPage::qr);
    }
    char listed[128] = {};
    char side[192] = {};
    netplay_room_listed(session, &state->room, listed, sizeof(listed));
    netplay_join_texts(tr(page, netplay_room_mode_name(netplay_room_mode(session, &state->room))), side, sizeof(side));
    netplay_join_texts(listed, side, sizeof(side));
    draw_title(page, tr(page, Str::guests_players), side);
    for (uint32_t i = 0; i < state->room.ask_count; i++)
    {
        draw_ask(page, &state->room.asks[i]);
    }
    draw_players(page, seats);
    if (state->room.failures > 0)
    {
        char line[128] = {};
        std::snprintf(line, sizeof(line), "%s %u", tr(page, Str::guests_failures), static_cast<unsigned>(state->room.failures));
        draw_text(page, line, page->ui->palette.text_disabled);
    }
    if (!seats)
    {
        char value[64] = {};
        std::snprintf(value, sizeof(value), tr(page, session->players == 1 ? Str::netplay_one_player : Str::netplay_many_players),
                      static_cast<int>(session->players));
        draw_page_row(page, "##seats", NetplayPage::seats, Str::rooms_seats, value, tr(page, Str::netplay_seats_help), false);
    }
    if (draw_button(page, "##close", tr(page, Str::guests_end), tr(page, Str::guests_end_help), true, false, TouchButton::ghost))
    {
        page->action->hosted.press = NetplayRoomPress::close;
    }
}

// KICK and BAN, out of the list: not pressed by accident.
static void draw_player(PageDraw* page)
{
    const NetplayRoomGuest* guest = netplay_panel_guest(page->panel, &page->state->room);
    if (guest == nullptr)
    {
        netplay_panel_back(page->panel);   // it left
        return;
    }
    bool seats = netplay_room_has_seats(page->state->session, &page->state->room);
    char line[128] = {};
    Card card;
    fill_guest_card(page, guest, seats ? guest->netplay_seat : NETPLAY_ROOM_SEAT_NAMES, line, sizeof(line), &card);
    draw_card(page, "##who", &card);
    bool kick = draw_button(page, "##kick", tr(page, Str::guests_kick), tr(page, Str::guests_kick_tip), true, true, TouchButton::normal);
    bool ban = draw_button(page, "##ban", tr(page, Str::guests_ban), tr(page, Str::guests_ban_tip), true, false, TouchButton::normal);
    if (kick || ban)
    {
        netplay_room_action_guest(&page->action->hosted, ban, page->panel->peer, guest->key);
        netplay_panel_back(page->panel);
    }
}

// The link as a QR, as big as the page lets its modules be whole pixels. It goes with the link.
static void draw_qr(PageDraw* page)
{
    const TouchUi* ui = page->ui;
    QrView* qr = &page->window->qr;
    if (!netplay_room_has_link(page->state->session) || !qr_view_set_text(qr, page->state->session->link_text))
    {
        netplay_panel_back(page->panel);
        return;
    }
    const char* text = tr(page, Str::guests_qr_help);
    float text_height = touch_ui_text_wrapped_height(ui, page->width, text, TouchText::normal) + SIDE_PANEL_MARGIN;
    float room = page->frame->list_bottom - page->frame->list_top - text_height;
    room = room < page->width ? room : page->width;
    int32_t size = qr_view_size(qr);
    float across = static_cast<float>(size + 2 * QR_QUIET);
    float scale = static_cast<float>(ui->scale);
    float module = std::floor(room * scale / across);          // window pixels
    module = (module < 1.0f ? 1.0f : module) / scale;
    float side = across * module;
    float left = page->x + std::floor((page->width - side) * 0.5f);
    touch_ui_rect(ui, left, page->y, side, side, 0xFFFFFFFFu);
    for (int32_t y = 0; y < size; y++)
    {
        for (int32_t x = 0; x < size; x++)
        {
            if (qr_view_dark(qr, x, y))
            {
                touch_ui_rect(ui, left + static_cast<float>(x + QR_QUIET) * module, page->y + static_cast<float>(y + QR_QUIET) * module,
                              module, module, 0xFF000000u);
            }
        }
    }
    page->y += side + SIDE_PANEL_MARGIN;
    draw_text(page, text, ui->palette.text);
}

// --- JOIN A ROOM ------------------------------------------------------------

static void draw_room(PageDraw* page, const GameRoom* room)
{
    bool open = game_room_open(room);
    char help[768] = {};
    netplay_rooms_help(room, page->state, help, sizeof(help));
    char seats[32] = {};
    std::snprintf(seats, sizeof(seats), tr(page, Str::rooms_free), static_cast<int>(room->seats_free));
    char line[192] = {};
    netplay_join_texts(tr(page, netplay_room_wire_mode_name(room->mode)), line, sizeof(line));
    netplay_join_texts(open ? seats : tr(page, Str::guests_full), line, sizeof(line));
    Card card;
    card.name = room->host[0] != '\0' ? room->host : "?";
    card.lines[0] = room->game.name[0] != '\0' ? room->game.name : "?";
    card.lines[1] = line;
    if (open && room->status != GameRoomStatus::ready)
    {
        card.lines[2] = tr(page, netplay_rooms_status_name(room->status));   // (beside the seats it was cut upright)
    }
    card.help = help;
    card.enabled = open;
    card.has_ping = true;
    card.ping_known = room->ping == NetPingResult::measured;
    card.ping_ms = room->ping_ms;
    char id[32];
    std::snprintf(id, sizeof(id), "##room%u", static_cast<unsigned>(game_room_row_id(room)));
    if (draw_card(page, id, &card))
    {
        page->action->press = NetplayWindowPress::pick_room;
        page->action->room = *room;
    }
}

static void draw_room_group(PageDraw* page, GameRoomPlace place)
{
    const NetplayWindowState* state = page->state;
    draw_title(page, tr(page, netplay_rooms_group_name(place)), "");
    bool any = false;
    for (size_t i = 0; i < state->rooms->size(); i++)
    {
        const GameRoom* room = &(*state->rooms)[i];
        if (room->place == place && game_rooms_pass(&page->window->filter, room))
        {
            any = true;
            draw_room(page, room);
        }
    }
    if (!any)
    {
        draw_text(page, tr(page, netplay_rooms_group_empty(state, place)), page->ui->palette.text_disabled);
    }
}

static void draw_rooms(PageDraw* page)
{
    if (!page->state->rooms_offered)
    {
        draw_text(page, tr(page, netplay_rooms_not_offered(page->state)), page->ui->palette.text);
        return;
    }
    char shown[256] = {};
    netplay_filter_text(&page->window->filter, page->state, shown, sizeof(shown));
    draw_tall_page_row(page, "##filter", NetplayPage::filter, Str::rooms_filter, shown, tr(page, Str::rooms_filter_help), true);
    draw_room_group(page, GameRoomPlace::beacon);
    draw_room_group(page, GameRoomPlace::local);
    page->y += SIDE_PANEL_GAP;
    if (draw_button(page, "##refresh", tr(page, Str::rooms_refresh), tr(page, Str::rooms_refresh_help), true, false, TouchButton::normal))
    {
        page->action->press = NetplayWindowPress::refresh;
    }
}

static uint32_t filter_ping_index(const GameRoomFilter* filter)
{
    for (uint32_t i = 0; i < GAME_ROOM_PINGS; i++)
    {
        if (GAME_ROOM_PING_MS[i] == filter->ping_ms)
        {
            return i;
        }
    }
    return 0;
}

static void draw_filter(PageDraw* page)
{
    const GameRoomFilter* filter = &page->window->filter;
    const char* help = tr(page, Str::rooms_filter_help);
    char ping[32] = {};
    netplay_filter_ping_text(page->state, filter_ping_index(filter), ping, sizeof(ping));
    draw_tall_page_row(page, "##game", NetplayPage::filter_game, Str::guests_game,
                       filter->game.empty() ? tr(page, Str::rooms_all_games) : filter->game.c_str(), help, true);
    draw_tall_page_row(page, "##core", NetplayPage::filter_core, Str::rooms_core,
                       filter->core.empty() ? tr(page, Str::rooms_all_cores) : filter->core.c_str(), help, false);
    Str mode = filter->by_mode ? netplay_room_wire_mode_name(filter->mode) : Str::rooms_all_modes;
    draw_page_row(page, "##mode", NetplayPage::filter_mode, Str::guests_mode, tr(page, mode), help, false);
    draw_page_row(page, "##ping", NetplayPage::filter_ping, Str::rooms_ping, ping, help, false);
}

// GAME or CORE: `all`, then what the rooms have.
static void draw_filter_names(PageDraw* page, Str all, const std::vector<std::string>* names, std::string* chosen)
{
    if (draw_value(page, 0, tr(page, all), nullptr, true, chosen->empty()))
    {
        chosen->clear();
    }
    for (size_t i = 0; i < names->size(); i++)
    {
        const std::string* name = &(*names)[i];
        if (draw_value(page, static_cast<uint32_t>(i + 1), name->c_str(), nullptr, true, *chosen == *name))
        {
            *chosen = *name;
        }
    }
}

static void draw_filter_modes(PageDraw* page)
{
    GameRoomFilter* filter = &page->window->filter;
    if (draw_value(page, 0, tr(page, Str::rooms_all_modes), nullptr, true, !filter->by_mode))
    {
        filter->by_mode = false;
    }
    for (uint32_t i = 0; i < NETPLAY_FILTER_MODES; i++)
    {
        NetGuestNetplayMode mode = NETPLAY_FILTER_MODE_ORDER[i];
        bool current = filter->by_mode && filter->mode == mode;
        if (draw_value(page, i + 1, tr(page, netplay_room_wire_mode_name(mode)), tr(page, netplay_room_wire_mode_text(mode)), true, current))
        {
            filter->by_mode = true;
            filter->mode = mode;
        }
    }
}

static void draw_filter_pings(PageDraw* page)
{
    GameRoomFilter* filter = &page->window->filter;
    uint32_t now = filter_ping_index(filter);
    for (uint32_t i = 0; i < GAME_ROOM_PINGS; i++)
    {
        char label[32] = {};
        netplay_filter_ping_text(page->state, i, label, sizeof(label));
        if (draw_value(page, i, label, nullptr, true, i == now))
        {
            filter->ping_ms = GAME_ROOM_PING_MS[i];
        }
    }
}

// --- Somebody else's room ---------------------------------------------------

// A step: where it stands and, while it has a button, a press on it is that
// button's (so the game can be changed after it was picked).
static void draw_step(PageDraw* page, const NetplayJoinStep* step)
{
    const TouchUi* ui = page->ui;
    const RetroUiPalette* palette = &ui->palette;
    float inside = page->width - 2.0f * SIDE_PANEL_TEXT_INSET;
    float line = line_height(page);
    float text = touch_ui_text_wrapped_height(ui, inside, step->text, TouchText::normal);
    float note = step->note != nullptr ? touch_ui_text_wrapped_height(ui, inside, step->note, TouchText::normal) + CARD_LINE_GAP : 0.0f;
    float bar = step->progress >= 0.0f ? PROGRESS_BAR + CARD_LINE_GAP : 0.0f;
    float height = std::ceil(2.0f * CARD_PAD + line + text + note + bar + CARD_LIP);
    bool acts = step->button != nullptr && step->button_enabled;
    SidePanelItem entry;
    entry.name = step->title;
    entry.help = step->button != nullptr ? step->button_help : step->text;
    entry.face = palette->field_face;
    char id[16];
    std::snprintf(id, sizeof(id), "##step%u", step->number);
    bool pressed = draw_item(page, id, page->x, page->width, height, &entry);
    uint32_t title_color = retro_ui_text_on(palette->field_face);
    uint32_t text_color = step->done ? palette->field_text : palette->text_disabled;
    float left = page->x + SIDE_PANEL_TEXT_INSET;
    float y = page->y + CARD_PAD;
    char number[16] = {};
    std::snprintf(number, sizeof(number), "%u", step->number);
    float x = left + touch_ui_text(ui, left, y, number, title_color, TouchText::normal) + PART_GAP;
    float light_y = y + std::floor((touch_ui_text_height(ui, TouchText::normal) - LIGHT) * 0.5f);
    touch_ui_rect(ui, x, light_y, LIGHT, LIGHT, step->done ? PORT_LED_ON : palette->panel_dark);
    touch_ui_text(ui, x + LIGHT + PART_GAP, y, step->title, title_color, TouchText::normal);
    y += line;
    touch_ui_text_wrapped(ui, left, y, inside, step->text, text_color, TouchText::normal);
    y += text + CARD_LINE_GAP;
    if (step->note != nullptr)
    {
        touch_ui_text_wrapped(ui, left, y, inside, step->note, palette->text_disabled, TouchText::normal);
        y += note;
    }
    if (step->progress >= 0.0f)
    {
        touch_ui_rect(ui, left, y, inside, PROGRESS_BAR, palette->panel_dark);
        touch_ui_rect(ui, left, y, std::floor(inside * step->progress), PROGRESS_BAR, palette->highlight);
    }
    page->y += height + SIDE_PANEL_GAP;
    if (pressed && acts)
    {
        page->action->press = step->press;
    }
}

// Under the steps, the button of the one whose turn it is, and UPDATE while the
// core is here in another version: the join goes on with it or without it.
static void draw_joining(PageDraw* page)
{
    const NetplayWindowState* state = page->state;
    NetplayPanel* panel = page->panel;
    NetplayJoinFocus turn = netplay_join_focus(&state->join);
    if (turn != panel->join_focus)
    {
        panel->join_focus = turn;
        panel->side.focus_first = true;   // the button that had the focus is gone
    }
    char room[384] = {};
    netplay_joining_room(state, room, sizeof(room));
    if (room[0] != '\0')
    {
        draw_text(page, room, page->ui->palette.text_disabled);
    }
    NetplayJoinStep steps[NETPLAY_JOIN_STEPS];
    uint32_t count = netplay_join_steps(state, steps);
    for (uint32_t i = 0; i < count; i++)
    {
        draw_step(page, &steps[i]);
    }
    char line[256] = {};
    netplay_joining_line(state, line, sizeof(line));
    if (line[0] != '\0')
    {
        draw_text(page, line, page->ui->palette.text);
    }
    for (uint32_t i = 0; i < count; i++)
    {
        const NetplayJoinStep* step = &steps[i];
        if (step->focus == turn && step->button != nullptr &&
            draw_button(page, "##step_button", step->button, step->button_help, step->button_enabled, true, TouchButton::primary))
        {
            page->action->press = step->press;
        }
    }
    if (turn == NetplayJoinFocus::join)
    {
        char help[256] = {};
        netplay_join_help(state, help, sizeof(help));
        if (draw_button(page, "##join", tr(page, Str::rooms_join), help, true, true, TouchButton::primary))
        {
            page->action->press = NetplayWindowPress::join;
        }
    }
    for (uint32_t i = 0; i < count; i++)
    {
        const NetplayJoinStep* step = &steps[i];
        if (step->focus == NetplayJoinFocus::core && state->join.core_here && step->button != nullptr &&
            draw_button(page, "##update", step->button, step->button_help, step->button_enabled, false, TouchButton::normal))
        {
            page->action->press = step->press;
        }
    }
    if (draw_button(page, "##cancel", tr(page, Str::join_cancel), tr(page, Str::join_cancel_help), true, turn == NetplayJoinFocus::none,
                    TouchButton::ghost))
    {
        page->action->press = NetplayWindowPress::cancel;
    }
}

static void draw_their_room(PageDraw* page)
{
    const NetplayGuestState* guest = &page->state->guest;
    draw_title(page, tr(page, Str::guests_players), tr(page, netplay_room_wire_mode_name(guest->room.mode)));
    for (uint32_t i = 0; i <= guest->room.seats; i++)
    {
        NetplayTheirSeat seat;
        netplay_their_seat(page->state, i, &seat);
        if (seat.name == nullptr)
        {
            draw_free_seat(page, i);
            continue;
        }
        char line[128] = {};
        seat_line(page, i, seat.doing, line, sizeof(line));
        Card card;
        card.name = seat.name[0] != '\0' ? seat.name : "?";
        card.lines[0] = line;
        card.has_light = true;
        card.lit = seat.lit;
        card.has_ping = seat.has_ping;
        card.ping_known = guest->ping_known;
        card.ping_ms = guest->round_trip_ms;
        char id[24];
        std::snprintf(id, sizeof(id), "##seat%u", i);
        draw_card(page, id, &card);
    }
    if (draw_button(page, "##leave", tr(page, Str::guest_room_leave), tr(page, Str::guest_room_leave_help), true, true, TouchButton::ghost))
    {
        page->action->press = NetplayWindowPress::leave;
    }
}

// --- The panel --------------------------------------------------------------

static void page_title(const NetplayPanel* panel, const NetplayWindowState* state, char* out, size_t out_size)
{
    Str title = Str::guests_title;
    switch (panel->page)
    {
    case NetplayPage::host:
        title = Str::guests_host_game;
        break;
    case NetplayPage::mode:
    case NetplayPage::filter_mode:
        title = Str::guests_mode;
        break;
    case NetplayPage::place:
        title = Str::guests_room;
        break;
    case NetplayPage::rooms:
        title = Str::netplay_join_a_room;
        break;
    case NetplayPage::filter:
        title = Str::rooms_filter;
        break;
    case NetplayPage::filter_game:
        title = Str::guests_game;
        break;
    case NetplayPage::filter_core:
        title = Str::rooms_core;
        break;
    case NetplayPage::filter_ping:
        title = Str::rooms_ping;
        break;
    case NetplayPage::our_room:
        title = Str::guests_your_room;
        break;
    case NetplayPage::qr:
        title = Str::guests_invite;
        break;
    case NetplayPage::seats:
        title = Str::rooms_seats;
        break;
    case NetplayPage::joining:
        netplay_host_title(state, Str::guest_room_title, Str::join_title_unknown, state->join.host, out, out_size);
        return;
    case NetplayPage::their_room:
        netplay_host_title(state, Str::guest_room_title, Str::guests_room, state->guest.host, out, out_size);
        return;
    case NetplayPage::player:
    {
        const NetplayRoomGuest* guest = netplay_panel_guest(panel, &state->room);
        std::snprintf(out, out_size, "%s", guest != nullptr ? guest->name : "");
        return;
    }
    case NetplayPage::none:
        break;
    }
    std::snprintf(out, out_size, "%s", piccolo_text(state->strings, title));
}

static void draw_page(PageDraw* page)
{
    NetplayWindow* window = page->window;
    switch (page->panel->page)
    {
    case NetplayPage::host:
        draw_host(page);
        break;
    case NetplayPage::mode:
        draw_modes(page);
        break;
    case NetplayPage::place:
        draw_places(page);
        break;
    case NetplayPage::rooms:
        draw_rooms(page);
        break;
    case NetplayPage::filter:
        draw_filter(page);
        break;
    case NetplayPage::filter_game:
        netplay_filter_names(window, page->state);
        draw_filter_names(page, Str::rooms_all_games, &window->titles, &window->filter.game);
        netplay_filter_follow_game(&window->filter, page->state);
        break;
    case NetplayPage::filter_core:
        netplay_filter_names(window, page->state);
        draw_filter_names(page, Str::rooms_all_cores, &window->cores, &window->filter.core);
        break;
    case NetplayPage::filter_mode:
        draw_filter_modes(page);
        break;
    case NetplayPage::filter_ping:
        draw_filter_pings(page);
        break;
    case NetplayPage::joining:
        draw_joining(page);
        break;
    case NetplayPage::our_room:
        draw_our_room(page);
        break;
    case NetplayPage::qr:
        draw_qr(page);
        break;
    case NetplayPage::seats:
        draw_stream_seats(page, true);
        break;
    case NetplayPage::player:
        draw_player(page);
        break;
    case NetplayPage::their_room:
        draw_their_room(page);
        break;
    case NetplayPage::none:
        break;
    }
}

static int32_t open_tab(const PanelStrip* strip)
{
    for (uint32_t i = 0; i < strip->count; i++)
    {
        if (strip->tabs[i].open)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

// L / R: the next or the previous of the QUICK MENU's tabs that can be used.
static void switch_tabs(const PanelStrip* strip, NetplayWindowAction* action)
{
    int usable[PANEL_STRIP_TABS_MAX] = {};
    int count = 0;
    int current = 0;
    for (uint32_t i = 0; i < strip->count; i++)
    {
        if (!strip->tabs[i].enabled)
        {
            continue;
        }
        current = strip->tabs[i].open ? count : current;
        usable[count] = strip->tabs[i].page;
        count++;
    }
    int next = retro_ui_tab_switch(current, count);
    if (next >= 0 && next != current)
    {
        action->level_tab = usable[next];
    }
}

static void draw_strip(PageDraw* page, float top)
{
    const NetplayWindowState* state = page->state;
    const TouchUi* ui = page->ui;
    SidePanel* side = &page->panel->side;
    PanelStripGroup* group = &page->panel->strip_group;
    PanelStripPlan plan = panel_strip_plan(group, page->frame, state->level, top, state->strip.count, PANEL_STRIP_TOUCH, PANEL_TAB_TOUCH);
    float y = side_panel_strip_begin(ui, side, page->frame, top, plan.width) + SIDE_PANEL_GAP;
    if (plan.foot_group)
    {
        y = panel_strip_draw_foot_up(ui, side, page->frame, state->strings, &plan, y, &page->action->foot);
    }
    else
    {
        int32_t open = open_tab(&state->strip);
        int32_t tapped = -1;
        y = panel_strip_draw_tabs(ui, side, page->frame, &state->strip, y, plan.width, plan.tab_height, &tapped);
        if (tapped >= 0 && (open < 0 || tapped != state->strip.tabs[open].page))
        {
            page->action->level_tab = tapped;
        }
    }
    side_panel_strip_end(ui, side, page->frame, plan.width, y);
    panel_strip_draw_foot(ui, side, page->frame, state->strings, &plan, group, &page->action->foot);
}

// It opens, goes to another page, or comes back from under a window.
static void follow_changes(NetplayPanel* panel, bool was_up, uint64_t now_ms)
{
    if (panel->opening && was_up)
    {
        side_panel_open_in_place(&panel->side, now_ms);
    }
    else if (panel->opening)
    {
        side_panel_open(&panel->side, now_ms);
    }
    else if (panel->page_changed)
    {
        side_panel_page(&panel->side);
    }
    else if (panel->covered)
    {
        panel->side.move_to = panel->side.list_focused;
    }
    panel->opening = false;
    panel->page_changed = false;
    panel->covered = false;
}

void netplay_panel_draw(NetplayWindow* window, const NetplayWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                        NetplayWindowAction* action)
{
    if (!window->open)
    {
        return;
    }
    NetplayPanel* panel = &window->panel;
    uint64_t now_ms = SDL_GetTicks();
    follow_changes(panel, state->panel_was_up, now_ms);
    retro_ui_push_theme(pixel_font, scale);   // tooltips are the theme's
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    SidePanelFrame frame;
    bool closed = side_panel_begin(&ui, "##netplay_panel", &panel->side, now_ms, true, &frame);
    switch_tabs(&state->strip, action);
    char title[128] = {};
    page_title(panel, state, title, sizeof(title));
    TouchSidebarTap tap = side_panel_header(&ui, &frame, title, true);
    if (tap == TouchSidebarTap::back)
    {
        action->press = NetplayWindowPress::back;
    }
    closed = closed || tap == TouchSidebarTap::close;
    PageDraw page;
    page.ui = &ui;
    page.window = window;
    page.panel = panel;
    page.state = state;
    page.action = action;
    page.frame = &frame;
    float top = side_panel_top(&ui);
    draw_strip(&page, top);
    page.x = frame.x + PANEL_STRIP_TOUCH + SIDE_PANEL_MARGIN;
    page.width = frame.width - PANEL_STRIP_TOUCH - 2.0f * SIDE_PANEL_MARGIN;
    page.y = side_panel_list_begin(&ui, &panel->side, &frame, top);
    draw_page(&page);
    side_panel_list_end(&ui, &panel->side, &frame, page.y);
    if (!panel->page_changed)
    {
        // (The row it came back to isn't there any more: the first one takes the focus on the next frame.)
        panel->from = panel->side.focus_first ? NetplayPage::none : panel->from;
    }
    side_panel_help_bar(&ui, &panel->side, &frame);
    side_panel_end();
    retro_ui_pop_theme();
    if (closed)
    {
        action->press = NetplayWindowPress::closed;
    }
}
