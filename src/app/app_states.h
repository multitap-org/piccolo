#pragma once

// Savestates: the undo of a load and of a save, the AUTO state saved when
// a game closes, and the slots' actions.
// (app_states.cpp; each function's comment is at its definition.)

#include <cstddef>
#include <cstdint>
#include <vector>

#include "libretro.h"

struct App;

// Savestates: what app_states.cpp keeps between frames (app->savestates).
struct AppSavestates
{
    bool       quick_slot_used = false;       // the quick slot holds a state for the running game...
    bool       quick_slot_stale = true;       // ...read again at the top of the next loop (a save, a start)
    // UNDO LOAD STATE: the game as it was before the last state load, and a
    // spare for the next one (swapped, never freed: they only grow to the
    // core's state size). Dropped when the game closes or another starts.
    std::vector<uint8_t> undo_load;
    std::vector<uint8_t> undo_load_spare;
    size_t     undo_load_size = 0;            // the state's bytes in undo_load (0: nothing to undo)
    // UNDO SAVE STATE from the GAME menu, its hotkey or a device: the slot
    // saved last in this game (the selected one until something is saved).
    // Its undo file is checked with the quick slot (quick_slot_stale) or
    // when that slot changes, never every frame.
    bool       saved_slot_known = false;
    uint32_t   saved_slot = 0;
    bool       undo_save_ready = false;       // that slot has an undo (state_undo.h)...
    uint32_t   undo_save_checked = UINT32_MAX;   // ...checked for this slot
    bool       resume_skip = false;   // the next start doesn't load the AUTO state (HARD RESET, the card's START)
};

void drop_undos(App* app);
bool load_state_keeping_undo(App* app);
bool undo_load_state(App* app);
uint32_t undo_save_slot(const App* app);
bool undo_save_state(App* app, uint32_t slot);
void report_undo_save(App* app, bool undone, uint32_t slot, bool announce);
void report_undo_load(App* app, bool undone, bool announce);

void save_state_on_exit(App* app);
void resume_state_on_start(App* app);

// The slots (GAME menu, QUICK MENU, hotkeys)
bool save_state_with_thumbnail(App* app);
bool quick_save(App* app);
bool quick_load(App* app);
void save_state_from(App* app, bool announce);
void load_state_from(App* app, bool announce);
void undo_save_from(App* app, bool announce);
void undo_load_from(App* app, bool announce);
