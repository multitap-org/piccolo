#include "bytes_text.h"

#include <cstdio>

constexpr uint64_t KB = 1024;
constexpr uint64_t MB = 1024 * KB;
constexpr uint64_t GB = 1024 * MB;

void bytes_text(uint64_t bytes, char* out, size_t size)
{
    if (bytes >= GB)
    {
        std::snprintf(out, size, "%.1f GB", static_cast<double>(bytes) / static_cast<double>(GB));
    }
    else if (bytes >= MB)
    {
        std::snprintf(out, size, "%.1f MB", static_cast<double>(bytes) / static_cast<double>(MB));
    }
    else if (bytes >= KB)
    {
        std::snprintf(out, size, "%llu KB", static_cast<unsigned long long>((bytes + KB - 1) / KB));
    }
    else
    {
        std::snprintf(out, size, "%llu B", static_cast<unsigned long long>(bytes));
    }
}

void kbps_text(uint32_t kbps, char* out, size_t size)
{
    std::snprintf(out, size, "%.1f MBIT/S", static_cast<double>(kbps) / 1000.0);
}
