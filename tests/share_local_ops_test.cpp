// Checks FILE MANAGER's changes on this piccolo's own folders
// (share_local_ops.h) in real folders under the scratch folder given as the
// first argument: copy, rename / move, delete and new folder inside the
// shared folders only, the same refusals as the other device gets, the
// thread that runs them in order, the names typed for RENAME / NEW FOLDER,
// and the part files: the thread sweeps old ones when the folders are set,
// and a copy is refused while the part files there would pass the cap.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include "host_fs.h"
#include "net_share_folders.h"
#include "share_local_ops.h"
#include "test_check.h"

static void write_text(const std::string* path, const char* text)
{
    host_fs_write_file(path->c_str(), text, std::string(text).size());
}

static std::string read_text(const std::string* path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path->c_str(), &data, &size))
    {
        return "";
    }
    std::string text(reinterpret_cast<const char*>(data), size);
    delete[] data;
    return text;
}

struct Fixture
{
    std::string     roms;
    std::string     saves;
    std::string     outside;
    NetShareFolders folders;
};

static bool make_fixture(Fixture* fixture, const char* scratch)
{
    std::string run = std::string(scratch) + "/run-" + std::to_string(std::time(nullptr)) + "-" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    char base[4096] = {};
    if (!host_fs_make_directories(run.c_str()) || !host_fs_canonical(run.c_str(), base, sizeof(base)))
    {
        std::printf("FAIL scratch folder\n");
        return false;
    }
    fixture->roms = std::string(base) + "/roms";
    fixture->saves = std::string(base) + "/saves";
    fixture->outside = std::string(base) + "/outside";
    host_fs_make_directories((fixture->roms + "/gba").c_str());
    host_fs_make_directories((fixture->saves + "/mGBA").c_str());
    host_fs_make_directories(fixture->outside.c_str());
    NetShareFolderPaths paths;
    paths.games.push_back(fixture->roms);
    paths.saves = fixture->saves;
    net_share_set_folders(&fixture->folders, &paths);
    return true;
}

static LocalOp op_of(LocalOpKind kind, const char* path, const char* to, bool replace)
{
    LocalOp op;
    op.kind = kind;
    op.path = path;
    op.to = to != nullptr ? to : "";
    op.replace = replace;
    return op;
}

static void check_copy(Fixture* fixture)
{
    const NetShareFolders* folders = &fixture->folders;
    std::vector<std::string> none;
    std::string game = fixture->roms + "/gba/Fusion.gba";
    write_text(&game, "FUSION");
    host_fs_set_mtime(game.c_str(), 1700000000);

    LocalOp copy = op_of(LocalOpKind::copy, "roms/gba/Fusion.gba", "roms/Fusion.gba", false);
    std::string copied = fixture->roms + "/Fusion.gba";
    uint64_t size = 0;
    uint64_t mtime = 0;
    std::atomic<uint64_t> done{0};
    std::atomic<uint64_t> total{0};
    LocalCopyProgress progress;
    progress.done = &done;
    progress.size = &total;
    check(share_local_ops_run(folders, &copy, &none, &progress) == NetShareStatus::ok && read_text(&copied) == "FUSION",
          "a file copied to another folder");
    check(done.load() == 6 && total.load() == 6, "the copy counts what it wrote, and the size");
    check(host_fs_file_info(copied.c_str(), &size, &mtime) && mtime == 1700000000, "the copy keeps the date");
    check(!host_fs_exists((fixture->roms + "/.Fusion.gba.piccolo-part").c_str()), "no part file left");
    check(share_local_ops_run(folders, &copy, &none, nullptr) == NetShareStatus::same, "the same file there: same");
    write_text(&copied, "OTHER");
    check(share_local_ops_run(folders, &copy, &none, nullptr) == NetShareStatus::exists && read_text(&copied) == "OTHER",
          "another file there: exists, kept");
    copy.replace = true;
    check(share_local_ops_run(folders, &copy, &none, nullptr) == NetShareStatus::ok && read_text(&copied) == "FUSION",
          "REPLACE copies over it");
    LocalOp out = op_of(LocalOpKind::copy, "roms/gba/Fusion.gba", "../outside/Fusion.gba", false);
    check(share_local_ops_run(folders, &out, &none, nullptr) != NetShareStatus::ok &&
              !host_fs_exists((fixture->outside + "/Fusion.gba").c_str()),
          "never copied out of the shared folders");
    LocalOp hidden = op_of(LocalOpKind::copy, "roms/gba/Fusion.gba", "roms/.Fusion.gba", false);
    check(share_local_ops_run(folders, &hidden, &none, nullptr) == NetShareStatus::refused, "never to a hidden name");
    LocalOp folder = op_of(LocalOpKind::copy, "roms/gba", "roms/gba2", false);
    check(share_local_ops_run(folders, &folder, &none, nullptr) == NetShareStatus::refused, "a folder isn't copied as a file");
}

static void check_rename_delete_folder(Fixture* fixture)
{
    const NetShareFolders* folders = &fixture->folders;
    std::vector<std::string> none;
    std::string save = fixture->saves + "/mGBA/Fusion.srm";
    write_text(&save, "SRAM");

    LocalOp rename = op_of(LocalOpKind::rename, "SAVES/mGBA/Fusion.srm", "SAVES/mGBA/Metroid Fusion.srm", false);
    check(share_local_ops_run(folders, &rename, &none, nullptr) == NetShareStatus::ok &&
              host_fs_exists((fixture->saves + "/mGBA/Metroid Fusion.srm").c_str()) && !host_fs_exists(save.c_str()),
          "renamed");
    LocalOp move = op_of(LocalOpKind::rename, "SAVES/mGBA/Metroid Fusion.srm", "roms/Metroid Fusion.srm", false);
    check(share_local_ops_run(folders, &move, &none, nullptr) == NetShareStatus::ok &&
              host_fs_exists((fixture->roms + "/Metroid Fusion.srm").c_str()),
          "moved to another shared folder");

    std::vector<std::string> busy;
    busy.push_back(fixture->roms + "/Metroid Fusion.srm");
    LocalOp remove = op_of(LocalOpKind::remove, "roms/Metroid Fusion.srm", nullptr, false);
    check(share_local_ops_run(folders, &remove, &busy, nullptr) == NetShareStatus::busy,
          "a file the connection is copying isn't deleted");
    check(share_local_ops_run(folders, &remove, &none, nullptr) == NetShareStatus::ok &&
              !host_fs_exists((fixture->roms + "/Metroid Fusion.srm").c_str()),
          "deleted");

    LocalOp make = op_of(LocalOpKind::make_folder, "roms/new", nullptr, false);
    check(share_local_ops_run(folders, &make, &none, nullptr) == NetShareStatus::ok &&
              host_fs_is_directory((fixture->roms + "/new").c_str()),
          "new folder made");
    check(share_local_ops_run(folders, &make, &none, nullptr) == NetShareStatus::exists, "a new folder's name taken");
    std::string inside = fixture->roms + "/new/a.txt";
    write_text(&inside, "A");
    LocalOp remove_folder = op_of(LocalOpKind::remove, "roms/new", nullptr, false);
    check(share_local_ops_run(folders, &remove_folder, &none, nullptr) == NetShareStatus::refused,
          "a folder with something in it stays");
    host_fs_remove_file(inside.c_str());
    check(share_local_ops_run(folders, &remove_folder, &none, nullptr) == NetShareStatus::ok &&
              !host_fs_exists((fixture->roms + "/new").c_str()),
          "an empty folder deleted");
#if !defined(_WIN32)
    std::string link = fixture->roms + "/out";
    check(symlink(fixture->outside.c_str(), link.c_str()) == 0, "link out made");
    LocalOp through = op_of(LocalOpKind::make_folder, "roms/out/x", nullptr, false);
    check(share_local_ops_run(folders, &through, &none, nullptr) == NetShareStatus::refused &&
              !host_fs_exists((fixture->outside + "/x").c_str()),
          "nothing made through a link out");
    LocalOp remove_link = op_of(LocalOpKind::remove, "roms/out", nullptr, false);
    check(share_local_ops_run(folders, &remove_link, &none, nullptr) != NetShareStatus::ok && host_fs_exists(link.c_str()),
          "a link out isn't deleted");
#endif
}

// The thread: changes run in the order asked and end in `done`.
static void check_thread(Fixture* fixture)
{
    ShareLocalOps ops;
    share_local_ops_start(&ops);
    share_local_ops_set_folders(&ops, &fixture->folders);
    uint32_t first = share_local_ops_queue(&ops, LocalOpKind::make_folder, "roms/thread", nullptr, false);
    uint32_t second = share_local_ops_queue(&ops, LocalOpKind::make_folder, "roms/thread/inner", nullptr, false);
    uint32_t third = share_local_ops_queue(&ops, LocalOpKind::remove, "roms/thread", nullptr, false);
    std::vector<LocalOpDone> done;
    std::vector<LocalOpDone> taken;
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (done.size() < 3 && std::chrono::steady_clock::now() < deadline)
    {
        share_local_ops_take_done(&ops, &taken);
        done.insert(done.end(), taken.begin(), taken.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(done.size() == 3 && done[0].op.id == first && done[1].op.id == second && done[2].op.id == third,
          "the thread runs the changes in the order asked");
    check(done.size() == 3 && done[0].status == NetShareStatus::ok && done[1].status == NetShareStatus::ok &&
              done[2].status == NetShareStatus::refused,
          "each in turn: the folder, the one inside, then not deleting a folder that isn't empty");
    check(share_local_ops_idle(&ops), "idle once all ended");
    share_local_ops_stop(&ops);
}

static bool exists(const std::string* path)
{
    return host_fs_exists(path->c_str());
}

// The folder with this device's own files stays where it is for this file
// manager too: its thread has the rule with its copy of the folders.
static void check_own_folders(Fixture* fixture)
{
    std::string settings = fixture->roms + "/piccolo/settings";
    host_fs_make_directories(settings.c_str());
    NetShareFolderPaths paths;
    paths.games.push_back(fixture->roms);
    paths.config = settings;
    NetShareFolders folders;
    net_share_set_folders(&folders, &paths);
    ShareLocalOps ops;
    share_local_ops_set_folders(&ops, &folders);
    share_local_ops_start(&ops);
    share_local_ops_queue(&ops, LocalOpKind::rename, "roms/piccolo", "roms/moved", false);
    std::vector<LocalOpDone> taken;
    for (int i = 0; i < 500 && taken.empty(); i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        share_local_ops_take_done(&ops, &taken);
    }
    share_local_ops_stop(&ops);
    check(taken.size() == 1 && taken[0].status == NetShareStatus::refused && host_fs_is_directory(settings.c_str()),
          "the folder holding the settings isn't renamed");
}

static void check_parts(Fixture* fixture)
{
    // The sweep: the thread runs it when the folders are set.
    uint64_t now = static_cast<uint64_t>(std::time(nullptr));
    std::string old_part = fixture->roms + "/gba/.Old.gba.piccolo-part";
    std::string young_part = fixture->roms + "/.Young.gba.piccolo-part";
    std::string user_file = fixture->roms + "/Old.gba.piccolo-part";   // not a part file's name
    std::string old_save = fixture->saves + "/mGBA/.Old.sav.piccolo-part";
    write_text(&old_part, "OLD");
    write_text(&young_part, "YOUNG");
    write_text(&user_file, "MINE");
    write_text(&old_save, "OLD");
    uint64_t month_ago = now - 31ull * 24 * 60 * 60;
    host_fs_set_mtime(old_part.c_str(), month_ago);
    host_fs_set_mtime(user_file.c_str(), month_ago);
    host_fs_set_mtime(old_save.c_str(), month_ago);

    ShareLocalOps ops;
    share_local_ops_start(&ops);
    share_local_ops_set_folders(&ops, &fixture->folders);
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    uint32_t sweeps = 0;
    while (sweeps == 0 && std::chrono::steady_clock::now() < deadline)
    {
        {
            std::lock_guard<std::mutex> guard(ops.lock);
            sweeps = ops.sweeps;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(sweeps == 1, "setting the folders sweeps once");
    check(!exists(&old_part), "a part file a month old is swept, deep down too");
    check(!exists(&old_save), "... in SAVES too");
    check(exists(&young_part), "a young part file stays");
    check(exists(&user_file), "a file that only looks like a part file stays");
    share_local_ops_set_folders(&ops, &fixture->folders);
    deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (sweeps < 2 && std::chrono::steady_clock::now() < deadline)
    {
        {
            std::lock_guard<std::mutex> guard(ops.lock);
            sweeps = ops.sweeps;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(sweeps == 2, "setting the folders again sweeps again");
    share_local_ops_stop(&ops);
    host_fs_remove_file(young_part.c_str());
    host_fs_remove_file(user_file.c_str());

#if !defined(_WIN32)
    // The cap: a part file left over 4 GiB (sparse) means no copy begins.
    std::vector<std::string> none;
    std::string big_part = fixture->roms + "/.Big.iso.piccolo-part";
    write_text(&big_part, "");
    check(truncate(big_part.c_str(), static_cast<off_t>(NET_SHARE_PARTS_CAP + 1)) == 0, "a sparse part file");
    std::vector<std::string> parts;
    parts.push_back(big_part);
    std::string game = fixture->roms + "/gba/Cap.gba";
    write_text(&game, "CAP");
    LocalOp copy = op_of(LocalOpKind::copy, "roms/gba/Cap.gba", "roms/Cap.gba", false);
    std::string copied = fixture->roms + "/Cap.gba";
    check(share_local_ops_run_capped(&fixture->folders, &copy, &none, &parts, nullptr) == NetShareStatus::no_space &&
              !exists(&copied),
          "the part files over the cap: NOT ENOUGH SPACE, nothing copied");
    check(share_local_ops_run(&fixture->folders, &copy, &none, nullptr) == NetShareStatus::ok,
          "without the cap (tests' call) it copies");
    host_fs_remove_file(copied.c_str());
    host_fs_remove_file(big_part.c_str());
    check(share_local_ops_run_capped(&fixture->folders, &copy, &none, &parts, nullptr) == NetShareStatus::ok &&
              exists(&copied),
          "the big part file gone: the copy begins");
    // (The copy's own part joined the list; it's dropped at the next check, gone.)
    check(parts.size() == 1 && parts[0] != big_part, "the part files known: the gone big one dropped");
    host_fs_remove_file(copied.c_str());
    host_fs_remove_file(game.c_str());
#endif
}

static void check_names()
{
    std::vector<NetShareEntry> entries;
    NetShareEntry game;
    game.name = "Fusion.gba";
    entries.push_back(game);
    NetShareEntry other;
    other.name = "Zero Mission.gba";
    entries.push_back(other);
    std::string name;
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::empty, "empty");
    name = "a/b";
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::slash, "a slash");
    name = "a\\b";
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::slash, "a backslash");
    name = ".hidden";
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::hidden, "a leading dot");
    name = "..";
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::reserved, "..");
    // The platform's reserved names (net_content_part_is_safe): Windows' only there.
    name = "CON";
    ShareNameProblem device = share_name_problem(&name, &entries, -1);
    name = "trailing.";
    ShareNameProblem trailing = share_name_problem(&name, &entries, -1);
#if defined(_WIN32)
    check(device == ShareNameProblem::reserved, "a Windows device name");
    check(trailing == ShareNameProblem::reserved, "a trailing dot");
#else
    check(device == ShareNameProblem::none && trailing == ShareNameProblem::none,
          "Windows' reserved names are fine elsewhere");
#endif
    name = std::string(SHARE_NAME_MAX + 1, 'a');
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::too_long, "over 255 bytes");
    name = std::string(SHARE_NAME_MAX, 'a');
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::none, "255 bytes is fine");
    name = "zero mission.gba";
    check(share_name_problem(&name, &entries, -1) == ShareNameProblem::exists, "taken, whatever the case");
    check(share_name_problem(&name, &entries, 1) == ShareNameProblem::none, "its own name isn't taken (renaming it)");
    name = "Metroid Fusion.gba";
    check(share_name_problem(&name, &entries, 0) == ShareNameProblem::none, "a new name");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL no scratch folder given\n");
        return 1;
    }
    Fixture fixture;
    if (!make_fixture(&fixture, argv[1]))
    {
        return 1;
    }
    check_copy(&fixture);
    check_rename_delete_folder(&fixture);
    check_thread(&fixture);
    check_own_folders(&fixture);
    check_parts(&fixture);
    check_names();
    return test_result("share local ops");
}
