#pragma once

// The CONTINUE card on piccolo's screen (continue_card.h has the model,
// retroui's continue_view draws it): the game in the card (RECENT's top until
// another is chosen from the shelf), its record and picture scaled up sharp,
// the shelf of the other recent games with theirs, and the words.
//
// Split like every window: continue_panel_update reads the files and the
// picture (no GUI), continue_panel_state fills the card's words,
// continue_view draws it (ui.cpp), app_continue.cpp acts on what was pressed.
// The records themselves (continue.cfg) are the app's (app_files.h): the panel
// only reads them.

#include <cstdint>
#include <string>
#include <vector>

#include "continue_card.h"
#include "continue_view.h"
#include "input_hold.h"
#include "localization.h"
#include "ui_picture.h"

struct AppShell;

// The keys that move the panel's focus (the interface's directions).
enum class ContinueKey
{
    up,
    down,
    left,
    right,
};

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
    int32_t                     focus_tile = -1;       // the keys: on this tile of the page, -1 = on the buttons
    bool                        focus_second = false;  // ... on the second button
    InputHold                   hold;                  // the desktop's keys hold RESUME
    bool                        as_list = false;   // the other games are a list at the right (Down / Up along it), not a shelf
    ContinueChoice              choice;    // for the card's game, read at `checked_ms`
    bool                        card_recorded = false;   // the card's game has a record
    uint64_t                    checked_ms = 0;
    bool                        recheck = true;   // read the files again on the next update

    ContinuePicture card_picture;
    ContinuePicture tile_pictures[CONTINUE_VIEW_TILES_MAX];   // the shelf page shown

    // The desktop: SHOW RECENTS (RECENT's first item) opened the panel; Esc /
    // back or a game starting closes it. The phone's card needs no opening.
    bool                        opened = false;
};

// What the card shows this frame (UiView).
struct ContinuePanelView
{
    bool             shown = false;    // the desktop panel
    ContinueViewCard card;
    char             core[CONTINUE_TEXT_MAX] = {};
    char             when[CONTINUE_TEXT_MAX] = {};
    char             game[CONTINUE_TEXT_MAX] = {};
    char             hint[CONTINUE_TEXT_MAX] = {};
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
// (window pixels), `tile_width` x `tile_height` the box of a shelf tile's or
// a list row's picture (window pixels; 0: no pictures, the phone), `as_list`
// whether the other games are a list at the card's right. Reads the files
// about once a second while wanted, loads
// and scales the pictures of the card and of the shelf page shown, and only
// those, when they change.
void continue_panel_update(ContinuePanel* panel, const std::vector<ContinueRecord>* records,
                           const std::vector<RecentGame>* games, bool wanted,
                           float picture_width, float picture_height, float tile_width, float tile_height,
                           bool as_list, uint64_t now_ms);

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

// The two buttons of the card, by what it offers.
void continue_panel_buttons(ContinueKind kind, ContinueViewButton* first, ContinueViewButton* second);
// The button the keys are on (ACCEPT / Enter presses it): none while on a tile.
ContinueViewButton continue_panel_focused_button(const ContinuePanel* panel);

// The keys are on a button that must be held (RESUME, the save file is newer).
bool continue_panel_focused_holds(const ContinuePanel* panel);

// A direction key: Left / Right between the buttons, Down into the shelf,
// along its tiles and over to the next page, Up back to the buttons. With a
// list instead (`as_list`): Right from the last button into it, Down / Up
// along its rows and over the pages, Left back to the buttons.
void continue_panel_key(ContinuePanel* panel, ContinueKey key);
// The game at `position` of the order goes to the card (the phone's list: all of
// them, no pages). The card's goes to the list's front.
void continue_panel_choose_position(ContinuePanel* panel, size_t position);
// Back to RECENT's order on the next update (the phone, when a game starts).
void continue_panel_reset_order(ContinuePanel* panel);
// A tile of the shelf page chosen (ACCEPT / Enter on it, a click): its game goes
// to the card, the card's to the shelf's front. Focus back on the first button.
void continue_panel_choose(ContinuePanel* panel, uint32_t tile);
// The page indicator's arrows (-1 / +1).
void continue_panel_page(ContinuePanel* panel, int32_t delta);

// Uploads newly made pictures (after app_shell_acquire's caller rules, like
// QUICK MENU's).
void continue_panel_upload(ContinuePanel* panel, AppShell* shell);
void continue_panel_destroy(ContinuePanel* panel, AppShell* shell);
