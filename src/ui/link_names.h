#pragma once

// The link cable's consoles by name (Andrés, 2026-12-08): the system plus the
// console's number, never a generic CONSOLE 2. Short where room is scarce
// (PORT MANAGER's button, a game's corner: GBA 2), long where there is room
// (a window's or dialog's title: GAME BOY ADVANCE 2, "aqui no hace falta
// abreviar"). System names aren't translated.
//
// The system comes from the game's link protocol (gba-sio, gb-sio), then its
// file's extension (a Game Boy Color game on a gb-sio cable is a GBC); a core
// this table doesn't know goes by its own name.

#include <cstddef>
#include <cstdint>

struct LinkNames
{
    const char* short_name = "";   // GBA
    const char* long_name = "";    // GAME BOY ADVANCE
};

// `protocol` as the core said ("" until it did), `game_path` console 1's game,
// `core_name` its core's ("Gambatte Link"): the fallback, upper-cased into
// `fallback` (which must outlive the result).
LinkNames link_names_for(const char* protocol, const char* game_path, const char* core_name, char* fallback,
                         size_t fallback_size);

// "GBA 2" or "GAME BOY ADVANCE 2" into `out`.
void link_names_console(const LinkNames* names, uint32_t console, bool long_form, char* out, size_t out_size);
