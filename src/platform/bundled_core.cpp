#include "bundled_files.h"

#include <cstdint>
#include <cstring>

#include "host_fs.h"
#include "host_log.h"

// One core copied out of piccolo's package: the same on every platform that
// has them as files (bundled_files.cpp, bundled_files_android.cpp).

static bool file_has_contents(const char* path, const uint8_t* data, size_t size)
{
    uint8_t* existing = nullptr;
    size_t existing_size = 0;
    if (!host_fs_exists(path) || !host_fs_read_file(path, &existing, &existing_size))
    {
        return false;
    }
    bool same = existing_size == size && std::memcmp(existing, data, size) == 0;
    delete[] existing;
    return same;
}

void bundled_files_install_core(const char* from, const char* to)
{
    // Read and written whole (host_fs_copy keeps existing files): a newer
    // package must replace the old copy. host_fs_write_file writes atomically.
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(from, &data, &size))
    {
        return;
    }
    if (!file_has_contents(to, data, size) && host_fs_write_file(to, data, size))
    {
        host_log(LogLevel::info, "Bundled core: %s", to);
    }
    delete[] data;
}
