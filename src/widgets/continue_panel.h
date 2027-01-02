#pragma once

// The CONTINUE card on piccolo's screen (continue_card.h has the model,
// retroui's continue_view draws it): the game in the card (RECENT's top until
// another is chosen from the shelf), its record and picture scaled up sharp,
// the shelf of the other recent games with theirs, and the words.
//
// Split like every window: continue_panel_update reads the files and the
// picture (no GUI), continue_panel_state fills the card's words,
// mobile_home (HOME's) or continue_window (the desktop's) draws it,
// app_continue.cpp acts on what was pressed.
// The records themselves (continue.cfg) are the app's (app_files.h): the panel
// only reads them.

#include <cstdint>
#include <string>
#include <vector>

#include "continue_card.h"
#include "continue_view.h"
#include "localization.h"
#include "ui_picture.h"

struct AppShell;

constexpr size_t CONTINUE_TEXT_MAX = 300;

// A picture of the panel (the card's or a tile's): the PNG, and it scaled.
struct ContinuePicture
{
    UiPicture   raw;              // the PNG as saved (the cropped frame)
    UiPicture   scaled;           // it scaled up by a whole number with nearest: drawn bilinear, sharp
    uint32_t    scaled_for = 0;   // the whole number `scaled` was made with
    std::string raw_path;         // what `raw` holds ("": nothing)
    uint64_t    raw_modified = 0;
};

struct ContinuePanel
{
    std::vector<RecentGame>     games;     // RECENT as the panel last saw it
    std::vector<uint32_t>       order;     // indices into `games` (continue_order_*): [0] the card, [1...] the shelf
    uint32_t                    shelf_page = 0;
    ContinueChoice              choice;    // for the card's game, read at `checked_ms`
    uint64_t                    checked_ms = 0;
    bool                        recheck = true;   // read the files again on the next update

    ContinuePicture card_picture;
    ContinuePicture tile_pictures[CONTINUE_VIEW_TILES_MAX];   // the shelf page shown
};

// What the card shows this frame (UiView).
struct ContinuePanelView
{
    ContinueViewCard card;
    char             core[CONTINUE_TEXT_MAX] = {};
    char             when[CONTINUE_TEXT_MAX] = {};
    char             game[CONTINUE_TEXT_MAX] = {};
    char             reason[CONTINUE_TEXT_MAX] = {};
    char             tile_game[CONTINUE_VIEW_TILES_MAX][CONTINUE_TEXT_MAX] = {};
    char             tile_line[CONTINUE_VIEW_TILES_MAX][CONTINUE_TEXT_MAX] = {};
    char             tile_core[CONTINUE_VIEW_TILES_MAX][CONTINUE_TEXT_MAX] = {};
};

// The records (the app's, app_files.h: one per game, from <settings>/continue.cfg)
// changed: read the files and the pictures again on the next update.
void continue_panel_records_changed(ContinuePanel* panel);

// Every frame: `records` the game's records, `games` RECENT's games as shown (when they change, the order
// goes back to RECENT's), `wanted` whether the card may show (no game, the
// desktop UI), `picture_width` / `_height` the card's picture size on screen
// (window pixels), `tile_width` x `tile_height` the box of a shelf tile's
// picture (window pixels; 0: no pictures, the phone). Reads the files
// about once a second while wanted, loads
// and scales the pictures of the card and of the shelf page shown, and only
// those, when they change.
void continue_panel_update(ContinuePanel* panel, const std::vector<ContinueRecord>* records,
                           const std::vector<RecentGame>* games, bool wanted,
                           float picture_width, float picture_height, float tile_width, float tile_height,
                           uint64_t now_ms);

// Which card it shows now.
ContinueChoice continue_panel_choice(const ContinuePanel* panel);
// The record of the game in the card (an empty one when it has none).
const ContinueRecord* continue_panel_record(const ContinuePanel* panel, const std::vector<ContinueRecord>* records);
// The game in the card, nullptr without games.
const RecentGame* continue_panel_card_game(const ContinuePanel* panel);

// The card's words, picture, buttons and the shelf page. `now` the local
// date and time. `phone`: the phone's card (no shelf).
void continue_panel_state(ContinuePanelView* view, const ContinuePanel* panel,
                          const std::vector<ContinueRecord>* records, const Localization* strings,
                          const ContinueDate* now, bool active, bool phone);

// The game at `position` of the order goes to the card (the phone's list: all of
// them, no pages). The card's goes to the list's front.
void continue_panel_choose_position(ContinuePanel* panel, size_t position);
// Back to RECENT's order on the next update (the phone, when a game starts).
void continue_panel_reset_order(ContinuePanel* panel);
// A tile of the shelf page chosen (ACCEPT / Enter on it, a click): its game goes
// to the card, the card's to the shelf's front.
void continue_panel_choose(ContinuePanel* panel, uint32_t tile);
// The page indicator's arrows (-1 / +1).
void continue_panel_page(ContinuePanel* panel, int32_t delta);

// Uploads newly made pictures (after app_shell_acquire's caller rules, like
// QUICK MENU's).
void continue_panel_upload(ContinuePanel* panel, AppShell* shell);
void continue_panel_destroy(ContinuePanel* panel, AppShell* shell);
