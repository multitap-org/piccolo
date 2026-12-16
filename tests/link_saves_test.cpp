// Where a link cable console keeps its SRAM (link_saves.h): the same game in
// its own folder, a different game in that game's normal save, and never two
// running consoles on one save file.

#include <cstdio>

#include "link_saves.h"

static int failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        failures++;
    }
}

int main()
{
    const char* saves = "/home/ana/saves";
    std::string first = "/roms/Pokemon Ruby.gba";
    std::string other = "/roms/Pokemon Sapphire.gba";
    std::string zipped = "/roms/pokemon.zip#Pokemon Sapphire.gba";
    std::vector<std::string> taken;

    // The same game: its own folder.
    LinkSaves same = link_saves_choose(saves, 2, &first, &first, &taken);
    check(same.kind == LinkSavesKind::own, "same game: own");
    check(same.saves_directory == "/home/ana/saves/console 2", "same game: <saves>/console 2");

    // No game given (resolution failed): its own folder, never console 1's.
    std::string none;
    check(link_saves_choose(saves, 2, &none, &first, &taken).kind == LinkSavesKind::own, "no game: own");

    // A different game: the saves folder itself (the host adds <core>/<game>.srm).
    LinkSaves different = link_saves_choose(saves, 2, &other, &first, &taken);
    check(different.kind == LinkSavesKind::game, "different game: the game's save");
    check(different.saves_directory == "/home/ana/saves", "different game: <saves>");

    // An archive member is its own game; the same member as console 1's is the same game.
    std::string first_zipped = zipped;
    check(link_saves_choose(saves, 3, &zipped, &first, &taken).kind == LinkSavesKind::game, "archive member: different");
    check(link_saves_choose(saves, 3, &zipped, &first_zipped, &taken).kind == LinkSavesKind::own, "archive member: same");

    // Console 2 keeps Sapphire's save: console 3 picking it too goes to its own folder.
    taken.push_back(other);
    LinkSaves shared = link_saves_choose(saves, 3, &other, &first, &taken);
    check(shared.kind == LinkSavesKind::own_shared, "taken: own (shared)");
    check(shared.saves_directory == "/home/ana/saves/console 3", "taken: <saves>/console 3");
    // Another different game is still free.
    check(link_saves_choose(saves, 3, &zipped, &first, &taken).kind == LinkSavesKind::game, "taken: another game is free");

    // COPY GBA 1'S SAVE: console 1's file, in console N's own folder.
    std::string srm = "/home/ana/saves/mgba/Pokemon Ruby.srm";
    check(link_saves_copy_path(saves, 3, &srm) == "/home/ana/saves/console 3/mgba/Pokemon Ruby.srm", "copy: <saves>/console 3/...");
    check(link_saves_copy_path("/home/ana/saves/", 2, &srm) == "/home/ana/saves/console 2/mgba/Pokemon Ruby.srm",
          "copy: a trailing slash on <saves>");
    std::string outside = "/elsewhere/mgba/Pokemon Ruby.srm";
    check(link_saves_copy_path(saves, 2, &outside).empty(), "copy: a file outside <saves>: none");
    std::string prefix = "/home/ana/saves2/mgba/x.srm";
    check(link_saves_copy_path(saves, 2, &prefix).empty(), "copy: <saves>2 isn't <saves>");

    if (failures == 0)
    {
        std::printf("link saves: all checks passed\n");
    }
    return failures == 0 ? 0 : 1;
}
