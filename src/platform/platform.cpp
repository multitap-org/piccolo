#include "platform.h"

#if defined(SDL_PLATFORM_WINDOWS)
#include <windows.h>
#elif !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_EMSCRIPTEN)
#include <unistd.h>
#endif

bool platform_local_time(std::time_t time, std::tm* out)
{
#if defined(SDL_PLATFORM_WINDOWS)
    return localtime_s(out, &time) == 0;
#else
    return localtime_r(&time, out) != nullptr;
#endif
}

bool platform_host_name(char* out, size_t capacity)
{
    if (capacity == 0)
    {
        return false;
    }
    out[0] = '\0';
#if defined(SDL_PLATFORM_WINDOWS)
    DWORD size = static_cast<DWORD>(capacity);   // in characters, the end included
    if (GetComputerNameA(out, &size) == 0)
    {
        out[0] = '\0';
    }
#elif !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_EMSCRIPTEN)
    if (gethostname(out, capacity) != 0)
    {
        out[0] = '\0';
    }
    out[capacity - 1] = '\0';   // (a cut name is not ended by gethostname)
#endif
    return out[0] != '\0';
}
