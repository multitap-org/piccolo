#include "platform.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

bool platform_local_time(std::time_t time, std::tm* out)
{
#if defined(SDL_PLATFORM_WINDOWS)
    return localtime_s(out, &time) == 0;
#else
    return localtime_r(&time, out) != nullptr;
#endif
}

// The same text, whatever its case (ASCII: makers and models).
static bool same_name(const char* a, const char* b)
{
    size_t i = 0;
    while (a[i] != '\0' && b[i] != '\0')
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
        {
            return false;
        }
        i++;
    }
    return a[i] == b[i];
}

bool platform_is_console(const PlatformDevice* device)
{
    // The SHIELD Portable: its gamepad may not say it's built in.
    bool known = same_name(device->maker, "NVIDIA") && same_name(device->model, "SHIELD Portable");
    return device->tv || device->built_in_gamepad || known;
}

void platform_read_device(PlatformDevice* device)
{
    const char* gamepad = std::getenv("PICCOLO_DEVICE_GAMEPAD");
    const char* maker = std::getenv("PICCOLO_DEVICE_MAKER");
    const char* model = std::getenv("PICCOLO_DEVICE_MODEL");
    device->built_in_gamepad = gamepad != nullptr && std::strcmp(gamepad, "1") == 0;
    device->maker = maker != nullptr ? maker : "";
    device->model = model != nullptr ? model : "";
}
