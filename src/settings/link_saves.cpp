// Where a link cable console keeps its SRAM (link_saves.h).

#include "link_saves.h"

std::string link_saves_own_directory(const char* directory, uint32_t console)
{
    return std::string(directory) + "/console " + std::to_string(console);
}

LinkSaves link_saves_choose(const char* saves_directory, uint32_t console, const std::string* game,
                            const std::string* first_game, const std::vector<std::string>* taken)
{
    LinkSaves saves = {};
    saves.saves_directory = link_saves_own_directory(saves_directory, console);
    if (game->empty() || *game == *first_game)
    {
        saves.kind = LinkSavesKind::own;
        return saves;
    }
    for (size_t i = 0; i < taken->size(); i++)
    {
        if ((*taken)[i] == *game)
        {
            saves.kind = LinkSavesKind::own_shared;
            return saves;
        }
    }
    saves.kind = LinkSavesKind::game;
    saves.saves_directory = saves_directory;
    return saves;
}

std::string link_saves_copy_path(const char* saves_directory, uint32_t console, const std::string* path)
{
    std::string directory = saves_directory;
    while (directory.size() > 1 && (directory.back() == '/' || directory.back() == '\\'))
    {
        directory.pop_back();
    }
    bool inside = !directory.empty() && path->size() > directory.size() + 1 &&
                  path->compare(0, directory.size(), directory) == 0 &&
                  ((*path)[directory.size()] == '/' || (*path)[directory.size()] == '\\');
    if (!inside)
    {
        return std::string();
    }
    return link_saves_own_directory(directory.c_str(), console) + path->substr(directory.size());
}
