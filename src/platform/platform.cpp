#include "platform.h"

#include <cctype>
#include <cstdio>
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

#if defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)
// The first line of a small file the kernel shows (/proc, /sys): "" when it
// isn't there. Plain stdio: these files say a size they don't have, so a
// whole-file read (host_fs) can't be used on them.
static void read_firmware_text(const char* path, char* out, size_t capacity)
{
    out[0] = '\0';
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr)
    {
        return;
    }
    size_t length = std::fread(out, 1, capacity - 1, file);
    std::fclose(file);
    out[length] = '\0';
    // The device tree ends it with a NUL, DMI with a newline.
    for (size_t i = 0; i < length; i++)
    {
        if (out[i] == '\n' || out[i] == '\r')
        {
            out[i] = '\0';
            break;
        }
    }
}
#endif

void platform_read_device(PlatformDevice* device)
{
    const char* gamepad = std::getenv("PICCOLO_DEVICE_GAMEPAD");
    const char* maker = std::getenv("PICCOLO_DEVICE_MAKER");
    const char* model = std::getenv("PICCOLO_DEVICE_MODEL");
    device->built_in_gamepad = gamepad != nullptr && std::strcmp(gamepad, "1") == 0;
    std::snprintf(device->maker, sizeof(device->maker), "%s", maker != nullptr ? maker : "");
    std::snprintf(device->model, sizeof(device->model), "%s", model != nullptr ? model : "");
#if defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)
    // A board (the Orange Pi) names itself in the device tree, maker and model
    // in one ("Xunlong Orange Pi 5 Plus"); a PC through DMI.
    read_firmware_text("/proc/device-tree/model", device->model, sizeof(device->model));
    if (device->model[0] == '\0')
    {
        read_firmware_text("/sys/class/dmi/id/sys_vendor", device->maker, sizeof(device->maker));
        read_firmware_text("/sys/class/dmi/id/product_name", device->model, sizeof(device->model));
    }
#endif
}
