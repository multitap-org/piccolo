// TOOLS > NETPLAY's window (netplay_window.h).

#include "netplay_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "pairing.h"
#include "piccolo_text.h"
#include "port_indicators.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

constexpr float    WINDOW_WIDTH = 350.0f;    // retro pixels
constexpr float    QR_WIDTH = 170.0f;
constexpr uint32_t ROOM_ROWS = 9;            // GAME ROOMS' list: headers, titles and rooms before it scrolls
constexpr uint32_t STREAM_ROWS = 4;          // a STREAM room's guests before its list scrolls
constexpr float    NARROW = 38.0f;           // a window narrower than this many letters (a phone held upright) gives up columns

NetplayView netplay_view(const GuestSession* session, LinkJoinStep step)
{
    switch (step)
    {
    case LinkJoinStep::preparing:
    case LinkJoinStep::connecting:
    case LinkJoinStep::waiting_room:
    case LinkJoinStep::choosing:
    case LinkJoinStep::starting:
        return NetplayView::joining;
    case LinkJoinStep::checking:
    case LinkJoinStep::playing:
        return NetplayView::guest;
    case LinkJoinStep::idle:
    case LinkJoinStep::host_left:
    case LinkJoinStep::ended:
        break;
    }
    return session->live ? NetplayView::hosting : NetplayView::looking;
}

void netplay_window_open(NetplayWindow* window, const char* running_game, const char* running_core)
{
    if (window->open)
    {
        return;
    }
    window->open = true;
    window->filter_open = false;
    window->qr_open = false;
    window->picked = false;
    window->entering = true;
    window->filter = GameRoomFilter{};
    window->filter.game = running_game;
    window->filter.links_core = running_game[0] != '\0' ? running_core : "";
}

// --- Parts every section uses -----------------------------------------------

static const char* tr(const NetplayWindowState* state, Str id)
{
    return piccolo_text(state->strings, id);
}

static float label_column()
{
    return std::floor(retro_ui_font_size() * 6.0f);
}

static bool narrow()
{
    return retro_ui_width_left() < retro_ui_font_size() * NARROW;
}

static float ping_block()
{
    float block = std::floor(retro_ui_font_size() / 7.0f);
    return block < 1.0f ? 1.0f : block;
}

// Two texts with a dot between them, or the one there is.
static void join_texts(const char* text, char* out, size_t out_size)
{
    size_t used = std::strlen(out);
    if (text[0] != '\0' && used + 1 < out_size)
    {
        std::snprintf(out + used, out_size - used, "%s%s", used > 0 ? " · " : "", text);
    }
}

// The next item takes the focus as the window opens or its sections change: the button that had it is gone.
static void focus_on_entering(NetplayWindow* window)
{
    if (window->entering)
    {
        window->entering = false;
        retro_ui_focus_next();
    }
}

// --- GAME ROOMS -------------------------------------------------------------

static void filter_text(const NetplayWindow* window, const NetplayWindowState* state, char* out, size_t out_size)
{
    const GameRoomFilter* filter = &window->filter;
    out[0] = '\0';
    join_texts(filter->game.c_str(), out, out_size);
    join_texts(filter->core.c_str(), out, out_size);
    if (filter->by_mode)
    {
        join_texts(tr(state, netplay_room_wire_mode_name(filter->mode)), out, out_size);
    }
    if (filter->ping_ms != 0)
    {
        char ping[32];
        std::snprintf(ping, sizeof(ping), tr(state, Str::rooms_ping_under), static_cast<unsigned>(filter->ping_ms));
        join_texts(ping, out, out_size);
    }
    if (out[0] == '\0')
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::rooms_all_games));
    }
}

// GAME or CORE: `all`, then what the rooms have.
static void draw_filter_list(const char* id, const char* all, const std::vector<std::string>* names, std::string* chosen)
{
    if (!retro_ui_begin_choice(id, chosen->empty() ? all : chosen->c_str()))
    {
        return;
    }
    if (retro_ui_choice_item(0, all, chosen->empty()))
    {
        chosen->clear();
    }
    for (size_t i = 0; i < names->size(); i++)
    {
        if (retro_ui_choice_item(static_cast<uint32_t>(i + 1), (*names)[i].c_str(), *chosen == (*names)[i]))
        {
            *chosen = (*names)[i];
        }
    }
    retro_ui_end_choice();
}

static void draw_filter_mode(GameRoomFilter* filter, const NetplayWindowState* state)
{
    const char* all = tr(state, Str::rooms_all_modes);
    if (!retro_ui_begin_choice("filter_mode", filter->by_mode ? tr(state, netplay_room_wire_mode_name(filter->mode)) : all))
    {
        return;
    }
    if (retro_ui_choice_item(0, all, !filter->by_mode))
    {
        filter->by_mode = false;
    }
    constexpr NetGuestNetplayMode MODES[] = {NetGuestNetplayMode::rollback, NetGuestNetplayMode::link_cable,
                                             NetGuestNetplayMode::link};
    for (uint32_t i = 0; i < sizeof(MODES) / sizeof(MODES[0]); i++)
    {
        if (retro_ui_choice_item(i + 1, tr(state, netplay_room_wire_mode_name(MODES[i])), filter->by_mode && filter->mode == MODES[i]))
        {
            filter->by_mode = true;
            filter->mode = MODES[i];
        }
    }
    retro_ui_end_choice();
}

static void draw_filter_rows(NetplayWindow* window, const NetplayWindowState* state)
{
    GameRoomFilter* filter = &window->filter;
    game_rooms_titles(state->rooms, filter->game.empty() ? state->running_game : filter->game.c_str(), &window->titles);
    game_rooms_cores(state->rooms, filter->core.c_str(), &window->cores);
    float column = label_column() * 2.0f;
    float indent = label_column();
    retro_ui_indent_by(indent);
    retro_ui_label(tr(state, Str::guests_game));
    retro_ui_same_line_at(column);
    draw_filter_list("filter_game", tr(state, Str::rooms_all_games), &window->titles, &filter->game);
    bool on_ours = !filter->game.empty() && game_rooms_same_title(filter->game.c_str(), state->running_game);
    filter->links_core = on_ours ? state->running_core : "";
    retro_ui_label(tr(state, Str::rooms_core));
    retro_ui_same_line_at(column);
    draw_filter_list("filter_core", tr(state, Str::rooms_all_cores), &window->cores, &filter->core);
    retro_ui_label(tr(state, Str::guests_mode));
    retro_ui_same_line_at(column);
    draw_filter_mode(filter, state);
    retro_ui_label(tr(state, Str::rooms_ping));
    retro_ui_same_line_at(column);
    char labels[GAME_ROOM_PINGS][32] = {};
    const char* pings[GAME_ROOM_PINGS] = {};
    uint32_t current = 0;
    for (uint32_t i = 0; i < GAME_ROOM_PINGS; i++)
    {
        std::snprintf(labels[i], sizeof(labels[i]), tr(state, Str::rooms_ping_under), static_cast<unsigned>(GAME_ROOM_PING_MS[i]));
        pings[i] = i == 0 ? tr(state, Str::rooms_any_ping) : labels[i];
        current = filter->ping_ms == GAME_ROOM_PING_MS[i] ? i : current;
    }
    if (retro_ui_choice_buttons_equal("filter_ping", pings, GAME_ROOM_PINGS, &current, retro_ui_width_left()))
    {
        filter->ping_ms = GAME_ROOM_PING_MS[current];
    }
    retro_ui_unindent_by(indent);
}

static void draw_filter(NetplayWindow* window, const NetplayWindowState* state, NetplayWindowAction* action)
{
    char shown[256] = {};
    filter_text(window, state, shown, sizeof(shown));
    retro_ui_label(tr(state, Str::rooms_filter));
    retro_ui_same_line_at(label_column());
    const char* refresh = tr(state, Str::rooms_refresh);
    retro_ui_next_width(retro_ui_width_left() - retro_ui_button_width(refresh) - retro_ui_item_spacing());
    if (retro_ui_picker_field("rooms_filter", "", shown, tr(state, Str::rooms_filter_help)))
    {
        window->filter_open = !window->filter_open;
    }
    retro_ui_same_line();
    retro_ui_begin_disabled(!state->rooms_offered);
    if (retro_ui_id_button("rooms_refresh", refresh))
    {
        action->press = NetplayWindowPress::refresh;
    }
    retro_ui_disabled_item_tooltip(tr(state, Str::rooms_refresh_help));
    retro_ui_end_disabled();
    if (window->filter_open)
    {
        draw_filter_rows(window, state);
    }
}

static Str status_text(GameRoomStatus status)
{
    switch (status)
    {
    case GameRoomStatus::core_missing:
        return Str::rooms_core_missing;
    case GameRoomStatus::core_differs:
        return Str::rooms_core_differs;
    case GameRoomStatus::ready:
        break;
    }
    return Str::rooms_ready;
}

static void room_help(const GameRoom* room, const NetplayWindowState* state, char* out, size_t out_size)
{
    std::snprintf(out, out_size, tr(state, Str::rooms_help), tr(state, netplay_room_wire_mode_name(room->mode)),
                  room->core.library_name, tr(state, netplay_room_wire_mode_text(room->mode)));
}

// PING: the bars and the milliseconds, as tall as the row's text; nothing until it's measured.
static void draw_room_ping(const GameRoom* room, const NetplayWindowState* state)
{
    if (room->ping != NetPingResult::measured)
    {
        retro_ui_dim_text("--", nullptr);
        return;
    }
    float block = ping_block();
    float height = retro_ui_font_size();
    retro_ui_canvas(port_indicators_ping_width(block), height);
    uint32_t lit = ping_bars_lit(room->ping_ms);
    for (uint32_t i = 0; i < PING_BARS; i++)
    {
        float bar = std::fmin(ping_bar_height(i) * block, height);
        uint32_t color = i < lit ? ping_color(room->ping_ms) : retro_ui_palette()->panel_dark;
        retro_ui_canvas_rect(static_cast<float>(i) * (PING_BAR_WIDTH + PING_BAR_GAP) * block, height - bar, PING_BAR_WIDTH * block,
                             bar, color);
    }
    retro_ui_same_line();
    char text[32];
    std::snprintf(text, sizeof(text), tr(state, Str::rooms_ms), static_cast<unsigned>(room->ping_ms));
    retro_ui_text(text);
}

// The columns, HOST, GAME, MODE, SEATS, PING and STATUS; without MODE and PING where they don't fit (MODE is in a
// room's help, PING in FILTER).
struct RoomColumns
{
    RetroUiColumn list[6];
    uint32_t      count = 0;
    bool          all = true;
};

static void add_column(RoomColumns* columns, const char* label, float letters)
{
    RetroUiColumn* column = &columns->list[columns->count++];
    column->label = label;
    column->width = std::floor(retro_ui_font_size() * letters);
}

static void room_columns(const NetplayWindowState* state, bool all, RoomColumns* columns)
{
    columns->all = all;
    add_column(columns, tr(state, Str::rooms_host), 9.0f);
    add_column(columns, tr(state, Str::guests_game), 0.0f);
    if (all)
    {
        add_column(columns, tr(state, Str::guests_mode), 7.5f);
    }
    add_column(columns, tr(state, Str::rooms_seats), 4.5f);
    if (all)
    {
        add_column(columns, tr(state, Str::rooms_ping), 6.5f);
    }
    add_column(columns, tr(state, Str::rooms_status), 9.0f);
}

// One of the two groups: its title, and its rooms or `--` with why there are none.
static void draw_room_group(NetplayWindow* window, const NetplayWindowState* state, const RoomColumns* columns, GameRoomPlace place,
                            NetplayWindowAction* action)
{
    bool public_rooms = place == GameRoomPlace::beacon;
    Str why = Str::rooms_local_none;
    if (public_rooms)
    {
        why = Str::rooms_public_none;
        if (!state->internet)
        {
            why = Str::rooms_public_off;
        }
        else if (state->public_failed)
        {
            why = Str::rooms_public_failed;
        }
        else if (!state->public_loaded)
        {
            why = Str::rooms_public_looking;
        }
    }
    retro_ui_dim_text(tr(state, public_rooms ? Str::rooms_public : Str::rooms_local), nullptr);
    float padding = std::floor(retro_ui_font_size() * 0.25f);
    uint32_t shown = 0;
    if (retro_ui_begin_table_part(public_rooms ? "rooms_public" : "rooms_local", columns->list, columns->count, padding))
    {
        for (size_t i = 0; i < state->rooms->size(); i++)
        {
            const GameRoom* room = &(*state->rooms)[i];
            if (room->place != place || !game_rooms_pass(&window->filter, room))
            {
                continue;
            }
            shown++;
            bool selected = window->picked && game_room_same(&window->pick, room);
            if (selected || !window->picked)
            {
                focus_on_entering(window);
            }
            retro_ui_begin_dim(!game_room_open(room));
            if (retro_ui_table_row(game_room_row_id(room), room->host[0] != '\0' ? room->host : "?", selected))
            {
                window->pick = *room;
                window->picked = true;
                if (selected && game_room_open(room))
                {
                    action->press = NetplayWindowPress::pick_room;   // pressed again: JOIN ROOM
                    action->room = *room;
                }
            }
            char text[768] = {};
            room_help(room, state, text, sizeof(text));
            retro_ui_item_tooltip(text);
            retro_ui_table_cell(room->game.name[0] != '\0' ? room->game.name : "?");
            if (columns->all)
            {
                retro_ui_table_cell(tr(state, netplay_room_wire_mode_name(room->mode)));
            }
            std::snprintf(text, sizeof(text), tr(state, Str::rooms_free), static_cast<int>(room->seats_free));
            retro_ui_table_cell(game_room_open(room) ? text : tr(state, Str::guests_full));
            if (columns->all)
            {
                retro_ui_table_next_cell();
                draw_room_ping(room, state);
            }
            retro_ui_table_cell(game_room_open(room) ? tr(state, status_text(room->status)) : "");
            retro_ui_end_dim();
        }
        retro_ui_end_table();
    }
    if (shown == 0)
    {
        retro_ui_dim_text("--", tr(state, why));
    }
}

// The room picked, as the lists say it now; not picked any more once it's closed or filtered out.
static void follow_pick(NetplayWindow* window, const NetplayWindowState* state)
{
    if (!window->picked)
    {
        return;
    }
    int32_t index = game_rooms_find(state->rooms, &window->pick);
    window->picked = index >= 0 && game_rooms_pass(&window->filter, &(*state->rooms)[static_cast<size_t>(index)]);
    if (window->picked)
    {
        window->pick = (*state->rooms)[static_cast<size_t>(index)];
    }
}

static void draw_rooms(NetplayWindow* window, const NetplayWindowState* state, NetplayWindowAction* action)
{
    window->rooms_open = retro_ui_section_header("netplay_rooms", tr(state, Str::rooms_title), true);
    if (!window->rooms_open)
    {
        return;
    }
    draw_filter(window, state, action);
    follow_pick(window, state);
    if (retro_ui_begin_list("##rooms", 0.0f, retro_ui_list_height(ROOM_ROWS)))
    {
        if (!state->rooms_offered)
        {
            retro_ui_text_wrapped(tr(state, state->browser ? Str::rooms_browser : Str::rooms_off));
        }
        else
        {
            RoomColumns columns;
            room_columns(state, !narrow(), &columns);
            retro_ui_table_headers("rooms_headers", columns.list, columns.count, std::floor(retro_ui_font_size() * 0.25f));
            draw_room_group(window, state, &columns, GameRoomPlace::beacon, action);
            draw_room_group(window, state, &columns, GameRoomPlace::local, action);
        }
    }
    retro_ui_end_list();
    bool may_join = window->picked && game_room_open(&window->pick);
    char help[768] = {};
    if (may_join)
    {
        room_help(&window->pick, state, help, sizeof(help));
    }
    RetroUiRowButton join;
    join.id = "rooms_join";
    join.label = tr(state, Str::rooms_join);
    join.enabled = may_join;
    join.help = may_join ? help : tr(state, Str::rooms_join_blocked);
    if (retro_ui_equal_buttons(&join, 1, 0.0f) == 0)
    {
        action->press = NetplayWindowPress::pick_room;
        action->room = window->pick;
    }
}

// --- HOST THIS GAME ---------------------------------------------------------

static void draw_mode(const NetplayWindowState* state, NetplayWindowAction* action)
{
    RetroUiChoiceButton buttons[NETPLAY_ROOM_MODES];
    char helps[NETPLAY_ROOM_MODES][512] = {};
    GuestSessionMode now = netplay_room_mode(state->session, &state->room);
    uint32_t current = 0;
    for (uint32_t i = 0; i < NETPLAY_ROOM_MODES; i++)
    {
        GuestSessionMode mode = NETPLAY_ROOM_MODE_ORDER[i];
        buttons[i].help = helps[i];
        buttons[i].label = tr(state, netplay_room_mode_name(mode));
        buttons[i].enabled = netplay_room_mode_offered(state->session, &state->room, mode);
        netplay_room_mode_help(state->session, &state->room, mode, helps[i], sizeof(helps[i]));
        current = mode == now ? i : current;
    }
    retro_ui_label(tr(state, Str::guests_mode));
    retro_ui_same_line_at(label_column());
    if (retro_ui_choice_buttons_help("host_mode", buttons, NETPLAY_ROOM_MODES, &current, retro_ui_width_left()))
    {
        action->hosted.mode_changed = true;
        action->hosted.mode = NETPLAY_ROOM_MODE_ORDER[current];
    }
}

static void draw_private_public(const NetplayWindowState* state, NetplayWindowAction* action)
{
    RetroUiChoiceButton buttons[2];
    for (uint32_t i = 0; i < 2; i++)
    {
        buttons[i].label = tr(state, netplay_room_place_name(i == 1));
        buttons[i].help = tr(state, netplay_room_place_help(state->session, &state->room, i == 1));
    }
    uint32_t current = state->session->want_public ? 1 : 0;
    retro_ui_label(tr(state, Str::guests_room));
    retro_ui_same_line_at(label_column());
    if (retro_ui_choice_buttons_help("host_public", buttons, 2, &current, retro_ui_width_left()))
    {
        action->hosted.public_changed = true;
        action->hosted.is_public = current == 1;
    }
}

// PLAYERS and SPECTATORS, a STREAM room's seats: kept for CREATE ROOM, taken at once by a live one.
static void draw_stream_seats(const NetplayWindowState* state, NetplayWindowAction* action)
{
    int32_t players = state->session->players;
    int32_t spectators = state->session->spectators;
    float font = retro_ui_font_size();
    float number = font * 7.0f;
    float column = std::fmax(label_column(), retro_ui_label_column_width(retro_ui_text_width(tr(state, Str::guests_players))));
    retro_ui_label(tr(state, Str::guests_players));
    retro_ui_same_line_at(column);
    retro_ui_next_width(number);
    bool changed = retro_ui_number_field_steps("host_players", &players, 1, 1);
    if (!narrow())
    {
        retro_ui_same_line();
        retro_ui_space(font, 1.0f);
        retro_ui_same_line();
    }
    retro_ui_label(tr(state, Str::guests_spectators));
    retro_ui_same_line();
    retro_ui_next_width(number);
    changed = retro_ui_number_field_steps("host_spectators", &spectators, 1, 1) || changed;
    if (changed)
    {
        action->hosted.seats_changed = true;
        action->hosted.players = players;
        action->hosted.spectators = spectators;
    }
}

static void draw_host_game(NetplayWindow* window, const NetplayWindowState* state, NetplayWindowAction* action)
{
    const GuestSession* session = state->session;
    if (!retro_ui_section_header_side("netplay_host", tr(state, Str::guests_host_game), session->title, true))
    {
        return;
    }
    draw_mode(state, action);
    if (!netplay_room_has_seats(session, &state->room))
    {
        draw_stream_seats(state, action);
    }
    draw_private_public(state, action);
    // ENABLE NETWORK or ENABLE INTERNET DISCOVERY takes the button's place while the room needs it.
    NetplayRoomPress press = netplay_room_enable(session, &state->room);
    const char* blocked = netplay_room_create_blocked(session, &state->room);
    RetroUiRowButton create;
    create.id = "host_create";
    create.label = tr(state, Str::guests_make);
    create.enabled = blocked == nullptr || press != NetplayRoomPress::none;
    create.help = netplay_room_create_help(session, &state->room);
    if (press == NetplayRoomPress::enable_network)
    {
        create.label = tr(state, Str::net_enable_network);
    }
    else if (press == NetplayRoomPress::enable_internet)
    {
        create.label = tr(state, Str::net_enable_internet);
    }
    else
    {
        press = NetplayRoomPress::create;
    }
    focus_on_entering(window);   // (no room above took it)
    if (retro_ui_equal_buttons(&create, 1, 0.0f) == 0)
    {
        action->hosted.press = press;
    }
}

// --- ROOM -------------------------------------------------------------------

// One place in a room: whose it is, and up to two buttons.
struct SeatRow
{
    uint32_t    id = 0;                    // among the room's rows
    const char* seat = "";
    const char* name = nullptr;            // nullptr: free
    const char* doing = "";
    const char* doing_help = nullptr;
    bool        lit = false;               // it plays
    bool        waits = false;             // a device asking for it
    bool        has_ping = false;
    bool        ping_known = false;
    uint32_t    ping_ms = 0;
    const char* buttons[2] = {};           // nullptr: none
    const char* button_helps[2] = {};
};

// Returns the button pressed, or -1.
static int32_t draw_seat(const NetplayWindowState* state, const SeatRow* row)
{
    float font = retro_ui_font_size();
    bool two_lines = narrow();
    float right = retro_ui_right_edge();
    retro_ui_push_index(row->id);
    retro_ui_label(row->seat);
    retro_ui_same_line_at(std::floor(font * 6.0f));
    retro_ui_activity_led(row->lit);
    if (row->name == nullptr)
    {
        retro_ui_dim_label(tr(state, Str::guests_seat_free), nullptr);
        retro_ui_pop_id();
        return -1;
    }
    float doing_at = two_lines ? std::floor(font * 6.0f) : std::floor(font * 19.0f);
    retro_ui_label_fit(row->name[0] != '\0' ? row->name : "?", (two_lines ? right : doing_at) - font * 9.0f);
    if (!two_lines)
    {
        retro_ui_same_line_at(doing_at);
    }
    else
    {
        retro_ui_set_cursor_x(doing_at);
    }
    float block = ping_block();
    float buttons = 0.0f;
    for (uint32_t i = 0; i < 2 && row->buttons[i] != nullptr; i++)
    {
        buttons += retro_ui_button_width(row->buttons[i]) + (i > 0 ? retro_ui_item_spacing() : 0.0f);
    }
    float ping_at = right - buttons - port_indicators_ping_width(block) - font;
    if (row->waits)
    {
        retro_ui_label_fit_colored(retro_ui_palette()->check, row->doing, ping_at - doing_at - retro_ui_item_spacing());
    }
    else
    {
        retro_ui_label_fit(row->doing, ping_at - doing_at - retro_ui_item_spacing());
    }
    if (row->doing_help != nullptr)
    {
        retro_ui_item_tooltip(row->doing_help);
    }
    if (row->has_ping)
    {
        retro_ui_same_line_at(ping_at);
        retro_ui_ping_bars(row->ping_known, row->ping_ms, block);
    }
    int32_t pressed = -1;
    float at = right - buttons;
    for (uint32_t i = 0; i < 2 && row->buttons[i] != nullptr; i++)
    {
        retro_ui_same_line_at(at);
        at += retro_ui_button_width(row->buttons[i]) + retro_ui_item_spacing();
        if (retro_ui_button(row->buttons[i]))
        {
            pressed = static_cast<int32_t>(i);
        }
        retro_ui_item_tooltip(row->button_helps[i]);
    }
    retro_ui_pop_id();
    return pressed;
}

static void add_kick_and_ban(const NetplayWindowState* state, SeatRow* row)
{
    row->buttons[0] = tr(state, Str::guests_kick);
    row->button_helps[0] = tr(state, Str::guests_kick_tip);
    row->buttons[1] = tr(state, Str::guests_ban);
    row->button_helps[1] = tr(state, Str::guests_ban_tip);
}

static void kick_or_ban(const NetplayRoomGuest* guest, uint32_t peer, int32_t pressed, NetplayWindowAction* action)
{
    if (pressed < 0)
    {
        return;
    }
    action->hosted.kick = pressed == 0;
    action->hosted.ban = pressed == 1;
    action->hosted.kick_peer = peer;
    std::memcpy(action->hosted.kick_key, guest->key, sizeof(action->hosted.kick_key));
}

static void draw_guest(const NetplayWindowState* state, uint32_t peer, const char* seat, const char* doing,
                       NetplayWindowAction* action)
{
    const NetplayRoomGuest* guest = &state->room.guests[peer];
    SeatRow row;
    row.id = peer;
    row.seat = seat;
    row.name = guest->name;
    row.doing = doing;
    row.lit = guest->netplay_ready || guest->port != INPUT_NO_PORT;
    row.has_ping = true;
    row.ping_known = guest->ping_known;
    row.ping_ms = guest->round_trip_ms;
    if (guest->netplay_unverified)
    {
        row.doing_help = tr(state, Str::guests_link_unverified_tip);
    }
    add_kick_and_ban(state, &row);
    kick_or_ban(guest, peer, draw_seat(state, &row), action);
}

// A device asking to join, in the place it gets.
static void draw_ask(const NetplayWindowState* state, const NetplayRoomAsk* ask, const char* seat, NetplayWindowAction* action)
{
    const char* name = ask->name[0] != '\0' ? ask->name : "?";
    char doing[256] = {};
    char help[256] = {};
    std::snprintf(doing, sizeof(doing), "%s", tr(state, Str::guests_ask_wants));
    if (ask->game[0] != '\0')
    {
        std::snprintf(doing, sizeof(doing), tr(state, Str::guests_ask_joins_with), ask->game);
    }
    std::snprintf(help, sizeof(help), tr(state, Str::guests_ask_accept_tip), name);
    SeatRow row;
    row.id = NET_MAX_PEERS + ask->peer;   // apart from the guests' rows
    row.seat = seat;
    row.name = name;
    row.doing = doing;
    row.waits = true;
    row.has_ping = true;
    row.ping_known = ask->ping_known;
    row.ping_ms = ask->round_trip_ms;
    row.buttons[0] = tr(state, Str::guests_ask_accept);
    row.button_helps[0] = help;
    row.buttons[1] = tr(state, Str::guests_ask_refuse);
    row.button_helps[1] = tr(state, Str::guests_ask_refuse_tip);
    int32_t pressed = draw_seat(state, &row);
    if (pressed >= 0)
    {
        action->hosted.answer = true;
        action->hosted.answer_accept = pressed == 0;
        action->hosted.answer_peer = ask->peer;
        std::memcpy(action->hosted.answer_key, ask->key, sizeof(action->hosted.answer_key));
    }
}

static uint32_t guest_in_seat(const NetplayRoomState* room, uint32_t seat)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (room->guests[peer].present && room->guests[peer].netplay_seat == seat)
        {
            return peer;
        }
    }
    return NET_MAX_PEERS;
}

// Every seat of a netplay room: this device's, a guest's, one a device asks for, or free. More devices than free
// seats: they wait at the end.
static void draw_host_seats(const NetplayWindowState* state, NetplayWindowAction* action)
{
    const NetplayRoomState* room = &state->room;
    char seat[64] = {};
    netplay_room_seat_name(room, 0, seat, sizeof(seat));
    SeatRow ours;
    ours.id = NET_MAX_PEERS * 2;
    ours.seat = seat;
    ours.name = room->our_name;
    ours.doing = tr(state, Str::guests_this_device);
    ours.lit = true;
    draw_seat(state, &ours);
    uint32_t asked = 0;
    for (uint32_t i = 1; i <= room->room_seats; i++)
    {
        netplay_room_seat_name(room, i, seat, sizeof(seat));
        uint32_t peer = guest_in_seat(room, i);
        if (peer < NET_MAX_PEERS)
        {
            bool ready = room->guests[peer].netplay_ready;
            draw_guest(state, peer, seat, tr(state, ready ? Str::guests_link_playing : Str::guests_link_picking), action);
            continue;
        }
        if (asked < room->ask_count)
        {
            draw_ask(state, &room->asks[asked++], seat, action);
            continue;
        }
        SeatRow empty;
        empty.id = NET_MAX_PEERS * 2 + i;
        empty.seat = seat;
        draw_seat(state, &empty);
    }
    while (asked < room->ask_count)
    {
        draw_ask(state, &room->asks[asked++], "", action);
    }
}

// A STREAM room's guests, with the port each one plays on, then the devices that ask to join.
static void draw_stream_guests(const NetplayWindowState* state, NetplayWindowAction* action)
{
    uint32_t shown = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetplayRoomGuest* guest = &state->room.guests[peer];
        if (!guest->present)
        {
            continue;
        }
        shown++;
        char port[64] = {};
        std::snprintf(port, sizeof(port), "%s %d", tr(state, Str::guests_player_port), static_cast<int>(guest->port + 1));
        char number[16] = {};
        std::snprintf(number, sizeof(number), "%u", static_cast<unsigned>(shown));
        draw_guest(state, peer, number, guest->port != INPUT_NO_PORT ? port : tr(state, Str::guests_watch), action);
    }
    for (uint32_t i = 0; i < state->room.ask_count; i++)
    {
        draw_ask(state, &state->room.asks[i], "", action);
    }
    if (shown == 0 && state->room.ask_count == 0)
    {
        retro_ui_dim_text(tr(state, Str::guests_none), nullptr);
    }
}

static void draw_failures(const NetplayWindowState* state)
{
    if (state->room.failures > 0)
    {
        char line[128];
        std::snprintf(line, sizeof(line), "%s %u", tr(state, Str::guests_failures), static_cast<unsigned>(state->room.failures));
        retro_ui_dim_text(line, tr(state, Str::guests_failures_tip));
    }
}

static void draw_our_room(NetplayWindow* window, const NetplayWindowState* state, NetplayWindowAction* action)
{
    const GuestSession* session = state->session;
    char side[384] = {};
    join_texts(session->title, side, sizeof(side));
    join_texts(tr(state, netplay_room_mode_name(session->live_mode)), side, sizeof(side));
    char listed[96] = {};
    netplay_room_listed(session, &state->room, listed, sizeof(listed));
    join_texts(listed, side, sizeof(side));
    if (!retro_ui_section_header_side("netplay_room", tr(state, Str::guests_your_room), side, true))
    {
        return;
    }
    bool seats = netplay_room_has_seats(session, &state->room);
    if (!seats)
    {
        draw_stream_seats(state, action);
    }
    uint32_t lines = narrow() ? 2u : 1u;
    uint32_t rows = seats ? state->room.room_seats + 1 : STREAM_ROWS;
    if (retro_ui_begin_list("##room", 0.0f, retro_ui_list_height(rows * lines)))
    {
        if (seats)
        {
            draw_host_seats(state, action);
        }
        else
        {
            draw_stream_guests(state, action);
        }
        draw_failures(state);
    }
    retro_ui_end_list();
    bool has_link = netplay_room_has_link(session);
    const char* link_help = netplay_room_link_help(session, &state->room);
    RetroUiRowButton buttons[3];
    buttons[0].id = "room_copy";
    buttons[0].label = tr(state, state->room.can_share ? Str::guests_share_link : Str::guests_copy_link);
    buttons[0].enabled = has_link && (state->room.can_share || state->room.clipboard);
    buttons[0].help = link_help;
    buttons[1].id = "room_qr";
    buttons[1].label = tr(state, Str::guests_show_qr);
    buttons[1].enabled = has_link;
    buttons[1].help = has_link ? tr(state, Str::guests_show_qr_help) : link_help;
    buttons[2].id = "room_close";
    buttons[2].label = tr(state, Str::guests_end);
    buttons[2].help = tr(state, Str::guests_end_help);
    focus_on_entering(window);
    int32_t pressed = retro_ui_fitting_buttons(buttons, 3);
    if (pressed == 0)
    {
        action->hosted.share_link = state->room.can_share;
        action->hosted.copy_link = !state->room.can_share;
    }
    else if (pressed == 1)
    {
        window->qr_open = true;
    }
    else if (pressed == 2)
    {
        action->hosted.press = NetplayRoomPress::close;
    }
}

static const NetGuestPlayer* player_in_seat(const NetGuestPlayers* players, uint32_t seat)
{
    for (uint32_t i = 0; i < players->count; i++)
    {
        if (players->players[i].seat == seat)
        {
            return &players->players[i];
        }
    }
    return nullptr;
}

static void draw_their_seats(const NetplayWindowState* state)
{
    const NetplayGuestState* guest = &state->guest;
    for (uint32_t i = 0; i <= guest->room.seats; i++)
    {
        char seat[64] = {};
        netplay_room_seat_name(&state->room, i, seat, sizeof(seat));
        const NetGuestPlayer* player = player_in_seat(&guest->players, i);
        SeatRow row;
        row.id = i;
        row.seat = seat;
        if (i == 0)
        {
            row.name = guest->host;
            row.doing = tr(state, Str::guests_host);
            row.lit = true;
            row.has_ping = true;
            row.ping_known = guest->ping_known;
            row.ping_ms = guest->round_trip_ms;
        }
        else if (i == guest->seat)
        {
            row.name = tr(state, Str::guests_this_device);
            row.doing = tr(state, Str::guests_link_playing);
            row.lit = true;
        }
        else if (player != nullptr)
        {
            row.name = player->name;
            row.doing = tr(state, player->ready ? Str::guests_link_playing : Str::guests_link_picking);
            row.lit = player->ready;
        }
        draw_seat(state, &row);
    }
}

// "LIVING ROOM'S ROOM", or `unknown` until the host's name is known.
static void host_title(const NetplayWindowState* state, Str format, Str unknown, const char* host, char* out, size_t out_size)
{
    if (host[0] == '\0')
    {
        std::snprintf(out, out_size, "%s", tr(state, unknown));
        return;
    }
    std::snprintf(out, out_size, tr(state, format), host);
}

static void draw_their_room(NetplayWindow* window, const NetplayWindowState* state, NetplayWindowAction* action)
{
    const NetplayGuestState* guest = &state->guest;
    char title[128] = {};
    host_title(state, Str::guest_room_title, Str::guests_room, guest->host, title, sizeof(title));
    char side[384] = {};
    join_texts(guest->room.game.name, side, sizeof(side));
    join_texts(tr(state, netplay_room_wire_mode_name(guest->room.mode)), side, sizeof(side));
    if (!retro_ui_section_header_side("netplay_their_room", title, side, true))
    {
        return;
    }
    uint32_t lines = narrow() ? 2u : 1u;
    if (retro_ui_begin_list("##their_room", 0.0f, retro_ui_list_height((guest->room.seats + 1u) * lines)))
    {
        draw_their_seats(state);
    }
    retro_ui_end_list();
    RetroUiRowButton leave;
    leave.id = "room_leave";
    leave.label = tr(state, Str::guest_room_leave);
    leave.help = tr(state, Str::guest_room_leave_help);
    focus_on_entering(window);
    if (retro_ui_equal_buttons(&leave, 1, 0.0f) == 0)
    {
        action->press = NetplayWindowPress::leave;
    }
}

// --- JOINING ----------------------------------------------------------------

// The button that goes on with the join, in turn: the core's, SELECT GAME (and
// the HOST'S GAME's), JOIN ROOM. It takes the focus when it changes, so one button does it all.
constexpr uint32_t JOIN_FOCUS_NONE = 0;
constexpr uint32_t JOIN_FOCUS_CORE = 1;
constexpr uint32_t JOIN_FOCUS_GAME = 2;
constexpr uint32_t JOIN_FOCUS_JOIN = 3;
constexpr uint32_t JOIN_FOCUS_HOST_GAME = 4;

static bool core_has_button(NetplayCoreStep step)
{
    return step == NetplayCoreStep::missing || step == NetplayCoreStep::outdated || step == NetplayCoreStep::failed;
}

static uint32_t join_focus(const NetplayJoinState* join)
{
    if (join->may_join)
    {
        return JOIN_FOCUS_JOIN;
    }
    if (join->room_known && core_has_button(join->core))
    {
        return JOIN_FOCUS_CORE;
    }
    if (join->room_known && !join->asking && join->may_pick && join->game[0] == '\0')
    {
        return JOIN_FOCUS_GAME;
    }
    if (join->room_known && !join->asking && join->may_pick && join->host_game == NetplayHostGame::missing)
    {
        return JOIN_FOCUS_HOST_GAME;
    }
    return JOIN_FOCUS_NONE;
}

struct StepRow
{
    uint32_t    number = 0;
    const char* title = "";
    const char* text = "";
    bool        done = false;
    float       progress = -1.0f;          // 0..1: a bar under it
    const char* button = nullptr;          // nullptr: none
    bool        button_enabled = true;
    const char* button_help = "";
    bool        focus = false;             // the button takes it
};

static bool draw_step(const StepRow* row)
{
    float font = retro_ui_font_size();
    float button_at = retro_ui_right_edge();
    if (row->button != nullptr)
    {
        button_at -= retro_ui_button_width(row->button);
    }
    bool pressed = false;
    retro_ui_push_index(row->number);
    char number[16] = {};
    std::snprintf(number, sizeof(number), "%u", static_cast<unsigned>(row->number));
    retro_ui_label(number);
    retro_ui_same_line();
    retro_ui_activity_led(row->done);
    retro_ui_label(row->title);
    if (row->button != nullptr)
    {
        retro_ui_same_line_at(button_at);
        retro_ui_begin_disabled(!row->button_enabled);
        if (row->focus)
        {
            retro_ui_focus_next();
        }
        pressed = retro_ui_id_button("step_button", row->button);
        retro_ui_disabled_item_tooltip(row->button_help);
        retro_ui_end_disabled();
    }
    float indent = std::floor(font * 3.0f);
    retro_ui_indent_by(indent);
    if (row->done)
    {
        retro_ui_text_wrapped(row->text);
    }
    else
    {
        retro_ui_text_wrapped_colored(retro_ui_palette()->text_disabled, row->text);
    }
    if (row->progress >= 0.0f)
    {
        retro_ui_progress_bar(row->progress);
    }
    retro_ui_unindent_by(indent);
    retro_ui_spacing();
    retro_ui_pop_id();
    return pressed;
}

static Str core_step_text(NetplayCoreStep step)
{
    switch (step)
    {
    case NetplayCoreStep::checking:
        return Str::join_core_checking;
    case NetplayCoreStep::ready:
        return Str::join_core_ready;
    case NetplayCoreStep::unverified:
        return Str::join_core_unverified;
    case NetplayCoreStep::missing:
        return Str::join_core_missing;
    case NetplayCoreStep::different:
        return Str::join_core_different;
    case NetplayCoreStep::outdated:
        return Str::join_core_outdated;
    case NetplayCoreStep::host_outdated:
        return Str::join_core_host_outdated;
    case NetplayCoreStep::not_offered:
        return Str::join_core_not_offered;
    case NetplayCoreStep::running:
        return Str::join_core_running;
    case NetplayCoreStep::downloading:   // (its own words, with how much)
    case NetplayCoreStep::failed:
        break;
    }
    return Str::join_core_failed;
}

static void draw_core_step(const NetplayWindowState* state, bool focus, NetplayWindowAction* action)
{
    const NetplayJoinState* join = &state->join;
    const char* name = join->room.core.library_name;
    char text[256] = {};
    StepRow row;
    row.number = 1;
    row.title = tr(state, Str::join_core);
    row.text = text;
    bool downloads = join->core == NetplayCoreStep::downloading;
    row.done = join->core == NetplayCoreStep::ready || join->core == NetplayCoreStep::unverified ||
               (join->core_here && !downloads);
    row.button_help = tr(state, Str::join_core_help);
    // The browser's page has its own core and no other.
    bool other_page = state->browser && join->core == NetplayCoreStep::not_offered;
    std::snprintf(text, sizeof(text), tr(state, other_page ? Str::join_core_other_page : core_step_text(join->core)), name);
    if (downloads)
    {
        std::snprintf(text, sizeof(text), tr(state, join->core_here ? Str::join_core_updating : Str::join_core_installing), name,
                      static_cast<int>(join->progress * 100.0f));
        row.progress = join->progress;
    }
    row.focus = focus;
    if (core_has_button(join->core))
    {
        row.button = tr(state, join->core_here ? Str::cores_update : Str::cores_install);
    }
    if (draw_step(&row))
    {
        action->press = NetplayWindowPress::get_core;
    }
    if (join->core == NetplayCoreStep::unverified)
    {
        retro_ui_dim_text_wrapped_at(tr(state, Str::join_core_unverified_help), 0.0f);
    }
    else if (join->core_here && !downloads)
    {
        retro_ui_dim_text_wrapped_at(tr(state, Str::join_core_different_help), 0.0f);
    }
}

static void draw_game_step(const NetplayWindowState* state, bool focus, NetplayWindowAction* action)
{
    const NetplayJoinState* join = &state->join;
    bool rollback = join->room.mode == NetGuestNetplayMode::rollback;
    char text[256] = {};
    std::snprintf(text, sizeof(text), "%s", tr(state, Str::join_game_select));
    if (join->game[0] != '\0')
    {
        std::snprintf(text, sizeof(text), "%s", join->game);
    }
    else if (join->other_game)
    {
        std::snprintf(text, sizeof(text), tr(state, Str::join_game_other), join->room.game.name);
    }
    else if (join->room.game.name[0] != '\0')
    {
        std::snprintf(text, sizeof(text), tr(state, rollback ? Str::join_game_same : Str::join_game_links), join->room.game.name);
    }
    StepRow row;
    row.number = 2;
    row.title = tr(state, Str::guests_game);
    row.text = text;
    row.done = join->game[0] != '\0';
    row.focus = focus;
    if (!join->asking)
    {
        row.button = tr(state, Str::join_pick);
        row.button_enabled = join->may_pick;
        Str pick_help = rollback ? Str::join_pick_rollback_help : Str::join_pick_help;
        row.button_help = tr(state, join->may_pick ? pick_help : Str::join_pick_blocked);
    }
    if (draw_step(&row))
    {
        action->press = NetplayWindowPress::pick_game;
    }
}

// LINK CABLE: the host's game, which this device runs too. It is looked for
// among this device's games; a button only when it wasn't found.
static void draw_host_game_step(const NetplayWindowState* state, bool focus, NetplayWindowAction* action)
{
    const NetplayJoinState* join = &state->join;
    Str text = Str::join_host_game_looking;
    if (join->host_game == NetplayHostGame::here)
    {
        text = Str::join_host_game_here;
    }
    else if (join->host_game == NetplayHostGame::core_first)
    {
        text = Str::join_pick_blocked;
    }
    else if (join->host_game == NetplayHostGame::missing)
    {
        text = join->other_host_game ? Str::join_game_other : Str::join_host_game_missing;
    }
    char line[256] = {};
    std::snprintf(line, sizeof(line), tr(state, text), join->room.game.name);
    StepRow row;
    row.number = 3;
    row.title = tr(state, Str::join_host_game);
    row.text = line;
    row.done = join->host_game == NetplayHostGame::here;
    row.focus = focus;
    if (join->host_game == NetplayHostGame::missing && !join->asking)
    {
        row.button = tr(state, Str::join_pick);
        row.button_enabled = join->may_pick;
        row.button_help = tr(state, join->may_pick ? Str::join_host_game_help : Str::join_pick_blocked);
    }
    if (draw_step(&row))
    {
        action->press = NetplayWindowPress::pick_host_game;
    }
    retro_ui_dim_text_wrapped_at(tr(state, Str::join_cable_save), 0.0f);
    retro_ui_spacing();
}

// What the join waits for, or why the last ask didn't work; "" when there's nothing to say.
static void joining_line(const NetplayWindowState* state, char* out, size_t out_size)
{
    const NetplayJoinState* join = &state->join;
    const char* host = join->host[0] != '\0' ? join->host : tr(state, Str::guests_host);
    out[0] = '\0';
    if (join->step == LinkJoinStep::connecting && join->asking)
    {
        std::snprintf(out, out_size, tr(state, Str::join_waiting), host, static_cast<unsigned>(join->seconds_left));
    }
    else if (join->step == LinkJoinStep::connecting || join->step == LinkJoinStep::waiting_room)
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::join_connecting));
    }
    else if (join->step == LinkJoinStep::starting)
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::join_starting));
    }
    else if (join->refusal == NetClientRefusal::guest_refused)
    {
        Str text = join->again_seconds > 0 ? Str::join_refused_wait : Str::join_refused;
        std::snprintf(out, out_size, tr(state, text), host, static_cast<unsigned>(join->again_seconds));
    }
    else if (join->refusal != NetClientRefusal::none)
    {
        std::snprintf(out, out_size, "%s", tr(state, pairing_refusal_text(join->refusal)));
    }
}

static void draw_joining(NetplayWindow* window, const NetplayWindowState* state, NetplayWindowAction* action)
{
    const NetplayJoinState* join = &state->join;
    char title[128] = {};
    host_title(state, Str::join_title, Str::join_title_unknown, join->host, title, sizeof(title));
    char side[384] = {};
    if (join->room_known)
    {
        join_texts(join->room.game.name, side, sizeof(side));
        join_texts(tr(state, netplay_room_wire_mode_name(join->room.mode)), side, sizeof(side));
    }
    if (join->seats_free > 0)
    {
        char seats[64] = {};
        std::snprintf(seats, sizeof(seats), tr(state, Str::join_seats_free), static_cast<unsigned>(join->seats_free));
        join_texts(join->seats_free == 1 ? tr(state, Str::join_seat_free) : seats, side, sizeof(side));
    }
    if (!retro_ui_section_header_side("netplay_joining", title, side, true))
    {
        return;
    }
    uint32_t target = join_focus(join);
    uint32_t takes = window->entering || target != window->join_focus ? target : JOIN_FOCUS_NONE;   // (only as it changes)
    window->join_focus = target;
    window->entering = false;
    if (join->room_known)
    {
        draw_core_step(state, takes == JOIN_FOCUS_CORE, action);
        draw_game_step(state, takes == JOIN_FOCUS_GAME, action);
        if (join->host_game != NetplayHostGame::not_needed)
        {
            draw_host_game_step(state, takes == JOIN_FOCUS_HOST_GAME, action);
        }
    }
    char line[256] = {};
    joining_line(state, line, sizeof(line));
    if (line[0] != '\0')
    {
        retro_ui_text_wrapped(line);
        retro_ui_spacing();
    }
    char help[256] = {};
    bool cable = join->host_game != NetplayHostGame::not_needed;
    std::snprintf(help, sizeof(help), "%s", tr(state, cable ? Str::join_cable_blocked : Str::join_join_blocked));
    if (line[0] != '\0')
    {
        std::snprintf(help, sizeof(help), "%s", line);
    }
    else if (join->may_join && join->step == LinkJoinStep::preparing)
    {
        std::snprintf(help, sizeof(help), tr(state, Str::join_ask_help), join->host[0] != '\0' ? join->host : tr(state, Str::guests_host));
    }
    else if (join->may_join)
    {
        std::snprintf(help, sizeof(help), "%s", tr(state, Str::join_join_help));
    }
    RetroUiRowButton buttons[2];
    buttons[0].id = "join_join";
    buttons[0].label = tr(state, Str::rooms_join);
    buttons[0].enabled = join->may_join;
    buttons[0].help = help;
    buttons[1].id = "join_cancel";
    buttons[1].label = tr(state, Str::join_cancel);
    buttons[1].help = tr(state, Str::join_cancel_help);
    if (takes == JOIN_FOCUS_JOIN)
    {
        retro_ui_focus_next();
    }
    int32_t pressed = retro_ui_equal_buttons(buttons, 2, 0.0f);
    if (pressed == 0)
    {
        action->press = NetplayWindowPress::join;
    }
    else if (pressed == 1)
    {
        action->press = NetplayWindowPress::cancel;
    }
}

// --- The windows ------------------------------------------------------------

// SHOW QR's window, over NETPLAY's. It goes with the link.
static void draw_qr_window(NetplayWindow* window, const NetplayWindowState* state, int32_t scale)
{
    if (!netplay_room_has_link(state->session) || !qr_view_set_text(&window->qr, state->session->link_text))
    {
        window->qr_open = false;
        return;
    }
    RetroUiWindow frame = {};
    frame.id = "netplay_qr";
    frame.title = tr(state, Str::guests_invite);
    frame.width = std::floor(ui_toolkit_window_width(QR_WIDTH, scale));
    frame.centered_on_open = true;
    frame.focus_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        qr_view_draw_in(&window->qr, retro_ui_width_left());
        RetroUiRowButton close;
        close.id = "qr_close";
        close.label = tr(state, Str::guests_close);
        close.help = tr(state, Str::guests_qr_help);
        closed = retro_ui_equal_buttons(&close, 1, 0.0f) == 0 || closed;
    }
    retro_ui_window_end();
    window->qr_open = !closed;
}

void netplay_window_draw(NetplayWindow* window, const NetplayWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                         NetplayWindowAction* action)
{
    if (!window->open)
    {
        return;
    }
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame = {};
    frame.id = "netplay";
    frame.title = tr(state, Str::guests_title);
    frame.width = std::floor(ui_toolkit_window_width(WINDOW_WIDTH, scale));
    frame.centered_on_open = true;
    frame.focus_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        window->entering = window->entering || window->shown != state->view;
        window->shown = state->view;
        switch (state->view)
        {
        case NetplayView::looking:
            draw_rooms(window, state, action);
            if (state->room.game)
            {
                draw_host_game(window, state, action);
            }
            break;
        case NetplayView::joining:
            draw_joining(window, state, action);
            break;
        case NetplayView::hosting:
            draw_our_room(window, state, action);
            break;
        case NetplayView::guest:
            draw_their_room(window, state, action);
            break;
        }
        window->entering = false;
    }
    retro_ui_window_end();
    if (window->qr_open)
    {
        draw_qr_window(window, state, scale);
    }
    retro_ui_pop_theme();
    if (closed)
    {
        action->press = NetplayWindowPress::closed;
    }
}
