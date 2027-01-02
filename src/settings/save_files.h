#pragma once

// SAVE FILE (Andrés, 2027-01-02, mockup save-file): each game has four saves,
// and one of them is in use. Save 1 is where the game's save always was,
// <saves>/<SCOPED SAVES' folder>; saves 2 to 4 are folders inside it, the same
// ones the link cable's consoles use ("console 2"), so what console 2 played
// is save 2 when the game is played alone:
//
//   SAVES/mgba_link/Ruby.srm              save 1
//   SAVES/mgba_link/console 2/Ruby.srm    save 2
//
// A save is every file there named after the game (device_saves_is_save).
// save_files.cfg, in the settings folder, remembers for each game which save
// was used last, and for each save where it came from.
//
// A save of the same game may be elsewhere in SAVES: another core's, or this
// one's from before SCOPED SAVES changed. Those can be copied here, and when
// the newest is newer than the one in use, opening the game asks. Another
// core's save is its .srm alone: what a core writes by itself, and its clock,
// only that core reads (a core and its "_link" twin are one for this).
//
// No GUI here, and nothing of the app.

#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t SAVE_FILES_COUNT = 4;

// In the settings folder. About this device's saves, as device_saves.cfg
// (app_share.cpp keeps it out of CONFIG).
constexpr const char* SAVE_FILES_RECORD = "save_files.cfg";

struct SaveGame
{
    std::string directory;      // SAVES ("": saves aren't kept)
    std::string folder;         // inside it: save 1's
    std::string core;           // the core's short name
    std::string name;           // the game's, as its saves have it
    bool        alone = false;  // its folder is its own because another game has its name: no save elsewhere is known to be its
    std::string states;         // the savestates' folder of this core; "": its AUTO states aren't used
};

enum class SaveOrigin
{
    here,      // started on this device
    console,   // by console `console` of the link cable
    copy,      // copied from the save in `from`
    device,    // copied from the device `from`
};

struct SaveFile
{
    bool        used = false;
    bool        resumes = false;   // no save, but an AUTO state: a game played without saving
    uint64_t    modified = 0;      // seconds since 1970
    SaveOrigin  origin = SaveOrigin::here;
    uint32_t    console = 0;
    std::string from;              // copy: a folder in SAVES; device: its name
};

// A save of the game somewhere in SAVES.
struct SaveSource
{
    std::string folder;          // inside SAVES ("": SAVES itself)
    uint32_t    number = 1;      // which save it is there
    std::string owner;           // the core it is of: the first part of its folder ("" in SAVES itself)
    uint64_t    modified = 0;
};

// Save `number`'s folder inside SAVES, and its part after save 1's ("" for
// save 1): CoreSession::save_folder.
std::string save_files_folder(const SaveGame* game, uint32_t number);
std::string save_files_own_folder(uint32_t number);

// The four as they are now (`files`: SAVE_FILES_COUNT of them).
void save_files_read(const char* record, const SaveGame* game, SaveFile* files);
// The save used last: the one the game starts with.
uint32_t save_files_last(const char* record, const SaveGame* game);

// The next start is with save `number`.
void save_files_use(const char* record, const SaveGame* game, uint32_t number);

// The game starts with save `number`: it is the last one from now on. Returns
// false when its AUTO state must not be loaded: the save was copied there, or
// NEW chosen, since that state was made.
bool save_files_start(const char* record, const SaveGame* game, uint32_t number);
// A link cable's console starts with it (the game's last save doesn't change).
void save_files_start_console(const char* record, const SaveGame* game, uint32_t number, uint32_t console);
// NEW: save `number`, empty, for a game from its beginning.
void save_files_new(const char* record, const SaveGame* game, uint32_t number);
// Save `number` came from the device `name` (device_game.h copied it).
void save_files_from_device(const char* record, const SaveGame* game, uint32_t number, const char* name);

// Every save of the game in SAVES, its own four too, the newest first.
void save_files_sources(const SaveGame* game, std::vector<SaveSource>* sources);

// Is there a save elsewhere newer than the one the game would start with (or
// any, when that one is empty)? Only the save used last in each place counts,
// not what a console played; nor one equal to a save here, nor one the player
// already said no to (save_files_decline) and that didn't change since.
bool save_files_newer(const char* record, const SaveGame* game, SaveSource* newer);
void save_files_decline(const char* record, const SaveGame* game, const SaveSource* source);

// Where a copy of `source` goes: over the save that is the same one further
// back (either was copied from the other, and it hasn't changed since:
// `updates`), else the first empty save. 0: the four are used.
uint32_t save_files_place_for(const char* record, const SaveGame* game, const SaveSource* source, bool* updates);

// Copies it over save `number`, with its date. False when a file couldn't be
// copied; an empty save stays empty then.
bool save_files_copy(const char* record, const SaveGame* game, const SaveSource* source, uint32_t number);
