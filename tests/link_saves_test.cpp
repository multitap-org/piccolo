// Where a link cable console keeps its save (link_saves.h): console N on save
// N, in a folder inside the game's; never two running consoles on one save
// file; and the save from the old folder brought once.
//
// Usage: piccolo_link_saves_test <scratch folder>

#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "core_session.h"
#include "host_fs.h"
#include "link_saves.h"
#include "test_check.h"

static void write_text(const std::string& path, const char* text)
{
    check(host_fs_write_file(path.c_str(), text, std::char_traits<char>::length(text)), "a file of the test is written");
}

static std::string read_text(const std::string& path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path.c_str(), &data, &size))
    {
        return "(none)";
    }
    std::string text(reinterpret_cast<const char*>(data), size);
    delete[] data;
    return text;
}

static void test_folders()
{
    std::string by_core = core_session_saves_folder(SavesScope::core, "mgba", "Ruby");
    std::string by_game = core_session_saves_folder(SavesScope::game, "mgba", "Ruby");
    check(by_core == "mgba" && by_game == "mgba/Ruby", "SCOPED SAVES: by core, by game");
    check(core_session_saves_folder(SavesScope::game, "mgba", "") == "mgba/mgba", "SCOPED SAVES: no content, the core's name");

    // Console 1 plays save 1: each of the others its own, inside the game's folder.
    std::vector<std::string> taken = {link_saves_name(&by_core, "Ruby")};
    uint32_t second = link_saves_choose(&by_core, "Ruby", 2, &taken);
    check(second == 2 && link_saves_folder(&by_core, second) == "mgba/console 2", "console 2, by core");
    check(link_saves_choose(&by_game, "Ruby", 3, &taken) == 3 && link_saves_folder(&by_game, 3) == "mgba/Ruby/console 3",
          "console 3, by game");
    check(link_saves_folder(&by_core, 1) == "mgba", "save 1: the game's folder");

    // Console 1 plays save 2: console 2 takes the first free one, and so on; save 1 last.
    std::string save_2 = link_saves_folder(&by_core, 2);
    std::string save_3 = link_saves_folder(&by_core, 3);
    std::string save_4 = link_saves_folder(&by_core, 4);
    taken = {link_saves_name(&save_2, "RUBY")};   // (one file, in any case)
    check(link_saves_choose(&by_core, "Ruby", 2, &taken) == 3, "save 2 in use: the next one free");
    taken.push_back(link_saves_name(&save_3, "Ruby"));
    check(link_saves_choose(&by_core, "Ruby", 3, &taken) == 4, "and for console 3");
    taken.push_back(link_saves_name(&save_4, "Ruby"));
    check(link_saves_choose(&by_core, "Ruby", 4, &taken) == 1, "the one played alone only when no other is left");
    check(link_saves_choose(&by_core, "Sapphire", 2, &taken) == 2, "another game: its own four");
}

static void test_old_save(const std::string& saves)
{
    std::string folder = "mgba/console 2";
    std::string old = saves + "/console 2/mgba";
    std::string now = saves + "/" + folder;
    check(!link_saves_has_old(saves.c_str(), 2, "mgba", "Ruby"), "old: none yet");
    check(link_saves_bring(saves.c_str(), 2, "mgba", &folder, "Ruby") && !host_fs_exists(now.c_str()), "old: nothing to bring");

    write_text(old + "/Ruby.srm", "old save");
    write_text(old + "/Ruby.rtc", "old clock");
    write_text(old + "/Ruby 2.srm", "another game's");
    check(link_saves_has_old(saves.c_str(), 2, "mgba", "Ruby") && !link_saves_has_old(saves.c_str(), 3, "mgba", "Ruby"), "old: console 2's");
    check(link_saves_bring(saves.c_str(), 2, "mgba", &folder, "Ruby"), "old: brought");
    check(read_text(now + "/Ruby.srm") == "old save" && read_text(now + "/Ruby.rtc") == "old clock", "old: every file of the game");
    check(!host_fs_exists((now + "/Ruby 2.srm").c_str()), "old: not another game's");
    check(read_text(old + "/Ruby.srm") == "old save", "old: it stays there");

    // Played since: the old one doesn't come back.
    write_text(now + "/Ruby.srm", "new save");
    check(link_saves_bring(saves.c_str(), 2, "mgba", &folder, "Ruby") && read_text(now + "/Ruby.srm") == "new save", "old: only once");

    // A core that wrote its save by itself had it beside the cores' folders.
    write_text(saves + "/console 3/Duck.sav", "the core's");
    std::string third = "melonds/console 3";
    check(link_saves_bring(saves.c_str(), 3, "melonds", &third, "Duck") && read_text(saves + "/" + third + "/Duck.sav") == "the core's",
          "old: a core's own file");

    // COPY replaces what is there.
    check(link_saves_copy_file((old + "/Ruby.srm").c_str(), (now + "/Ruby.srm").c_str()) && read_text(now + "/Ruby.srm") == "old save",
          "COPY: replaces");
    check(!link_saves_copy_file((old + "/missing.srm").c_str(), (now + "/Ruby.srm").c_str()) && read_text(now + "/Ruby.srm") == "old save",
          "COPY: nothing to copy, nothing lost");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <scratch folder>\n", argv[0]);
        return 1;
    }
    std::string scratch = argv[1];
    std::error_code ignored;
    std::filesystem::remove_all(scratch, ignored);
    test_folders();
    test_old_save(scratch + "/saves");
    return test_result("link saves");
}
