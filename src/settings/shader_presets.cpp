#include "shader_presets.h"

#include <algorithm>

#include <SDL3/SDL.h>

#include "host_fs.h"

void shader_presets_folders(const char* root, const char* shipped, bool gl, std::vector<std::string>* folders)
{
    folders->clear();
    if (root[0] != '\0')
    {
        std::string user = std::string(root) + "/shaders";
        folders->push_back(user);
        folders->push_back(user + "/presets");
        if (gl)
        {
            folders->push_back(user + "/gl");
            folders->push_back(user + "/gl/presets");
        }
    }
    std::string presets = std::string(shipped) + (gl ? "shaders/gl/presets" : "shaders/presets");
    host_fs_forward_slashes(presets.data());
    folders->push_back(presets);
}

static bool has_extension(const std::string* name, const char* extension)
{
    size_t length = SDL_strlen(extension);
    return name->size() > length && SDL_strcasecmp(name->c_str() + name->size() - length, extension) == 0;
}

// piccolo's own presets (pass 0, the final scale) may be replaced there too:
// not a choice in the list.
static bool is_own_preset(const std::string* name)
{
    static const char* const OWN[] = {"pass0.", "scale-nearest.", "scale-bilinear.", "scale-sharp-bilinear."};
    for (size_t i = 0; i < sizeof(OWN) / sizeof(OWN[0]); i++)
    {
        if (SDL_strncasecmp(name->c_str(), OWN[i], SDL_strlen(OWN[i])) == 0)
        {
            return true;
        }
    }
    return false;
}

static bool same_name(const ShaderPresetFile* a, const std::string* name)
{
    return SDL_strcasecmp(a->name.c_str(), name->c_str()) == 0;
}

// The presets of one folder; the names already there (an earlier folder's) stay.
static void add_presets(const std::string* folder, const char* below, const char* extension,
                        std::vector<ShaderPresetFile>* presets)
{
    std::vector<HostFsEntry> entries;
    std::string path = below[0] != '\0' ? *folder + "/" + below : *folder;
    if (!host_fs_is_directory(path.c_str()) || !host_fs_list_entries(path.c_str(), &entries))
    {
        return;
    }
    for (size_t i = 0; i < entries.size(); i++)
    {
        const std::string* file = &entries[i].name;
        if (entries[i].is_directory)
        {
            if (below[0] == '\0')
            {
                add_presets(folder, file->c_str(), extension, presets);
            }
            continue;
        }
        if (!has_extension(file, extension) || (below[0] == '\0' && is_own_preset(file)))
        {
            continue;
        }
        ShaderPresetFile preset;
        preset.name = below[0] != '\0' ? std::string(below) + "/" + *file : *file;
        preset.path = path + "/" + *file;
        bool there = false;
        for (size_t p = 0; p < presets->size() && !there; p++)
        {
            there = same_name(&(*presets)[p], &preset.name);
        }
        if (!there)
        {
            presets->push_back(preset);
        }
    }
}

static bool name_before(const ShaderPresetFile& a, const ShaderPresetFile& b)
{
    return SDL_strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
}

// "presets/x.slangp" under shaders/ is the same file as "x.slangp" under
// shaders/presets: a folder that is one of the list's own isn't read twice.
static void drop_nested(const std::vector<std::string>* folders, size_t current, std::vector<ShaderPresetFile>* presets)
{
    for (size_t p = presets->size(); p > 0; p--)
    {
        for (size_t f = 0; f < folders->size(); f++)
        {
            const std::string* folder = &(*folders)[f];
            const std::string* path = &(*presets)[p - 1].path;
            bool inside = f != current && folder->size() > (*folders)[current].size() &&
                          path->compare(0, folder->size() + 1, *folder + "/") == 0;
            if (inside)
            {
                presets->erase(presets->begin() + static_cast<std::ptrdiff_t>(p - 1));
                break;
            }
        }
    }
}

void shader_presets_list(const std::vector<std::string>* folders, const char* extension, size_t max,
                         std::vector<ShaderPresetFile>* presets)
{
    presets->clear();
    for (size_t f = 0; f < folders->size(); f++)
    {
        std::vector<ShaderPresetFile> found;
        add_presets(&(*folders)[f], "", extension, &found);
        drop_nested(folders, f, &found);
        for (size_t i = 0; i < found.size(); i++)
        {
            bool there = false;
            for (size_t p = 0; p < presets->size() && !there; p++)
            {
                there = same_name(&(*presets)[p], &found[i].name);
            }
            if (!there)
            {
                presets->push_back(found[i]);
            }
        }
    }
    std::sort(presets->begin(), presets->end(), name_before);
    if (presets->size() > max)
    {
        presets->resize(max);
    }
}

std::string shader_presets_resolve(const std::vector<std::string>* folders, const char* path)
{
    if (folders->empty())
    {
        return path;
    }
    std::string chosen = path;
    host_fs_forward_slashes(chosen.data());
    std::string shipped = folders->back() + "/";
    if (chosen.compare(0, shipped.size(), shipped) != 0)
    {
        return path;
    }
    for (size_t f = 0; f + 1 < folders->size(); f++)
    {
        std::string mine = (*folders)[f] + "/" + chosen.substr(shipped.size());
        if (host_fs_exists(mine.c_str()))
        {
            return mine;
        }
    }
    return path;
}
