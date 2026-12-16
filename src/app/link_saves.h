#pragma once

// Where a link cable console keeps its SRAM (save RAM, RTC) (Andrés,
// 2026-12-16):
//   - the SAME GAME as console 1 (also a DIFFERENT GAME pick that is the very
//     file console 1 runs): its own folder, <saves>/console N, never console 1's
//     save;
//   - a DIFFERENT GAME: that game's normal save, <saves> itself (the host adds
//     <core>/<game>.srm), the one it gets when played alone as console 1: it
//     loads it if it's there and writes there;
//   - a different game another running console already keeps there (consoles
//     2 and 3 both picked it): its own folder, so two never write one file.
// Savestates are always per console (<states>/console N), not decided here.
//
// Plain data, no App or files: the app (app_second.cpp) gives the games as
// keys, resolved paths ("archive.zip#member" with the archive's path resolved).

#include <cstdint>
#include <string>
#include <vector>

enum class LinkSavesKind
{
    own,          // <saves>/console N: the same game as console 1
    game,         // <saves>: the game's normal save
    own_shared,   // <saves>/console N: another console keeps the game's normal save
};

struct LinkSaves
{
    LinkSavesKind kind = LinkSavesKind::own;
    std::string   saves_directory;
};

// `game`: console `console`'s game key, `first_game`: console 1's.
// `taken`: the keys of the other running consoles that keep their game's
// normal save (kind game).
LinkSaves link_saves_choose(const char* saves_directory, uint32_t console, const std::string* game,
                            const std::string* first_game, const std::vector<std::string>* taken);

// <saves>/console N.
std::string link_saves_own_directory(const char* directory, uint32_t console);

// COPY GBA 1'S SAVE TO THE OTHERS (the LINK CABLE widget; Andrés,
// 2026-12-16): where console `console`, on the same game, keeps its copy of
// console 1's save file `path` (<saves>/<core>/<game>.srm becomes
// <saves>/console N/<core>/<game>.srm). "" when `path` isn't in <saves>.
std::string link_saves_copy_path(const char* saves_directory, uint32_t console, const std::string* path);
