#include "link_names.h"

#include <cstdio>
#include <cstring>

struct LinkSystem
{
    const char* protocol;    // "" : by extension only
    const char* extension;   // "" : any
    LinkNames   names;
};

// First match wins: a protocol with the game's extension, then the protocol
// alone, then the extension alone.
static const LinkSystem SYSTEMS[] = {
    {"gba-sio", "", {"GBA", "GAME BOY ADVANCE"}},
    {"gb-sio", ".gbc", {"GBC", "GAME BOY COLOR"}},
    {"gb-sio", ".cgb", {"GBC", "GAME BOY COLOR"}},
    {"gb-sio", "", {"GB", "GAME BOY"}},
    {"ngp-sio", ".ngp", {"NGP", "NEO GEO POCKET"}},
    {"ngp-sio", "", {"NGPC", "NEO GEO POCKET COLOR"}},
    {"", ".gba", {"GBA", "GAME BOY ADVANCE"}},
    {"", ".gbc", {"GBC", "GAME BOY COLOR"}},
    {"", ".cgb", {"GBC", "GAME BOY COLOR"}},
    {"", ".gb", {"GB", "GAME BOY"}},
    {"", ".ngp", {"NGP", "NEO GEO POCKET"}},
    {"", ".ngc", {"NGPC", "NEO GEO POCKET COLOR"}},
};

static bool same_ignoring_case(const char* a, const char* b)
{
    size_t i = 0;
    for (; a[i] != '\0' && b[i] != '\0'; i++)
    {
        char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
        char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] - 'A' + 'a') : b[i];
        if (x != y)
        {
            return false;
        }
    }
    return a[i] == b[i];
}

// The game's extension (".gba"), "" without one. An archive's inner file
// ("a.zip#Game.gbc") counts, as it's what the core runs.
static const char* extension_of(const char* path)
{
    const char* name = path;
    for (const char* p = path; *p != '\0'; p++)
    {
        if (*p == '/' || *p == '\\' || *p == '#')
        {
            name = p + 1;
        }
    }
    const char* dot = std::strrchr(name, '.');
    return dot != nullptr ? dot : "";
}

LinkNames link_names_for(const char* protocol, const char* game_path, const char* core_name, char* fallback,
                         size_t fallback_size)
{
    const char* extension = extension_of(game_path != nullptr ? game_path : "");
    protocol = protocol != nullptr ? protocol : "";
    size_t count = sizeof(SYSTEMS) / sizeof(SYSTEMS[0]);
    for (size_t i = 0; i < count; i++)
    {
        const LinkSystem* system = &SYSTEMS[i];
        // A protocol row needs that protocol said; an extension-only row any.
        bool protocol_ok = system->protocol[0] == '\0' || std::strcmp(system->protocol, protocol) == 0;
        bool extension_ok = system->extension[0] == '\0' || same_ignoring_case(system->extension, extension);
        if (protocol_ok && extension_ok)
        {
            return system->names;
        }
    }
    // Unknown: the core's own name, upper-cased.
    size_t n = 0;
    const char* name = core_name != nullptr ? core_name : "";
    for (; name[n] != '\0' && n + 1 < fallback_size; n++)
    {
        char c = name[n];
        fallback[n] = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    if (fallback_size > 0)
    {
        fallback[n] = '\0';
    }
    LinkNames names;
    names.short_name = fallback;
    names.long_name = fallback;
    return names;
}

void link_names_console(const LinkNames* names, uint32_t console, bool long_form, char* out, size_t out_size)
{
    std::snprintf(out, out_size, "%s %u", long_form ? names->long_name : names->short_name, static_cast<unsigned>(console));
}
