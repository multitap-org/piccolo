#include "platform.h"

bool platform_local_time(std::time_t time, std::tm* out)
{
#if defined(SDL_PLATFORM_WINDOWS)
    return localtime_s(out, &time) == 0;
#else
    return localtime_r(&time, out) != nullptr;
#endif
}
