// Where a link cable console keeps its save (link_saves.h): the same game in a
// folder of its own inside the game's, a different game in that game's normal
// save, never two running consoles on one save file, and the save from the old
// folder brought once.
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

    // The same game as console 1: inside the game's folder.
    std::vector<std::string> taken = {link_saves_name(&by_core, "Ruby")};
    LinkSaves same = link_saves_choose(&by_core, "Ruby", 2, &taken);
    check(!same.normal && same.folder == "mgba/console 2", "same game, by core");
    std::vector<std::string> taken_by_game = {link_saves_name(&by_game, "Ruby")};
    check(link_saves_choose(&by_game, "Ruby", 3, &taken_by_game).folder == "mgba/Ruby/console 3", "same game, by game");

    // A different one: its normal save.
    LinkSaves other = link_saves_choose(&by_core, "Sapphire", 2, &taken);
    check(other.normal && other.folder == "mgba", "different game: its normal save");

    // Console 2 has it: console 3 on that game too gets its own.
    taken.push_back(link_saves_name(&by_core, "Sapphire"));
    LinkSaves shared = link_saves_choose(&by_core, "Sapphire", 3, &taken);
    check(!shared.normal && shared.folder == "mgba/console 3", "taken by another console");

    // Another file with the name of console 1's game would be the same save file.
    check(!link_saves_choose(&by_core, "RUBY", 2, &taken).normal, "another game of the same name, in any case");
    std::string phone = "mgba/Phone";
    check(link_saves_choose(&phone, "Ruby", 2, &taken).normal, "the same name in another folder is another save");

    std::string srm = "/home/ana/saves/mgba/Ruby.srm";
    check(link_saves_copy_path(3, &srm) == "/home/ana/saves/mgba/console 3/Ruby.srm", "COPY: console 3's file");
    std::string bare = "Ruby.srm";
    check(link_saves_copy_path(3, &bare).empty(), "COPY: no folder, no copy");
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
