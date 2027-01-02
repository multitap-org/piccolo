#pragma once

// Where a link cable console keeps its save (save RAM, RTC, and the files its
// core writes by itself) (Andrés, 2026-12-16; 2027-01-02: "al reves:
// SAVES/core/console 2"). A game has four saves (save_files.h): save 1 in its
// folder, <saves>/<SCOPED SAVES' folder>; saves 2 to 4 inside it, in "console
// 2" to "console 4":
//   - the SAME GAME as console 1: console N takes save N; when another console
//     has it (console 1 may be playing save 2), the first free one, and save 1,
//     the one played alone, only when no other is left;
//   - a DIFFERENT GAME: SAVE FILE asks which (app_save_file.h), its save N at
//     first.
// Two consoles never write one file. Savestates are always per console
// (<states>/console N), not decided here.
//
// Before 2027-01-02 a console's folder was <saves>/console N, with the core's
// inside. A save there is copied the first time its console starts
// (link_saves_bring); the old one stays.

#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t LINK_SAVES_COUNT = 4;   // a game's saves, and the most consoles

// The save (1 to 4) console `console` takes of `game`, whose save 1 is in
// `folder` (inside <saves>). `taken`: the saves the other running consoles
// have, console 1's included (link_saves_name).
uint32_t link_saves_choose(const std::string* folder, const char* game, uint32_t console, const std::vector<std::string>* taken);

// Save `number`'s folder: `folder` itself for save 1.
std::string link_saves_folder(const std::string* folder, uint32_t number);

// A save, to compare with another: "<folder>/<game>" in lower case (on
// Windows and macOS "Ruby" and "ruby" are one file).
std::string link_saves_name(const std::string* folder, const char* game);

// <directory>/console N.
std::string link_saves_own_directory(const char* directory, uint32_t console);

// Copies a save file over `to`, which is never left half-written. Makes its folder.
bool link_saves_copy_file(const char* from, const char* to);

// The console has a save of `game` where consoles kept them before: in
// <saves>/console N/<core>, or in <saves>/console N when the core wrote it.
bool link_saves_has_old(const char* saves_directory, uint32_t console, const char* core, const char* game);

// Copies that one to <saves>/<folder>, a console's own, when there is none of
// `game` there. False when a file couldn't be copied: nothing is left there
// then, so the next start tries again.
bool link_saves_bring(const char* saves_directory, uint32_t console, const char* core, const std::string* folder, const char* game);
