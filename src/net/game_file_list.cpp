// The other files a game needs (game_file_list.h).

#include "game_file_list.h"

#include <algorithm>

#include "net_content_path.h"

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

static std::string lower_text(const std::string& text)
{
    std::string result = text;
    for (size_t i = 0; i < result.size(); i++)
    {
        result[i] = lower(result[i]);
    }
    return result;
}

// "disc 1/Game.CUE" -> "disc 1/Game" and "cue" ("" without an extension).
static void split_extension(const std::string& name, std::string* stem, std::string* extension)
{
    size_t slash = name.rfind('/');
    size_t dot = name.rfind('.');
    *stem = name;
    extension->clear();
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
    {
        *stem = name.substr(0, dot);
        *extension = lower_text(name.substr(dot + 1));
    }
}

static std::string extension_of(const char* name)
{
    std::string stem;
    std::string extension;
    split_extension(name, &stem, &extension);
    return extension;
}

bool game_file_list_has_text(const char* name)
{
    std::string extension = extension_of(name);
    return extension == "cue" || extension == "gdi" || extension == "m3u";
}

static bool is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static std::string trimmed(const std::string& text)
{
    size_t start = 0;
    size_t end = text.size();
    while (start < end && is_blank(text[start]))
    {
        start++;
    }
    while (end > start && is_blank(text[end - 1]))
    {
        end--;
    }
    return text.substr(start, end - start);
}

static void add_name(std::vector<std::string>* names, const std::string& name)
{
    std::string plain = name;
    std::replace(plain.begin(), plain.end(), '\\', '/');   // sheets made on Windows
    if (plain.compare(0, 2, "./") == 0)
    {
        plain.erase(0, 2);
    }
    if (!plain.empty() && std::find(names->begin(), names->end(), plain) == names->end())
    {
        names->push_back(plain);
    }
}

// What is between the line's first and last quotes; else `plain`.
static std::string quoted_or(const std::string& line, const std::string& plain)
{
    size_t first = line.find('"');
    size_t last = line.rfind('"');
    return first != std::string::npos && last > first ? line.substr(first + 1, last - first - 1) : plain;
}

// FILE "Game (Track 1).bin" BINARY. Without quotes, all but the last word.
static void cue_line(const std::string& line, std::vector<std::string>* names)
{
    if (line.size() < 6 || lower_text(line.substr(0, 4)) != "file" || !is_blank(line[4]))
    {
        return;
    }
    std::string rest = trimmed(line.substr(5));
    size_t type = rest.find_last_of(" \t");
    add_name(names, quoted_or(rest, type == std::string::npos ? rest : trimmed(rest.substr(0, type))));
}

// "3 45000 4 2352 track03.bin 0", the name quoted when it has spaces.
static void gdi_line(const std::string& line, std::vector<std::string>* names)
{
    size_t at = 0;
    for (uint32_t field = 0; field < 4; field++)
    {
        at = line.find_first_of(" \t", at);
        at = at == std::string::npos ? at : line.find_first_not_of(" \t", at);
        if (at == std::string::npos)
        {
            return;   // the first line: how many tracks
        }
    }
    std::string rest = line.substr(at);
    size_t offset = rest.find_last_of(" \t");
    add_name(names, quoted_or(rest, offset == std::string::npos ? rest : trimmed(rest.substr(0, offset))));
}

// One file a line; '#' starts a comment (and the cores' own commands), and
// "Game.cue|Disc 1" names the disc.
static void m3u_line(const std::string& line, std::vector<std::string>* names)
{
    if (line[0] != '#')
    {
        add_name(names, trimmed(line.substr(0, line.find('|'))));
    }
}

void game_file_list_needed(const char* name, const char* text, size_t size, std::vector<std::string>* names)
{
    std::string stem;
    std::string extension;
    split_extension(name, &stem, &extension);
    size_t slash = stem.rfind('/');
    std::string own = slash == std::string::npos ? stem : stem.substr(slash + 1);
    if (extension == "ccd")
    {
        add_name(names, own + ".img");
        return;
    }
    if (extension == "mds")
    {
        add_name(names, own + ".mdf");
        return;
    }
    if (!game_file_list_has_text(name))
    {
        return;
    }
    size_t at = size >= 3 && std::string(text, 3) == "\xEF\xBB\xBF" ? 3 : 0;   // a UTF-8 mark at the start
    while (at < size)
    {
        size_t end = at;
        while (end < size && text[end] != '\n')
        {
            end++;
        }
        std::string line = trimmed(std::string(text + at, end - at));
        at = end + 1;
        if (line.empty())
        {
            continue;
        }
        if (extension == "cue")
        {
            cue_line(line, names);
        }
        else if (extension == "gdi")
        {
            gdi_line(line, names);
        }
        else
        {
            m3u_line(line, names);
        }
    }
}

// "-12.pcm" and the like: an MSU-1 track's name after the game's.
static bool is_track_end(const std::string& end)
{
    size_t digits = 1;
    while (digits < end.size() && end[digits] >= '0' && end[digits] <= '9')
    {
        digits++;
    }
    return end[0] == '-' && digits > 1 && end.substr(digits) == ".pcm";
}

void game_file_list_companions(const char* name, const std::vector<std::string>* beside,
                               std::vector<std::string>* names)
{
    std::string stem;
    std::string extension;
    split_extension(name, &stem, &extension);
    size_t slash = stem.rfind('/');
    std::string own = lower_text(slash == std::string::npos ? stem : stem.substr(slash + 1));
    bool snes = extension == "sfc" || extension == "smc" || extension == "fig" || extension == "swc";
    for (size_t i = 0; i < beside->size(); i++)
    {
        std::string file = lower_text((*beside)[i]);
        if (file.size() <= own.size() || file.compare(0, own.size(), own) != 0)
        {
            continue;
        }
        std::string end = file.substr(own.size());
        bool goes = (extension == "ccd" && end == ".sub") || (extension == "cue" && end == ".sbi") ||
                    (extension == "ccd" && end == ".sbi") || (snes && (end == ".msu" || is_track_end(end)));
        if (goes)
        {
            add_name(names, (*beside)[i]);
        }
    }
}

bool game_file_list_inside(const char* name)
{
    std::vector<std::string> parts;
    net_content_split_path(name, &parts);
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (!net_content_part_is_safe(&parts[i]))
        {
            return false;
        }
    }
    return true;
}
