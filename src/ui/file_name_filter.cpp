#include "file_name_filter.h"

#include <cstddef>

#include <SDL3/SDL.h>

bool file_name_matches(const char* name, const char* filter)
{
    if (filter[0] == '\0')
    {
        return true;
    }
    for (size_t start = 0; name[start] != '\0'; start++)
    {
        size_t i = 0;
        while (filter[i] != '\0' && name[start + i] != '\0' &&
               SDL_tolower(static_cast<unsigned char>(name[start + i])) == SDL_tolower(static_cast<unsigned char>(filter[i])))
        {
            i++;
        }
        if (filter[i] == '\0')
        {
            return true;
        }
    }
    return false;
}
