#pragma once

// Netplay PASSTHROUGH mode's plumbing between the network and the game's core, the
// same on the host (app_guest.cpp) and on a guest
// (app_join.cpp): host-libretro's netpacket goes out through a service's
// link pipe (frontends-common's net_link_pipe.h), and what the pipe's sink
// gets goes into the link session (libretro_netpacket.h).
//
// Threads and locks (both libraries' rules):
// - The sink runs on the network thread holding the service's lock: it only
//   calls libretro_netpacket_net_receive / _net_peer, which take the link
//   session's lock briefly, and returns.
// - host-libretro's send runs on the game's thread holding the session's
//   lock: it only calls net_link_pipe_send (the pipe's own leaf lock).
// - netplay_link_on / _off run on the main thread, holding neither lock.
//   Off empties the sink first, then clears the session's net: once it
//   returns nothing calls into what the session or the pipe point at.

#include <cstdint>
#include <string>

#include "libretro_host.h"
#include "libretro_link_session.h"
#include "libretro_netpacket.h"
#include "net_guest.h"
#include "net_link_pipe.h"

// The game's core as a netplay room says it: its library_name and version
// (retro_system_info) and `build` (the downloader's build id, "" unknown).
// False when a text can't travel (too long, not printable ASCII).
bool netplay_link_core(const LibretroHost* host, const char* build, NetGuestCore* core);

// The game that runs as a ROLLBACK room says it: its file's CRC-32 and size
// (of a disc image, the first NETPLAY_GAME_CRC_BYTES: enough to tell two
// apart, and quick) and its name. Reads the file when the core loaded it by itself.
constexpr size_t NETPLAY_GAME_CRC_BYTES = 32 * 1024 * 1024;
bool netplay_link_game(const LibretroHost* host, NetGuestGame* game);
// The same of a file that doesn't run: as the core would get it, so not a path into an archive.
bool netplay_link_file_game(const char* path, const char* name, NetGuestGame* game);

// The core downloader's build id of the core file `file_name` in
// `cores_directory` (its installed.cfg), read from disk: the downloader
// itself reads that list only once CORE MANAGER opens. "" when unknown (a
// core put there by hand).
std::string netplay_link_installed_build(const char* cores_directory, const char* file_name);

// The game's netpacket goes over the network: as `role` (server: client 0,
// the host's own game; client: the seat `self`), sent through `pipe`, and
// what `pipe` brings goes into `session`. False (logged) when the session
// refused it.
bool netplay_link_on(LibretroLinkSession* session, NetLinkPipe* pipe, LibretroNetpacketRole role, uint16_t self);
// The network is gone for the game: the sink emptied, then the session's net cleared.
void netplay_link_off(LibretroLinkSession* session, NetLinkPipe* pipe);
