#include "bundled_files.h"

#include <string>

#include <SDL3/SDL.h>

#include "host_fs.h"

// Desktop: the shipped files are next to the program. Cores shipped with it
// (Test libretro) are in <program folder>/cores. When that already is piccolo's
// cores folder (Windows portable, piccolo copied to ~/.local/share/piccolo)
// there's nothing to do; otherwise (Flatpak: /app/lib/piccolo/cores, read only)
// they're copied into piccolo's cores folder so the catalog lists them.

void bundled_files_install_cores(const char* cores_directory)
{
    const char* program_folder = SDL_GetBasePath();   // ends with a separator; SDL owns it
    if (program_folder == nullptr)
    {
        return;
    }
    std::string bundled = std::string(program_folder) + "cores";
    std::string target = cores_directory;
    host_fs_forward_slashes(bundled.data());
    host_fs_forward_slashes(target.data());
    if (bundled == target)
    {
        return;
    }

    int count = 0;
    char** names = SDL_GlobDirectory(bundled.c_str(), "*_libretro.*", 0, &count);
    if (names == nullptr)
    {
        return;   // no bundled cores folder
    }
    for (int i = 0; i < count; i++)
    {
        std::string from = bundled + "/" + names[i];
        std::string to = target + "/" + names[i];
        bundled_files_install_core(from.c_str(), to.c_str());
    }
    SDL_free(names);
}

const char* bundled_files_folder_name()
{
    return "piccolo";
}

const char* bundled_files_linked_core()
{
    return "";
}

uint32_t bundled_files_linked_consoles()
{
    return 0;
}

const char* bundled_files_console_core(uint32_t console)
{
    (void)console;
    return "";
}
