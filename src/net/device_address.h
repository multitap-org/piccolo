#pragma once

// The address of a game that lives on another device (Andrés, 2027-01-01):
//
//   device:<its public key, 64 hex digits>/ROMS/gba/Metroid Fusion.gba
//
// A content path like the others: RECENT, CONTINUE and the running marker keep
// it, and "...pack.zip#Game.gba" works too. Only what starts a game turns it
// into the file in the content cache (device_game.h). The key and not the
// name: a device that is renamed is still the same one.

#include <cstdint>
#include <string>

#include "net_trust.h"   // NET_KEY_SIZE

// Is `content_path` one of these?
bool device_address_is(const char* content_path);

// The address of `path` (a shared path, "ROMS/gba/Game.gba") on the device with `key`.
std::string device_address_make(const uint8_t* key, const char* path);

// Every game of that device starts with this.
std::string device_address_prefix(const uint8_t* key);

// The device's key alone: also in "device:<key>", the device itself. False if
// there is none.
bool device_address_key(const char* address, uint8_t* key);

// The device's key and the path on it. False if it isn't a whole address.
bool device_address_split(const char* address, uint8_t* key, std::string* path);

// For the log: "/ROMS/gba/Metroid Fusion.gba", without the device's key.
const char* device_address_log_path(const char* address);
