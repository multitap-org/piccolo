#pragma once

// LOAD GAME on a phone or a console asks for the core after the file (Andrés,
// 2026-12-02): which cores open a file, what LOAD finds in an archive, which
// cores start alone. No GUI (tests/load_game_rules_test.cpp).
//
// TODO (later, Andrés): remember the core picked for a file.

#include <cstdint>
#include <string>
#include <vector>

#include "archive.h"
#include "core_catalog.h"

// A core LOAD GAME offers: usable, and not a standalone one (it starts
// without a game and names no file it loads: GAME > START CORE starts it).
// One that does both (DOSBox) loads games here (Andrés, 2026-12-15).
bool load_game_loads_games(const LibretroCoreInfo* info);
// Some core that loads games opens a file with this name.
bool load_game_opens(const CoreCatalog* catalog, const char* name);
// The cores that load games and open it (indices into the catalog, in its
// order); every core that loads games when none does (SHOW ALL FILES lists such files).
void load_game_cores_for(const CoreCatalog* catalog, const char* name, std::vector<int32_t>* cores);
// The cores that load games and take an archive with this name whole (arcade).
void load_game_archive_cores(const CoreCatalog* catalog, const char* name, std::vector<int32_t>* cores);
// A core to choose from, by its file: the catalog may be read again while the
// question is up (a core installed or updated), and its order changes then.
struct LoadGameCore
{
    std::string path;
    std::string name;
    std::string version;
};
// `cores` (indices into the catalog) as choices, `last_core`'s file first.
void load_game_core_choices(const CoreCatalog* catalog, const std::vector<int32_t>* cores, const char* last_core,
                            std::vector<LoadGameCore>* choices);
// The usable cores that start without a game (STANDALONE CORES, START CORE;
// DOSBox too).
void load_game_standalone(const CoreCatalog* catalog, std::vector<int32_t>* cores);
bool load_game_any_standalone(const CoreCatalog* catalog);   // is there one?
// `path` with its start cut ("...OS/GAMES") so that it fits in `room`, whole when
// it does: the folder's own name is always read. `measure(user, text)` is its width.
// (Only load_game_page.cpp draws with it; it's here for its test.)
typedef float (*LoadGameMeasure)(const void* user, const char* text);
void load_game_path_end(const char* path, float room, LoadGameMeasure measure, const void* user, char* out, size_t size);
// How many files in an archive some core opens, and the one in `single` when
// there's exactly one (else it's emptied). An archive with one game inside is
// that game; with any other number, the cores that take archives whole, or
// BROWSE ARCHIVE (Andrés, 2026-12-02).
int32_t load_game_archive_files(const CoreCatalog* catalog, const std::vector<ArchiveEntry>* entries, std::string* single);
