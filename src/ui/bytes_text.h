#pragma once

// Sizes and speeds as every window writes them (FILE MANAGER, CORE MANAGER,
// NETWORK), with no GUI.

#include <cstddef>
#include <cstdint>

// "512 B", "119 KB" (rounded up), "8.0 MB", "1.2 GB": 1024 of each make the next.
void bytes_text(uint64_t bytes, char* out, size_t size);
// "95.0 MBIT/S".
void kbps_text(uint32_t kbps, char* out, size_t size);
