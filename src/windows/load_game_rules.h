#pragma once

// LOAD GAME on a phone or a console asks for the core after the file (Andrés,
// 2026-12-02): which cores open a file, what LOAD finds in an archive, which
// cores start alone. No GUI (tests/load_game_rules_test.cpp).
//
// TODO (later, Andrés): remember the core picked for a file.
// An archive with one game inside is that game; with any other number, the
// cores that take archives whole, or BROWSE ARCHIVE (Andrés, 2026-12-02).

#include <cstdint>
#include <string>
#include <vector>

#include "archive.h"
#include "core_catalog.h"

// Some usable core opens a file with this name.
bool load_game_opens(const CoreCatalog* catalog, const char* name);
// The usable cores that do (indices into the catalog, in its order); every
// usable core when none does (SHOW ALL FILES lists such files).
void load_game_cores_for(const CoreCatalog* catalog, const char* name, std::vector<int32_t>* cores);
// The usable cores that take an archive with this name whole (arcade).
void load_game_archive_cores(const CoreCatalog* catalog, const char* name, std::vector<int32_t>* cores);
// The usable cores that start without a game.
void load_game_standalone(const CoreCatalog* catalog, std::vector<int32_t>* cores);
// `path` with its start cut ("...OS/GAMES") so that it fits in `room`, whole when
// it does: the folder's own name is always read. `measure(user, text)` is its width.
typedef float (*LoadGameMeasure)(const void* user, const char* text);
std::string load_game_path_end(const char* path, float room, LoadGameMeasure measure, const void* user);
// How many files in an archive some core opens, and the one in `single` when
// there's exactly one (else it's emptied).
int32_t load_game_archive_files(const CoreCatalog* catalog, const std::vector<ArchiveEntry>* entries, std::string* single);
