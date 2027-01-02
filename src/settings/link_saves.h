#pragma once

// Where a link cable console keeps its save (save RAM, RTC, and the files its
// core writes by itself) (Andrés, 2026-12-16; 2027-01-02: "al reves:
// SAVES/core/console 2"):
//   - the SAME GAME as console 1: a folder of its own inside the game's,
//     <saves>/<SCOPED SAVES' folder>/console N, never console 1's save;
//   - a DIFFERENT GAME: that game's normal save, the one it has when played
//     alone as console 1;
//   - a different game whose normal save another running console has (consoles
//     2 and 3 both picked it, or it is another file with the name of console
//     1's game): a folder of its own too, so two never write one file.
// Savestates are always per console (<states>/console N), not decided here.
//
// Before 2027-01-02 a console's folder was <saves>/console N, with the core's
// inside. A save there is copied the first time its console starts
// (link_saves_bring); the old one stays.

#include <cstdint>
#include <string>
#include <vector>

struct LinkSaves
{
    bool        normal = false;   // its game's normal save
    std::string folder;           // inside <saves>
};

// `folder`: the one its game's normal save goes in, inside <saves> (SCOPED
// SAVES', and its own for a game of another device that has one). `game`: the
// game's name, as its save has it. `taken`: the normal saves the other running
// consoles have, console 1's included (link_saves_name).
LinkSaves link_saves_choose(const std::string* folder, const char* game, uint32_t console, const std::vector<std::string>* taken);

// A normal save, to compare with another: "<folder>/<game>" in lower case (on
// Windows and macOS "Ruby" and "ruby" are one file).
std::string link_saves_name(const std::string* folder, const char* game);

// <directory>/console N.
std::string link_saves_own_directory(const char* directory, uint32_t console);

// COPY GBA 1'S SAVE TO THE OTHERS (the LINK CABLE widget; Andrés, 2026-12-16):
// where console `console`, on the same game, keeps its copy of console 1's save
// file `path`. "" when `path` has no folder.
std::string link_saves_copy_path(uint32_t console, const std::string* path);

// Copies a save file over `to`, which is never left half-written. Makes its folder.
bool link_saves_copy_file(const char* from, const char* to);

// The console has a save of `game` where consoles kept them before: in
// <saves>/console N/<core>, or in <saves>/console N when the core wrote it.
bool link_saves_has_old(const char* saves_directory, uint32_t console, const char* core, const char* game);

// Copies that one to <saves>/<folder>, a console's own, when there is none of
// `game` there. False when a file couldn't be copied: nothing is left there
// then, so the next start tries again.
bool link_saves_bring(const char* saves_directory, uint32_t console, const char* core, const std::string* folder, const char* game);
