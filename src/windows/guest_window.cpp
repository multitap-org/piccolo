#include "guest_window.h"

#include "qr_view.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "port_indicators.h"

#include "app_shell.h"
#include "net_window.h"
#include "piccolo_text.h"
#include "piccolo_window.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

// ---------------------------------------------------------------------------
// State

void guest_window_state(GuestWindowState* state, const NetAccess* access, const InputNet* input_net,
                        const InputSystem* input, bool game, bool network_enabled, uint16_t port, bool internet,
                        const Localization* strings)
{
    state->strings = strings;
    state->network = access != nullptr;
    state->network_enabled = network_enabled;
    net_window_off_text(strings, true, port, state->listen_failed, sizeof(state->listen_failed));
    state->game = game;
    state->internet = internet;
    if (access == nullptr)
    {
        return;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        GuestWindowGuest* row = &state->guests[peer];
        const NetAccessPeer* guest = net_access_guest(access, peer);
        if (guest == nullptr)
        {
            continue;
        }
        row->present = true;
        std::memcpy(row->key, guest->key, sizeof(row->key));
        std::snprintf(row->name, sizeof(row->name), "%s", guest->guest_name);
        row->port = input_net_peer_port(input_net, input, peer);
        NetLinkStats stats;
        row->ping_known = net_access_peer_stats(access, peer, &stats);
        row->round_trip_ms = row->ping_known ? stats.round_trip_ms : 0;
    }
    state->failures = access->guest_failures;
}

// ---------------------------------------------------------------------------
// Drawing

// The card's picture, as wide as `width` (its own shape), sharp; NO
// SCREENSHOT AVAILABLE when there's none (the card shows white noise then).
static void draw_preview(GuestWindow* window, float width, const Localization* strings)
{
    float aspect = window->preview_height > 0
                       ? static_cast<float>(window->preview_width) / static_cast<float>(window->preview_height)
                       : 4.0f / 3.0f;
    float box_width = std::floor(width);
    float box_height = std::floor(width / aspect);
    retro_ui_canvas(box_width, box_height);
    retro_ui_canvas_rect(0.0f, 0.0f, box_width, box_height, 0xFF000000u);
    if (window->has_preview)
    {
        float u = 0.0f;
        float v = 0.0f;
        video_texture_uv_max(&window->preview, &u, &v);
        // retro_ui_window_begin() switched this window to nearest sampling: sharp pixels.
        retro_ui_canvas_image(window->preview.ui_texture, 0.0f, 0.0f, box_width, box_height, u, v, 0xFFFFFFFFu);
    }
    else
    {
        // Two lines, centered: the box is narrow.
        const char* text = piccolo_text(strings, Str::guests_no_screenshot);
        uint32_t dim = retro_ui_palette()->text_disabled;
        float line = retro_ui_font_size();
        float y = (box_height - line * 2.0f) * 0.5f;
        const char* space = std::strchr(text, ' ');
        const char* second = space != nullptr ? std::strchr(space + 1, ' ') : nullptr;   // "NO SCREENSHOT" / "AVAILABLE"
        size_t first_size = second != nullptr ? static_cast<size_t>(second - text) : std::strlen(text);
        char first[128] = {};
        std::snprintf(first, sizeof(first), "%.*s", static_cast<int>(first_size), text);
        retro_ui_canvas_text(std::floor((box_width - retro_ui_text_width(first)) * 0.5f), std::floor(y), first, dim);
        if (second != nullptr)
        {
            retro_ui_canvas_text(std::floor((box_width - retro_ui_text_width(second + 1)) * 0.5f), std::floor(y + line),
                                 second + 1, dim);
        }
    }
}

// The grid LINK and GUESTS + ROLE share, right of the preview (window
// pixels): the labels' column, the number field, ROLE's label, and the
// column of the link's button and of PLAYER (SPECTATOR has one as wide).
struct GuestGrid
{
    float left = 0.0f;       // the grid's left edge, in the group it's drawn in (0)
    float width = 0.0f;      // from there to the window's right edge
    float label = 0.0f;      // LINK / GUESTS, and the gap after them
    float number = 0.0f;     // GUESTS' field
    float role = 0.0f;       // ROLE's label
    float button = 0.0f;     // the link's button, SPECTATOR, PLAYER
};

static float wider(float a, float b)
{
    return a > b ? a : b;
}

// The preview's width; the grid's columns from the labels (the language),
// never from what the window shows now: its width stays the same.
static float preview_width()
{
    return retro_ui_font_size() * 12.0f;
}

static GuestGrid grid_columns(const Localization* strings)
{
    float font = retro_ui_font_size();
    float gap = retro_ui_item_spacing();
    GuestGrid grid;
    grid.label = wider(retro_ui_text_width(piccolo_text(strings, Str::guests_link)),
                       retro_ui_text_width(piccolo_text(strings, Str::guests_count))) + font;
    grid.number = font * 7.0f;
    grid.role = retro_ui_text_width(piccolo_text(strings, Str::guests_role));
    grid.button = wider(wider(retro_ui_button_width(piccolo_text(strings, Str::guests_make)),
                              retro_ui_button_width(piccolo_text(strings, Str::guests_new))),
                        wider(retro_ui_button_width(piccolo_text(strings, Str::guests_watch)),
                              retro_ui_button_width(piccolo_text(strings, Str::guests_play))));
    float needed = grid.label + grid.number + gap + grid.role + gap + grid.button * 2.0f + gap;
    grid.width = wider(needed, font * 30.0f);
    return grid;
}

const char* guest_window_create_blocked(const GuestSession* session, const GuestWindowState* state)
{
    const Localization* strings = state->strings;
    if (!state->network)
    {
        // On but not running: the port couldn't be opened, which OFF hid.
        return state->network_enabled ? state->listen_failed : piccolo_text(strings, Str::net_off);
    }
    if (!state->game || session->title[0] == '\0')
    {
        return piccolo_text(strings, Str::guests_no_game);
    }
    if (!state->internet)
    {
        return piccolo_text(strings, Str::guests_no_internet);
    }
    return nullptr;
}

// LINK and its button: NO LINK YET and CREATE LINK, PREPARING THE LINK...
// while it's made, then COPY LINK and REFRESH LINK. The link's text is never
// shown (Andrés, 2026-12-17: "deberia solo mostrar el QR, el link se copia a
// nadie le sirve verlo"): it's copied, or scanned from its QR (draw_link_qr).
static void draw_link_row(const GuestSession* session, const GuestWindowState* state, const GuestGrid* grid,
                          GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    float gap = retro_ui_item_spacing();
    bool shown = session->live && !session->preparing;
    retro_ui_label(piccolo_text(strings, Str::guests_link));
    retro_ui_same_line_at(grid->left + grid->label);
    retro_ui_next_width(grid->width - grid->label - gap - grid->button);
    RetroUiEditField link_field = {};
    link_field.read_only = true;
    if (shown)
    {
        // A press copies it: the browser allows a copy only right after
        // one, which CREATE LINK's (up to GUEST_PREPARE_MS later) isn't.
        // No clipboard: the QR card instead (text_card_window.h).
        if (retro_ui_button_sized(piccolo_text(strings, Str::guests_copy_link),
                                  grid->width - grid->label - gap - grid->button, 0.0f))
        {
            action->copy_link = true;
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::guests_link_tip));
    }
    else
    {
        char empty[1] = {};
        link_field.hint = piccolo_text(strings, session->preparing ? Str::guests_preparing : Str::guests_no_link);
        retro_ui_edit_field("guest_no_link", empty, sizeof(empty), &link_field);
    }
    retro_ui_same_line_at(grid->left + grid->width - grid->button);
    const char* blocked = guest_window_create_blocked(session, state);
    retro_ui_begin_disabled(blocked != nullptr || session->preparing);
    char label[160];
    std::snprintf(label, sizeof(label), "%s###guest_link_button",
                  piccolo_text(strings, session->live ? Str::guests_new : Str::guests_make));
    if (retro_ui_button_sized(label, grid->button, 0.0f))
    {
        action->press = session->live ? GuestWindowPress::new_link : GuestWindowPress::make_link;
    }
    if (blocked != nullptr)
    {
        retro_ui_disabled_item_tooltip(blocked);
    }
    else if (session->live)
    {
        retro_ui_disabled_item_tooltip(piccolo_text(strings, Str::guests_new_tip));
    }
    retro_ui_end_disabled();
}

// GUESTS and ROLE: before the link they're kept for CREATE LINK; with it
// they apply at once (guest_window_apply). `seats` and `level` start as the
// session's and are the new ones when a press changes them (`action`).
static void draw_guests_row(int32_t* seats, uint32_t* level, const Localization* strings, const GuestGrid* grid,
                            GuestWindowAction* action)
{
    float gap = retro_ui_item_spacing();
    retro_ui_label(piccolo_text(strings, Str::guests_count));
    retro_ui_same_line_at(grid->left + grid->label);
    retro_ui_next_width(grid->number);
    action->seats_changed = retro_ui_number_field_steps("guest_seats", seats, 1, 1);
    if (*seats < 1)
    {
        *seats = 1;
    }
    if (*seats > static_cast<int32_t>(NET_GUEST_MAX_SEATS))
    {
        *seats = static_cast<int32_t>(NET_GUEST_MAX_SEATS);
    }
    action->seats = *seats;
    float choices = grid->button * 2.0f + gap;
    retro_ui_same_line_at(grid->left + grid->width - choices - gap - grid->role);
    retro_ui_label(piccolo_text(strings, Str::guests_role));
    retro_ui_same_line_at(grid->left + grid->width - choices);
    const char* labels[2] = {piccolo_text(strings, Str::guests_watch), piccolo_text(strings, Str::guests_play)};
    uint32_t before = *level;
    retro_ui_choice_buttons_equal("##guest_role", labels, 2, level, choices);
    action->level = *level;
    if (*level != before)
    {
        action->level_changed = true;
    }
}

// The guests in, a line each: the name, its role, the ping, KICK and BAN.
static void draw_guests(int32_t seats, uint32_t level, const GuestWindowState* state, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    uint32_t rows = seats > 3 ? static_cast<uint32_t>(seats) : 3u;
    if (!retro_ui_begin_list("##guests", 0.0f, retro_ui_list_height(rows)))
    {
        retro_ui_end_list();
        return;
    }
    uint32_t shown = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const GuestWindowGuest* guest = &state->guests[peer];
        if (!guest->present)
        {
            continue;
        }
        shown++;
        retro_ui_push_index(peer);
        retro_ui_label(guest->name[0] != '\0' ? guest->name : "?");
        retro_ui_same_line_at(retro_ui_font_size() * 14.0f);
        // PLAYER with its port; SPECTATOR when it watches (the role, or no
        // free port).
        int32_t port = guest->port;
        bool plays = level == static_cast<uint32_t>(NetGuestLevel::play) && port != INPUT_NO_PORT;
        if (plays)
        {
            retro_ui_text_format("%s %d", piccolo_text(strings, Str::guests_player_port), port + 1);
        }
        else
        {
            retro_ui_dim_text(piccolo_text(strings, Str::guests_watch), nullptr);
        }
        // Ping bars, then KICK and BAN, at the right.
        float block = std::floor(retro_ui_font_size() / 7.0f);
        block = block < 1.0f ? 1.0f : block;
        float kick_width = retro_ui_button_width(piccolo_text(strings, Str::guests_kick));
        float ban_width = retro_ui_button_width(piccolo_text(strings, Str::guests_ban));
        float buttons = kick_width + retro_ui_item_spacing() + ban_width;
        float right = retro_ui_right_edge();
        retro_ui_same_line_at(right - buttons - port_indicators_ping_width(block) - retro_ui_font_size());
        retro_ui_ping_bars(guest->ping_known, guest->round_trip_ms, block);
        retro_ui_same_line_at(right - buttons);
        if (retro_ui_button(piccolo_text(strings, Str::guests_kick)))
        {
            action->kick = true;
            action->kick_peer = peer;
            std::memcpy(action->kick_key, guest->key, sizeof(action->kick_key));
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::guests_kick_tip));
        retro_ui_same_line_at(right - ban_width);
        if (retro_ui_button(piccolo_text(strings, Str::guests_ban)))
        {
            action->ban = true;
            action->kick_peer = peer;
            std::memcpy(action->kick_key, guest->key, sizeof(action->kick_key));
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::guests_ban_tip));
        retro_ui_pop_id();
    }
    if (shown == 0)
    {
        retro_ui_dim_text(piccolo_text(strings, Str::guests_none), nullptr);
    }
    if (state->failures > 0)
    {
        char line[128];
        std::snprintf(line, sizeof(line), "%s %u", piccolo_text(strings, Str::guests_failures),
                      static_cast<unsigned>(state->failures));
        retro_ui_dim_text(line, piccolo_text(strings, Str::guests_failures_tip));
    }
    retro_ui_end_list();
}

// STOP REMOTE PLAY (greyed out with no link; while one is made it stops
// that). With no link and no network (or no beacon) it is ENABLE NETWORK
// (ENABLE INTERNET DISCOVERY): on for this run only, nothing saved. What it does.
static GuestWindowPress stop_button(const GuestSession* session, const GuestWindowState* state, RetroUiRowButton* button)
{
    const Localization* strings = state->strings;
    button->id = "guest_stop";
    button->label = piccolo_text(strings, Str::guests_end);
    button->enabled = session->live;
    if (!session->live && !state->network && !state->network_enabled)
    {
        button->id = "guest_enable_network";
        button->label = piccolo_text(strings, Str::net_enable_network);
        button->enabled = true;
        return GuestWindowPress::enable_network;
    }
    if (!session->live && state->network && !state->internet)
    {
        button->id = "guest_enable_internet";
        button->label = piccolo_text(strings, Str::net_enable_internet);
        button->enabled = true;
        return GuestWindowPress::enable_internet;
    }
    return GuestWindowPress::end;
}

// The link as a QR code, for a phone to scan, centered on its own line.
static void draw_link_qr(const GuestSession* session)
{
    if (!session->live || session->preparing)
    {
        return;
    }
    static QrView qr;
    if (!qr_view_set_text(&qr, session->link_text))
    {
        return;
    }
    retro_ui_spacing();
    qr_view_draw(&qr);
}

void guest_window_draw_invite(const GuestSession* session, const GuestWindowState* state, GuestWindowAction* action)
{
    GuestGrid grid = grid_columns(state->strings);
    grid.left = 0.0f;
    grid.width = wider(grid.width, retro_ui_width_left());
    int32_t seats = session->seats;
    uint32_t level = session->level;
    draw_link_row(session, state, &grid, action);
    draw_guests_row(&seats, &level, state->strings, &grid, action);
    draw_guests(seats, level, state, action);
    draw_link_qr(session);
    RetroUiRowButton stop;
    GuestWindowPress press = stop_button(session, state, &stop);
    if (retro_ui_equal_buttons(&stop, 1, 0.0f) == 0)
    {
        action->press = press;
    }
}

void guest_window_draw(GuestWindow* window, const GuestSession* session, const GuestWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    if (!window->open)
    {
        return;
    }
    // Themed like every other window; the close button is the pixel font's X.
    retro_ui_push_theme(pixel_font, scale);
    float chrome_width = 0.0f;
    float chrome_height = 0.0f;
    retro_ui_window_chrome(&chrome_width, &chrome_height);
    GuestGrid grid = grid_columns(strings);
    float content = preview_width() + retro_ui_item_spacing() + grid.width;
    RetroUiWindow frame = {};
    frame.id = "guests";
    frame.title = piccolo_text(strings, Str::guests_title);
    frame.centered_on_open = true;
    frame.width = std::floor(content + chrome_width);
    frame.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        // GAME, the name right after it, wrapping under itself when long.
        retro_ui_text(piccolo_text(strings, Str::guests_game));
        retro_ui_same_line();
        retro_ui_text_wrapped(session->title);
        retro_ui_spacing();
        draw_preview(window, preview_width(), strings);
        retro_ui_same_line();
        // Inside the group retro_ui_same_line_at counts from the group's
        // left edge, not the window's: the grid starts at 0 (counting the
        // preview again pushed LINK and ROLE past the window's right edge).
        grid.left = 0.0f;
        retro_ui_begin_group();
        int32_t seats = session->seats;
        uint32_t level = session->level;
        draw_link_row(session, state, &grid, action);
        draw_guests_row(&seats, &level, strings, &grid, action);
        retro_ui_end_group();
        draw_guests(seats, level, state, action);
        draw_link_qr(session);
        // STOP REMOTE PLAY (or ENABLE NETWORK...) and CLOSE, splitting the full width.
        RetroUiRowButton buttons[2];
        GuestWindowPress first = stop_button(session, state, &buttons[0]);
        buttons[1].id = "guest_close";
        buttons[1].label = piccolo_text(strings, Str::guests_close);
        int32_t pressed = retro_ui_equal_buttons(buttons, 2, 0.0f);
        if (pressed == 0)
        {
            action->press = first;
        }
        else if (pressed == 1)
        {
            window->open = false;   // the link stays
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        window->open = false;   // closing keeps a link (STOP REMOTE PLAY ends it)
    }
}

// ---------------------------------------------------------------------------
// Apply

void guest_window_open(GuestWindow* window)
{
    window->open = true;
}

GuestWindowPress guest_window_apply(GuestSession* session, const GuestWindowAction* action, NetAccess* access,
                                    uint64_t now_ms)
{
    if (action->copy_link || (action->share_link && !piccolo_window_share_text(session->link_text)))
    {
        // The link field clicked (it shows only once the link is ready). No
        // clipboard: the text card shows it instead (text_card_window.h).
        session->copy_failed = !guest_session_copy_link(session, now_ms);
    }
    // GUESTS and ROLE: before the link they're kept for CREATE LINK; with it
    // they apply at once (fewer seats never drop anyone).
    if (action->seats_changed)
    {
        guest_session_set_seats(session, access, action->seats);
    }
    if (action->level_changed)
    {
        guest_session_set_level(session, access, action->level);
    }
    // The network lock was let go while drawing: the guest on that peer may
    // have left and another taken its place. Kick only the one that was shown.
    if (action->kick)
    {
        guest_session_kick(access, action->kick_peer, action->kick_key);
    }
    if (action->ban)
    {
        guest_session_ban(access, action->kick_peer, action->kick_key);
    }
    if (access == nullptr)
    {
        return GuestWindowPress::none;   // CREATE LINK, REFRESH LINK and STOP need the network
    }
    if (action->press == GuestWindowPress::make_link || action->press == GuestWindowPress::new_link)
    {
        session->copy_when_ready = true;   // the link goes to the clipboard once it shows
    }
    return action->press;
}

constexpr uint64_t HUD_CARD_MS = 2500;      // the card stays this long (as the DVR's)...
constexpr uint64_t HUD_CARD_FADE_MS = 500;  // ...then fades out

void guest_window_add_hud(const GuestSession* session, const Localization* strings, HudStack* stack,
                          uint64_t now_ms)
{
    uint64_t since = session->copied_ms;
    if (since == 0 || now_ms < since || now_ms - since >= HUD_CARD_MS + HUD_CARD_FADE_MS)
    {
        return;
    }
    // [LINK] COPIED / TO THE CLIPBOARD
    HudCard card = {};
    std::snprintf(card.chip, sizeof(card.chip), "%s", piccolo_text(strings, Str::guests_link));
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(strings, Str::guests_copied));
    std::snprintf(card.before, sizeof(card.before), "%s", piccolo_text(strings, Str::guests_copied_where));
    card.since_ms = since;
    if (now_ms - since > HUD_CARD_MS)
    {
        card.alpha = 1.0f - static_cast<float>(now_ms - since - HUD_CARD_MS) / static_cast<float>(HUD_CARD_FADE_MS);
    }
    hud_view_add_card(stack, &card);
}

// The preview's texture (the renderer's, outside the toolkit).
void guest_window_upload(GuestWindow* window, AppShell* shell)
{
    if (!window->preview_pending)
    {
        return;
    }
    if (!video_texture_created(&window->preview) &&
        !video_texture_create(&window->preview, shell, NET_GUEST_CARD_MAX_WIDTH, NET_GUEST_CARD_MAX_HEIGHT,
                              FramePixelFormat::xrgb8888, true))
    {
        window->preview_pending = false;
        return;
    }
    if (!app_shell_acquire(shell))
    {
        return;   // the next frame
    }
    window->has_preview = video_texture_upload(&window->preview, shell, window->preview_pixels.data(),
                                               window->preview_width, window->preview_height);
    window->preview_pending = false;
}

void guest_window_destroy(GuestWindow* window, AppShell* shell)
{
    video_texture_destroy(&window->preview, shell);   // waits for the GPU
}
