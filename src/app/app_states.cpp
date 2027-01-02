// Savestates: the undo of a load and of a save, the AUTO state saved when
// a game closes, and the slots' actions.

#include "app_states.h"

#include "app.h"

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "audio_output.h"
#include "content_archive.h"
#include "continue_card.h"
#include "core_session.h"
#include "host_fs.h"
#include "libretro_host.h"
#include "libretro_video.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "quick_menu.h"
#include "settings.h"
#include "state_undo.h"
#include "viewport.h"

#include "app_files.h"
#include "app_game.h"
#include "app_ui_modes.h"

// ---------------------------------------------------------------------------
// UNDO SAVE STATE / UNDO LOAD STATE (Andrés, 2026-11-26; design-notes.md).
// A load keeps the game as it was in memory, one level; a save moves the
// slot's old files aside on disk, one level per slot (state_undo.h).
// ---------------------------------------------------------------------------

// The game ends: its load undo goes (the buffers stay for the next game) and
// the slot saved last is forgotten. The slots' undo files stay on disk.
void drop_undos(App* app)
{
    app->savestates.undo_load_size = 0;
    app->savestates.saved_slot_known = false;
    app->savestates.undo_save_checked = UINT32_MAX;   // checked again for the next game
}

// The running game serialized into the spare buffer; false when the core has
// no savestates or refused. (0 = no savestates.) The caller commits it with
// undo_load_commit() once its load worked.
static bool undo_load_capture(App* app)
{
    return libretro_host_state_size(app->session.host) > 0 &&
           libretro_host_serialize(app->session.host, &app->savestates.undo_load_spare);
}

// The spare buffer becomes the undo (and the old undo the next spare). What
// the core really wrote is the vector's size, not the size asked; with
// `captured` false there is nothing to undo to (size 0).
static void undo_load_commit(App* app, bool captured)
{
    app->savestates.undo_load_size = captured ? app->savestates.undo_load_spare.size() : 0;
    app->savestates.undo_load.swap(app->savestates.undo_load_spare);
}

// Every state load (a slot, the quick slot, a hotkey, a device) comes
// through here: the running game goes to the spare buffer first and becomes
// the undo once the load worked. The DVR's load at its cursor (PLAY FROM
// HERE) doesn't: it has its own lane.
bool load_state_keeping_undo(App* app)
{
    if (app_second_rewind_off(app))
    {
        return false;   // the callers asked app_second_refuse_rewind first
    }
    bool kept = false;
    if (game_running(app))
    {
        kept = undo_load_capture(app);
    }
    bool loaded = core_session_load_state(&app->session);
    if (loaded && kept)
    {
        undo_load_commit(app, true);
    }
    return loaded;
}

// UNDO LOAD STATE: the game back as before the last load. The state it
// replaces becomes the undo, so undoing twice is redo. False with nothing to
// undo, or when the core refused it.
static bool undo_load_state(App* app)
{
    if (!game_running(app) || app->savestates.undo_load_size == 0)
    {
        return false;
    }
    LibretroHost* host = app->session.host;
    if (app_second_rewind_off(app))
    {
        return false;   // as load_state_keeping_undo
    }
    bool kept = undo_load_capture(app);
    // A load as the player's (the rewind history jumps here, as for a slot).
    if (!libretro_host_load_state_memory(host, app->savestates.undo_load.data(), app->savestates.undo_load_size))
    {
        return false;
    }
    audio_output_clear(&app->session.audio);   // what was queued belongs to the time before
    undo_load_commit(app, kept);
    return true;
}

// The slot UNDO SAVE undoes, wherever it's asked (Andrés, 2026-12-23: QUICK
// MENU too): the one saved last in this game, the selected one until then.
static uint32_t undo_save_slot(const App* app)
{
    return app->savestates.saved_slot_known ? app->savestates.saved_slot : app->session.state_slot;
}

// UNDO SAVE STATE: `slot` swapped with its undo files.
static bool undo_save_state(App* app, uint32_t slot)
{
    char path[LIBRETRO_PATH_MAX] = {};
    if (!game_running(app) || !libretro_host_state_path(app->session.host, slot, path, sizeof(path)))
    {
        return false;
    }
    bool undone = state_undo_swap(path);
    quick_menu_refresh(&app->modes.quick_menu);
    app->savestates.quick_slot_stale = true;   // the quick slot and the undo files, read again
    return undone;
}

// An undo's card, done or NOTHING TO UNDO, from wherever it was asked (the menus
// too: Andrés, 2026-12-02).
static void report_undo_save(App* app, bool undone, uint32_t slot)
{
    if (!undone)
    {
        set_status(app, piccolo_text(&app->strings, Str::status_undo_nothing));
    }
    else
    {
        char text[128] = {};
        std::snprintf(text, sizeof(text), piccolo_text(&app->strings, Str::status_undo_save), slot);
        set_status(app, text);
    }
}

static void report_undo_load(App* app, bool undone)
{
    set_status(app, piccolo_text(&app->strings, undone ? Str::status_undo_load : Str::status_undo_nothing));
}

// ---------------------------------------------------------------------------
// SAVE STATE ON EXIT (on by default, Andrés 2026-11-26): closing a game
// (CLOSE GAME, another game, QUIT, Android sending piccolo to the background,
// where it may be killed: save_game_behind) saves its AUTO state; starting it
// again loads it, with a card, and UNDO LOAD STATE goes back to the fresh start.
// ---------------------------------------------------------------------------

// The AUTO state's file: "<game>.state.auto", next to the slots. host-libretro
// names a slot ".state<N>": slot 0's name without its digit, plus ".auto".
// It's no slot, so the slot list, QUICK MENU and FILE MANAGER's companions
// never see it.
static bool auto_state_path(const App* app, char* out, size_t out_size)
{
    char slot_path[LIBRETRO_PATH_MAX] = {};
    if (!game_running(app) || !libretro_host_state_path(app->session.host, 0, slot_path, sizeof(slot_path)))
    {
        return false;
    }
    size_t length = std::strlen(slot_path);
    if (length == 0 || slot_path[length - 1] != '0')
    {
        return false;
    }
    slot_path[length - 1] = '\0';
    int written = std::snprintf(out, out_size, "%s.auto", slot_path);
    return written > 0 && static_cast<size_t>(written) < out_size;
}

// The picture of the game as shown, at x1 (PICTURE SETTINGS' crop and aspect):
// a slot's thumbnail is made at that size; `aspect_*` gets it too (the
// CONTINUE card draws the cropped frame at that shape itself).
static StateThumbnail picture_thumbnail(const App* app, uint32_t* aspect_width, uint32_t* aspect_height)
{
    StateThumbnail thumbnail = {};
    *aspect_width = 0;
    *aspect_height = 0;
    const LibretroVideoFrame* video = &app->session.host->video;
    if (game_running(app) && video->width > 0 && video->height > 0)
    {
        ViewportInput input = {};
        input.frame_width = video->width;
        input.frame_height = video->height;
        input.core_aspect = static_cast<double>(app->session.host->av_info.geometry.aspect_ratio);
        piccolo_settings_viewport(&app->settings, &input);
        thumbnail.crop = input.crop;
        if (!viewport_picture_size(&input, 1, &thumbnail.width, &thumbnail.height))
        {
            thumbnail.width = 0;
            thumbnail.height = 0;
        }
        *aspect_width = thumbnail.width;
        *aspect_height = thumbnail.height;
    }
    return thumbnail;
}

// Before the running game stops, or while piccolo is behind Android's other
// apps (between frames): its AUTO state (SAVE STATE ON EXIT), and for the
// CONTINUE card its last frame and record (continue_card.h), even when there's
// no state to save. No state for a core
// without savestates, nor one whose states are incomplete (the card says
// START for both; an incomplete state's old file goes, so it never loads).
// Nothing for a ROLLBACK guest: what runs is the host's game, not ours.
void save_state_on_exit(App* app)
{
    if (app->session.host == nullptr || app->session.host->saves_off)
    {
        return;
    }
    char path[LIBRETRO_PATH_MAX + 8] = {};
    if (!auto_state_path(app, path, sizeof(path)))
    {
        return;
    }
    LibretroHost* host = app->session.host;
    ContinueRecord record = {};
    record.saved = ContinueSaved::off;
    bool unreadable = host_fs_access(path) == HostFsAccess::unreadable;
    if (unreadable)
    {
        // Protected, as the game's save file: nobody asked for this one to be
        // written, so what can't be read isn't written over (Andrés, 2026-12-02).
        record.saved = ContinueSaved::no_states;
        SDL_Log("Save state on exit: %s is there but unreadable, not saving over it", path);
    }
    else if (settings_get_bool(&app->settings, PICCOLO_SAVESTATE_ON_EXIT))
    {
        size_t size = libretro_host_state_size(host);
        std::vector<uint8_t> state;   // as the game closes, or minutes apart behind: not a hot path
        if ((host->serialization_quirks & RETRO_SERIALIZATION_QUIRK_INCOMPLETE) != 0)
        {
            record.saved = ContinueSaved::incomplete;
            if (host_fs_exists(path))
            {
                host_fs_remove_file(path);
            }
        }
        else if (size == 0 || !libretro_host_serialize(host, &state))
        {
            record.saved = ContinueSaved::no_states;
        }
        else if (host_fs_write_file(path, state.data(), state.size()))   // what the host filled, not the size asked before
        {
            record.saved = ContinueSaved::state;
            SDL_Log("Save state on exit: %s (%u bytes)", path, static_cast<unsigned>(state.size()));
        }
        else
        {
            record.saved = ContinueSaved::no_states;   // (logged) nothing to resume
        }
    }

    // The card's picture: the cropped frame, not scaled (sharp later).
    std::string picture = std::string(path) + ".png";
    StateThumbnail thumbnail = picture_thumbnail(app, &record.aspect_width, &record.aspect_height);
    thumbnail.native = true;
    if (thumbnail.width == 0 || !core_session_save_picture(&app->session, &thumbnail, picture.c_str()))
    {
        if (host_fs_exists(picture.c_str()))
        {
            host_fs_remove_file(picture.c_str());   // never an older game's picture
        }
    }
    record.core_path = app->files.marker_core_path;
    record.content_path = app->files.marker_content_path;
    char game[LIBRETRO_PATH_MAX] = {};
    if (record.content_path.empty() ||
        !content_archive_game_name(record.content_path.c_str(), game, sizeof(game)))
    {
        std::snprintf(game, sizeof(game), "%s", host->game_name);
    }
    record.game_name = game;
    record.core_name = host->system_info.library_name != nullptr ? host->system_info.library_name : "";
    record.state_path = path;
    record.picture_path = picture;
    // The save file a newer copy of would make resuming go back (SRAM).
    for (size_t i = 0; i < host->memory_files.size(); i++)
    {
        if (host->memory_files[i].type == RETRO_MEMORY_SAVE_RAM)
        {
            record.save_path = host->memory_files[i].path;
            break;
        }
    }
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    record.closed = static_cast<uint64_t>(now / SDL_NS_PER_SECOND);
    continue_record_closed(app, &record);
}

// piccolo is behind Android's other apps, where it may be ended without a word:
// the game's own save, whatever SAVE STATE ON EXIT says, then what closing it
// keeps. In that order, so the save is never newer than the AUTO state, which
// the CONTINUE card would take for one from elsewhere (continue_card_pick).
// Neither is written for a game that isn't ours (LibretroHost::saves_off).
// The link cable's other consoles keep their saves too.
void save_game_behind(App* app)
{
    libretro_host_save_memory(app->session.host);
    app_second_save_memory(app);
    save_state_on_exit(app);
}

// Right after a game started: its AUTO state, if it has one. The fresh start
// becomes UNDO LOAD STATE's. Said with a card (nothing else shows it).
void resume_state_on_start(App* app)
{
    char path[LIBRETRO_PATH_MAX + 8] = {};
    if (!settings_get_bool(&app->settings, PICCOLO_SAVESTATE_ON_EXIT) || !auto_state_path(app, path, sizeof(path)) ||
        !host_fs_exists(path))
    {
        return;
    }
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path, &data, &size))
    {
        set_status(app, piccolo_text(&app->strings, Str::status_resume_failed));
        return;
    }
    LibretroHost* host = app->session.host;
    bool kept = undo_load_capture(app);
    bool loaded = size > 0 && libretro_host_load_state_memory(host, data, size);
    delete[] data;
    if (!loaded)
    {
        set_status(app, piccolo_text(&app->strings, Str::status_resume_failed));
        return;
    }
    audio_output_clear(&app->session.audio);
    if (kept)
    {
        undo_load_commit(app, true);
    }
    set_status(app, piccolo_text(&app->strings, Str::status_resumed));
}

// --- The slots (GAME menu, QUICK MENU, hotkeys) -----------------------------

// Saves the session's slot with a thumbnail of the picture as shown: the
// Picture settings' crop and aspect, at x1 (core_session.h).
bool save_state_with_thumbnail(App* app)
{
    uint32_t aspect_width = 0;
    uint32_t aspect_height = 0;
    StateThumbnail thumbnail = picture_thumbnail(app, &aspect_width, &aspect_height);
    // UNDO SAVE STATE: the slot's old files moved aside first (state_undo.h).
    char path[LIBRETRO_PATH_MAX] = {};
    bool kept = game_running(app) &&
                libretro_host_state_path(app->session.host, app->session.state_slot, path, sizeof(path)) &&
                state_undo_keep(path);
    bool saved = core_session_save_state(&app->session, &thumbnail);
    if (!saved && kept)
    {
        state_undo_cancel(path);   // the slot as it was
    }
    if (saved)
    {
        app->savestates.saved_slot_known = true;
        app->savestates.saved_slot = app->session.state_slot;
    }
    quick_menu_refresh(&app->modes.quick_menu);
    app->savestates.quick_slot_stale = true;
    return saved;
}

// SAVE STATE / LOAD STATE in the selected slot and their undos, each said
// with a card wherever it was asked (Andrés, 2026-12-02): true when it
// worked. Where the UI goes afterwards is the caller's: QUICK MENU stays for
// the saves (the slot's new picture shows) and goes back to the game after
// the loads.
bool save_slot(App* app)
{
    if (!game_running(app))
    {
        return false;   // nothing to save; the session's last message is not about this
    }
    bool saved = save_state_with_thumbnail(app);
    report_session(app, saved, true);
    return saved;
}

bool load_slot(App* app)
{
    if (!game_running(app) || app_second_refuse_rewind(app))
    {
        return false;
    }
    bool loaded = load_state_keeping_undo(app);
    report_session(app, loaded, true);
    return loaded;
}

// QUICK SAVE / QUICK LOAD: the same on the quick slot, whatever slot is selected.
bool quick_save(App* app)
{
    uint32_t selected = app->session.state_slot;
    app->session.state_slot = QUICK_SLOT;
    bool saved = save_slot(app);
    app->session.state_slot = selected;
    return saved;
}

bool quick_load(App* app)
{
    uint32_t selected = app->session.state_slot;
    app->session.state_slot = QUICK_SLOT;
    bool loaded = load_slot(app);
    app->session.state_slot = selected;
    return loaded;
}

bool undo_save(App* app)
{
    uint32_t slot = undo_save_slot(app);
    bool undone = undo_save_state(app, slot);
    report_undo_save(app, undone, slot);
    return undone;
}

bool undo_load(App* app)
{
    if (app_second_refuse_rewind(app))
    {
        return false;
    }
    bool undone = undo_load_state(app);
    report_undo_load(app, undone);
    return undone;
}

// After a save, a load or their undos: MAIN MENU and SAVE SLOTS give way to the game.
static void leave_for_game(App* app)
{
    if (ui_top(&app->ui) == UiLayer::slots)
    {
        app_close(app, UiLayer::slots);   // (opened from GAME, MAIN MENU is under it)
    }
    app_leave_main_menu(app);
}

// The same from the GAME menu, the hotkeys or another device: back to the
// game when it worked.
void save_state_from(App* app)
{
    if (save_slot(app))
    {
        leave_for_game(app);
    }
}

void load_state_from(App* app)
{
    if (load_slot(app))
    {
        leave_for_game(app);
    }
}

void undo_save_from(App* app)
{
    if (undo_save(app))
    {
        leave_for_game(app);
    }
}

void undo_load_from(App* app)
{
    if (undo_load(app))
    {
        leave_for_game(app);
    }
}

// Every loop: what GAME shows of the quick slot and of UNDO SAVE STATE, read
// again only when a save, a start or the slot changed.
void savestates_update(App* app)
{
    if (app->savestates.quick_slot_stale)
    {
        // Read only after a save or a start, never every frame (a file check).
        app->savestates.quick_slot_stale = false;
        StateSlotInfo info = {};
        app->savestates.quick_slot_used = game_running(app) && core_session_slot_info(&app->session, QUICK_SLOT, &info) && info.used;
        app->savestates.undo_save_checked = UINT32_MAX;   // a save or an undo: its undo file too
    }
    if (app->savestates.undo_save_checked != undo_save_slot(app))
    {
        // GAME > UNDO SAVE STATE's slot changed, or its files did: one file check.
        app->savestates.undo_save_checked = undo_save_slot(app);
        char path[LIBRETRO_PATH_MAX] = {};
        app->savestates.undo_save_ready = game_running(app) &&
                               libretro_host_state_path(app->session.host, app->savestates.undo_save_checked, path, sizeof(path)) &&
                               state_undo_available(path);
    }
}
