#pragma once

// The other files a game needs: a disc's sheet names its tracks, a playlist
// its discs, and some files go with the game by their names alone. For a game
// copied from another device, which needs all of them (device_game.h). No disk
// and no network here: text in, names out.

#include <cstddef>
#include <string>
#include <vector>

// Must `name` be read to know its files (.cue, .gdi, .m3u)?
bool game_file_list_has_text(const char* name);

// The files `name` can't do without, added to `names` as the core will look
// for them: beside `name`, with '/' between folders. `text` is the file's (only
// for game_file_list_has_text; else unused).
void game_file_list_needed(const char* name, const char* text, size_t size, std::vector<std::string>* names);

// The files among `beside` (the names in its folder) that go with `name` if
// they are there: a CloneCD's .sub, a protected disc's .sbi, an MSU-1 game's
// .msu and its tracks.
void game_file_list_companions(const char* name, const std::vector<std::string>* beside,
                               std::vector<std::string>* names);

// May a name out of such a list be asked for? Not an absolute path, nor one
// that leaves the game's folder: a list comes from another device.
bool game_file_list_inside(const char* name);
