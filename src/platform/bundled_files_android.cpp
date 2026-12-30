#include "bundled_files.h"

#include <cstring>
#include <string>

#include <dlfcn.h>

#include <SDL3/SDL.h>

// The folder Android extracted our native libraries to: the one libmain.so
// was loaded from. dladdr on something inside libmain.so tells us its path.
static bool native_library_directory(std::string* directory)
{
    static const char marker = 0;
    Dl_info info = {};
    if (dladdr(&marker, &info) == 0 || info.dli_fname == nullptr)
    {
        return false;
    }
    const char* slash = std::strrchr(info.dli_fname, '/');
    if (slash == nullptr)
    {
        return false;
    }
    directory->assign(info.dli_fname, static_cast<size_t>(slash - info.dli_fname));
    return true;
}

void bundled_files_install_cores(const char* cores_directory)
{
    std::string library_directory;
    if (!native_library_directory(&library_directory))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Bundled cores: can't find the native library folder");
        return;
    }

    int count = 0;
    char** names = SDL_GlobDirectory(library_directory.c_str(), "lib*_libretro.so", 0, &count);
    if (names == nullptr)
    {
        return;
    }
    for (int i = 0; i < count; i++)
    {
        std::string from = library_directory + "/" + names[i];
        std::string to = std::string(cores_directory) + "/" + (names[i] + 3);   // without "lib"
        bundled_files_install_core(from.c_str(), to.c_str());
    }
    SDL_free(names);
}

const char* bundled_files_folder_name()
{
    const char* name = SDL_getenv("PICCOLO_FOLDER_NAME");   // set by PiccoloActivity
    return (name != nullptr && name[0] != '\0') ? name : "piccolo";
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
