#pragma once

// The saves of games that live on another device (Andrés, 2027-01-01: "los
// saves locales pero se copian si existen"). They are this device's own, where
// a local game's would be; device_game.h copies the other device's once, while
// there is none here.
//
// A save is named after its game, so two devices with a different "Tetris.gb"
// would share one. device_saves.cfg (in the settings folder) remembers which
// game each name belongs to: another game with a name already taken gets a
// folder of its own, named after its device. With any core: SCOPED SAVES may
// put the saves of all of them in one folder. The same game on two devices
// shares its saves. A local game isn't in it: it shares the save of its name,
// as two local folders do.

#include <cstdint>
#include <string>
#include <vector>

// In the settings folder. It is about this device's saves: another device's
// must never take its place (app_share.cpp keeps it out of CONFIG).
constexpr const char* DEVICE_SAVES_FILE = "device_saves.cfg";

struct DeviceSavesGame
{
    std::string core;      // its short name: each core has its own record
    std::string address;   // device_address.h
    std::string name;      // the game's, which its saves get
    std::string content;   // what tells the game from another: a hash of its files
    std::string device_name;
};

// The folder `game`'s saves and states go in, inside the ordinary ones: "" or a
// name of its own. Remembered in the file at `path`, so it is always the same.
// False when that file is there but can't be read, or a game new to it can't
// be written: no folder is guessed then (it could be another game's, and its
// save would be written over), and the file stays as it is.
bool device_saves_folder(const char* path, const DeviceSavesGame* game, std::string* folder);

// Is the file `name` a save of `game`, and not of "game 2" nor a savestate?
// `end` (may be nullptr) is what comes after the game's name (".srm", ".rtc",
// ".0.mcr").
bool device_saves_is_save(const char* name, const char* game, std::string* end);

// Does `folder` hold any save of `game`? A folder that is there but can't be
// read counts as one that does: what can't be seen is never written over.
bool device_saves_has_any(const char* folder, const char* game);

// Where the other device may keep the saves, inside its SAVES, in the order
// they are looked for: as they are here (`own`: SCOPED SAVES' folder), then by
// core, by the game's folder, all together and by game.
void device_saves_places(const char* own, const char* core, const char* folder, const char* game,
                         std::vector<std::string>* places);
