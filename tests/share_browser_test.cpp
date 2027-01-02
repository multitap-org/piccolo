// Checks FILE MANAGER's browser (share_browser.h) with no window and no
// network: going to / up and selecting on this side (read from temporary
// folders through a NetShareFolders), a game's saves and states on this side
// and on the other one (a listing at a time), the grey marks, the protocol
// that asks the other side for one listing at a time, the queue of conflicts
// and its answers, and the copies the arrows ask for.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "host_fs.h"
#include "host_log.h"
#include "net_share_folders.h"
#include "share_browser.h"
#include "test_check.h"

static void write_file(const std::string* path, size_t size, uint64_t mtime)
{
    std::string contents(size, 'x');
    host_fs_write_file(path->c_str(), contents.data(), contents.size());
    if (mtime != 0)
    {
        host_fs_set_mtime(path->c_str(), mtime);
    }
}

static NetShareEntry make_entry(NetShareKind kind, const char* name, uint64_t size, uint64_t mtime)
{
    NetShareEntry entry;
    entry.kind = kind;
    entry.name = name;
    entry.size = size;
    entry.mtime = mtime;
    return entry;
}

// The name of the first shared folder of `kind` in a root listing.
static std::string root_name(const std::vector<NetShareEntry>* roots, NetShareKind kind)
{
    for (size_t i = 0; i < roots->size(); i++)
    {
        if ((*roots)[i].kind == kind)
        {
            return (*roots)[i].name;
        }
    }
    return "";
}

static int32_t find_entry(const SharePane* pane, const char* name)
{
    for (size_t i = 0; i < pane->entries.size(); i++)
    {
        if (pane->entries[i].name == name)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

static bool has_companion(const ShareCompanions* companions, const std::string* path)
{
    for (size_t i = 0; i < companions->files.size(); i++)
    {
        if (companions->files[i].path == *path)
        {
            return true;
        }
    }
    return false;
}

static bool has_copy(const std::vector<ShareCopy>* copies, const std::string* from, const std::string* to)
{
    for (size_t i = 0; i < copies->size(); i++)
    {
        if ((*copies)[i].from == *from && (*copies)[i].to == *to)
        {
            return true;
        }
    }
    return false;
}

static NetShareLinkStatus connected_link()
{
    NetShareLinkStatus link;
    link.state = NetShareLinkState::ready;
    link.caps = NET_CAP_SHARE;
    return link;
}

// This side's two game folders' worth of files, SAVES and STATES, under `folder`.
constexpr uint64_t DATE = 1700000000;

static void make_files(const std::string* folder)
{
    host_fs_make_directories((*folder + "/roms/gba").c_str());
    host_fs_make_directories((*folder + "/roms/snes").c_str());
    host_fs_make_directories((*folder + "/saves/mGBA").c_str());
    host_fs_make_directories((*folder + "/states/mGBA").c_str());
    std::string game = *folder + "/roms/gba/Metroid Fusion.gba";
    write_file(&game, 100, DATE);
    std::string other = *folder + "/roms/gba/Metroid Fusion Extra.gba";
    write_file(&other, 50, DATE);
    std::string top = *folder + "/roms/Tetris.gb";
    write_file(&top, 10, DATE);
    std::string undo = *folder + "/roms/gba/Zero.gba.state1.undo";
    write_file(&undo, 10, DATE);
    std::string save = *folder + "/saves/mGBA/Metroid Fusion.srm";
    write_file(&save, 8, DATE + 1);
    std::string not_this = *folder + "/saves/mGBA/Metroid Fusion Extra.srm";
    write_file(&not_this, 8, DATE + 1);
    std::string dotted = *folder + "/saves/mGBA/Metroid Fusion.World.srm";
    write_file(&dotted, 8, DATE + 1);
    std::string state1 = *folder + "/states/mGBA/Metroid Fusion.state1";
    write_file(&state1, 20, DATE + 2);
    std::string state1_png = *folder + "/states/mGBA/Metroid Fusion.state1.png";
    write_file(&state1_png, 5, DATE + 2);
    std::string state2 = *folder + "/states/mGBA/Metroid Fusion.state2";
    write_file(&state2, 20, DATE + 3);
    std::string state_undo = *folder + "/states/mGBA/Metroid Fusion.state2.undo";
    write_file(&state_undo, 20, DATE + 3);
    std::string png_undo = *folder + "/states/mGBA/Metroid Fusion.state1.png.undo";
    write_file(&png_undo, 5, DATE + 3);
}

// Lists this side once (as every frame does).
static void update(ShareBrowser* browser, const NetShareFolders* folders)
{
    share_browser_update(browser, folders, nullptr);
}

static void check_local(const std::string* folder)
{
    NetShareFolders folders;
    NetShareFolderPaths paths;
    paths.games.push_back(*folder + "/roms");
    paths.saves = *folder + "/saves";
    paths.states = *folder + "/states";
    net_share_set_folders(&folders, &paths);

    ShareBrowser browser;
    update(&browser, &folders);
    std::string games = root_name(&browser.local_roots, NetShareKind::games);
    std::string saves = root_name(&browser.local_roots, NetShareKind::saves);
    std::string states = root_name(&browser.local_roots, NetShareKind::states);
    check(!games.empty() && !saves.empty() && !states.empty(), "this side's shared folders are listed");
    check(!browser.local.stale && browser.local.path.empty() && browser.local.status == NetShareStatus::ok,
          "this side listed at the top");
    check(browser.local.entries.size() == browser.local_roots.size(), "the top lists the shared folders");

    // go_to / go_up / select.
    std::string gba = games + "/gba";
    share_browser_go_to(&browser, false, &gba);
    check(browser.local.path == gba && browser.local.stale && browser.local.selected == -1, "go_to marks the pane stale");
    update(&browser, &folders);
    check(!browser.local.stale && find_entry(&browser.local, "Metroid Fusion.gba") >= 0, "the folder is listed");
    check(find_entry(&browser.local, "Zero.gba.state1.undo") < 0, "undo files are dropped from the listing");
    int32_t game = find_entry(&browser.local, "Metroid Fusion.gba");
    share_browser_select(&browser, false, game, &folders);
    check(browser.local.selected == game, "select sets the selection");
    const ShareCompanions* companions = &browser.companions;
    check(!companions->remote && companions->game == gba + "/Metroid Fusion.gba" && companions->stem == "Metroid Fusion",
          "the companions are those of the selected game, this side");
    check(share_browser_companions_for(&browser, false) && !share_browser_companions_for(&browser, true),
          "companions_for follows the selected file and its side");
    check(!share_browser_companions_looking(companions), "this side's lookup is at once");
    std::string save_path = saves + "/mGBA/Metroid Fusion.srm";
    std::string state1_path = states + "/mGBA/Metroid Fusion.state1";
    std::string png_path = states + "/mGBA/Metroid Fusion.state1.png";
    std::string state2_path = states + "/mGBA/Metroid Fusion.state2";
    check(companions->saves == 1 && companions->states == 2, "one save and two states counted");
    check(companions->files.size() == 4, "the save, two states and a picture go along");
    check(has_companion(companions, &save_path) && has_companion(companions, &state1_path) &&
              has_companion(companions, &state2_path) && has_companion(companions, &png_path),
          "the game's files are the companions");
    std::string undo_path = states + "/mGBA/Metroid Fusion.state2.undo";
    std::string extra_path = saves + "/mGBA/Metroid Fusion Extra.srm";
    std::string dotted_path = saves + "/mGBA/Metroid Fusion.World.srm";
    check(!has_companion(companions, &undo_path), "undo files aren't companions");
    check(!has_companion(companions, &extra_path) && !has_companion(companions, &dotted_path),
          "another game whose name starts the same isn't one");
    int32_t extra = find_entry(&browser.local, "Metroid Fusion Extra.gba");
    share_browser_select(&browser, false, extra, &folders);
    check(browser.companions.stem == "Metroid Fusion Extra" && browser.companions.saves == 1 &&
              browser.companions.states == 0,
          "selecting another game looks up its own");
    share_browser_select(&browser, false, 999, &folders);
    check(browser.companions.game.empty() && !share_browser_companions_for(&browser, false),
          "an index out of range selects no game");

    // A file that isn't in a game folder has no companions.
    std::string saves_folder = saves + "/mGBA";
    share_browser_go_to(&browser, false, &saves_folder);
    update(&browser, &folders);
    share_browser_select(&browser, false, find_entry(&browser.local, "Metroid Fusion.srm"), &folders);
    check(browser.companions.game.empty(), "a save has no companions");

    share_browser_go_up(&browser, false);
    check(browser.local.path == saves && browser.local.stale && browser.local.selected == -1, "go_up leaves the folder");
    share_browser_go_up(&browser, false);
    check(browser.local.path.empty(), "go_up reaches the shared folders");
    share_browser_go_up(&browser, false);
    check(browser.local.path.empty(), "go_up at the top stays there");

    // A folder that disappears: back to the shared folders.
    std::string gone = games + "/nothing";
    share_browser_go_to(&browser, false, &gone);
    update(&browser, &folders);
    check(browser.local.path.empty() && browser.local.stale, "a folder gone meanwhile goes back to the top");
    update(&browser, &folders);
    check(browser.local.path.empty() && !browser.local.stale, "and is listed there");

    // Path helpers.
    std::string empty;
    std::string name = "x";
    check(share_browser_child(&empty, &name) == "x" && share_browser_child(&gba, &name) == gba + "/x",
          "child joins a path and a name");
    check(share_browser_root_kind(&browser.local_roots, &gba) == NetShareKind::games &&
              share_browser_root_kind(&browser.local_roots, &saves_folder) == NetShareKind::saves &&
              share_browser_root_kind(&browser.local_roots, &empty) == NetShareKind::games,
          "root_kind: the kind of the shared folder, games when unknown");
    check(share_browser_is_folder(NetShareKind::folder) && share_browser_is_folder(NetShareKind::games) &&
              !share_browser_is_folder(NetShareKind::file),
          "is_folder: anything but a file");

    // The copies of the game with its saves and states, to the other side.
    share_browser_go_to(&browser, false, &gba);
    update(&browser, &folders);
    share_browser_select(&browser, false, find_entry(&browser.local, "Metroid Fusion.gba"), &folders);
    browser.remote_roots.push_back(make_entry(NetShareKind::games, "ROMS", 0, 0));
    browser.remote_roots.push_back(make_entry(NetShareKind::saves, "SAVES", 0, 0));
    browser.remote_roots.push_back(make_entry(NetShareKind::states, "STATES", 0, 0));
    browser.remote.path = "ROMS/old";
    browser.remote.stale = false;
    std::vector<ShareCopy> copies;
    check(share_browser_can_copy(&browser, true, true, true), "the arrow to the other side can be used");
    check(share_browser_copies(&browser, true, true, true, false, &copies), "copies built");
    std::string game_from = gba + "/Metroid Fusion.gba";
    std::string game_to = "ROMS/gba/Metroid Fusion.gba";
    check(copies.size() == 5 && copies[0].from == game_from && copies[0].to == game_to && copies[0].to_remote &&
              copies[0].size == 100 && copies[0].mtime == DATE && !copies[0].replace,
          "the game first, then its four companions");
    std::string save_to = "SAVES/mGBA/Metroid Fusion.srm";
    std::string state1_to = "STATES/mGBA/Metroid Fusion.state1";
    std::string png_to = "STATES/mGBA/Metroid Fusion.state1.png";
    check(has_copy(&copies, &save_path, &save_to) && has_copy(&copies, &state1_path, &state1_to) &&
              has_copy(&copies, &png_path, &png_to),
          "the saves and states go to the same core folder");

    // Without its saves and states, and with MIRROR FOLDER STRUCTURE off.
    copies.clear();
    check(share_browser_copies(&browser, true, false, true, false, &copies) && copies.size() == 1, "without companions: the game only");
    copies.clear();
    check(share_browser_copies(&browser, true, true, false, false, &copies) && copies.size() == 5 &&
              copies[0].to == "ROMS/old/Metroid Fusion.gba",
          "mirror off: the game goes into the folder open there");
    check(has_copy(&copies, &save_path, &save_to), "mirror off: the saves still go by path");
    copies.clear();
    browser.remote.path.clear();
    check(!share_browser_can_copy(&browser, true, true, false) && !share_browser_copies(&browser, true, true, false, false, &copies) &&
              copies.empty(),
          "mirror off, nothing open there: nowhere to copy");
    check(share_browser_copies(&browser, true, true, true, false, &copies) && copies[0].to == game_to,
          "mirror on, nothing open there: mirrored");
    copies.clear();

    // Waiting for the other side, or for the saves and states.
    browser.remote.waiting = true;
    check(!share_browser_can_copy(&browser, true, true, true), "not while the other side is being listed");
    browser.remote.waiting = false;
    browser.companions.folders.push_back("x");
    check(!share_browser_can_copy(&browser, true, true, true), "not while its saves and states are being looked up");
    check(share_browser_can_copy(&browser, true, false, true), "...unless they don't go along");
    browser.companions.folders.clear();
    // A file that's no game's: no companions go along.
    share_browser_select(&browser, false, find_entry(&browser.local, "Metroid Fusion Extra.gba"), &folders);
    check(share_browser_copies(&browser, true, true, true, false, &copies) && copies.size() == 2,
          "the other game's own save goes with it");
    copies.clear();
    // No file selected.
    share_browser_select(&browser, false, -1, &folders);
    check(!share_browser_can_copy(&browser, true, true, true) && !share_browser_copies(&browser, true, true, true, false, &copies),
          "no file selected: nothing to copy");
    // A folder isn't copied.
    browser.local.path.clear();
    update(&browser, &folders);
    browser.local.stale = true;
    update(&browser, &folders);
    share_browser_select(&browser, false, 0, &folders);
    check(!share_browser_can_copy(&browser, true, true, true), "a folder selected isn't copied");
}

// The other side's: one listing at a time.
static void check_remote()
{
    ShareBrowser browser;
    std::string path;
    check(!share_browser_remote_wants_list(&browser, false, &path), "nothing is asked while nobody looks");
    check(browser.remote.stale, "...and the pane stays stale");
    check(share_browser_remote_wants_list(&browser, true, &path) && path.empty() && browser.remote.waiting &&
              browser.remote_asked && !browser.remote.stale,
          "the shared folders are asked first");
    check(!share_browser_remote_wants_list(&browser, true, &path), "one request at a time");

    std::vector<NetShareEntry> roots;
    roots.push_back(make_entry(NetShareKind::games, "ROMS", 0, 0));
    roots.push_back(make_entry(NetShareKind::saves, "SAVES", 0, 0));
    roots.push_back(make_entry(NetShareKind::states, "STATES", 0, 0));
    // LOAD GAME took the connection and that listing with it: asked again, once.
    std::string asked_again = "x";
    share_browser_ask_again(&browser);
    check(share_browser_remote_wants_list(&browser, true, &asked_again) && asked_again.empty() &&
              !share_browser_remote_wants_list(&browser, true, &asked_again),
          "a listing somebody else took is asked again");
    share_browser_set_remote_list(&browser, "", NetShareStatus::ok, &roots);
    check(!browser.remote_asked && !browser.remote.waiting && browser.remote.entries.size() == 3 &&
              browser.remote_roots.size() == 3 && browser.same_stale,
          "the answer fills the pane and the root listing");
    check(!share_browser_remote_wants_list(&browser, true, &path), "nothing more to ask");

    // An answer for a folder already left is dropped.
    std::string roms = "ROMS";
    share_browser_go_to(&browser, true, &roms);
    check(share_browser_remote_wants_list(&browser, true, &path) && path == "ROMS", "a folder is asked");
    std::string gba = "ROMS/gba";
    share_browser_go_to(&browser, true, &gba);   // left before the answer
    std::vector<NetShareEntry> late;
    late.push_back(make_entry(NetShareKind::file, "Late.gba", 1, 1));
    share_browser_set_remote_list(&browser, "ROMS", NetShareStatus::ok, &late);
    check(browser.remote.entries.size() == 3 && !browser.remote.waiting && !browser.remote_asked,
          "an answer for a folder we left is dropped");
    check(share_browser_remote_wants_list(&browser, true, &path) && path == "ROMS/gba", "the new folder is asked next");
    // An answer nobody asked for is dropped too.
    share_browser_set_remote_list(&browser, "ROMS/gba", NetShareStatus::ok, &late);
    check(browser.remote.entries.size() == 1, "the answer for the folder open is taken");
    share_browser_set_remote_list(&browser, "ROMS/gba", NetShareStatus::ok, &roots);
    check(browser.remote.entries.size() == 1, "an answer nobody waits for is dropped");
    check(browser.remote_roots.size() == 3, "only the top listing is the root listing");

    // A failed listing is kept as its status.
    std::string nowhere = "ROMS/none";
    share_browser_go_to(&browser, true, &nowhere);
    share_browser_remote_wants_list(&browser, true, &path);
    std::vector<NetShareEntry> none;
    share_browser_set_remote_list(&browser, "ROMS/none", NetShareStatus::not_found, &none);
    check(browser.remote.status == NetShareStatus::not_found && browser.remote.entries.empty(), "a failed listing says so");

    // The game's saves and states, a listing at a time.
    std::vector<NetShareEntry> games;
    games.push_back(make_entry(NetShareKind::file, "Metroid Fusion.gba", 100, DATE));
    games.push_back(make_entry(NetShareKind::file, "Zero.gba.state1.undo", 1, DATE));
    share_browser_go_to(&browser, true, &gba);
    share_browser_remote_wants_list(&browser, true, &path);
    share_browser_set_remote_list(&browser, "ROMS/gba", NetShareStatus::ok, &games);
    check(browser.remote.entries.size() == 1, "undo files are dropped from the other side's listing too");
    share_browser_select(&browser, true, 0, nullptr);
    check(browser.companions.remote && browser.companions.game == "ROMS/gba/Metroid Fusion.gba" &&
              share_browser_companions_for(&browser, true) && share_browser_companions_looking(&browser.companions),
          "the other side's game starts a lookup");
    check(browser.companions.folders.size() == 2, "SAVES and STATES are to be listed");
    check(share_browser_remote_wants_list(&browser, true, &path) && path == "SAVES" && browser.companions.waiting,
          "SAVES is asked first");
    check(!share_browser_remote_wants_list(&browser, true, &path), "one at a time");
    std::vector<NetShareEntry> saves_top;
    saves_top.push_back(make_entry(NetShareKind::folder, "mGBA", 0, 0));
    saves_top.push_back(make_entry(NetShareKind::file, "Metroid Fusion.srm", 8, DATE));   // not in a core folder: kept too
    share_browser_set_remote_list(&browser, "SAVES", NetShareStatus::ok, &saves_top);
    check(!browser.companions.waiting && browser.companions.folders.size() == 2 && browser.companions.saves == 1,
          "SAVES listed: its core folder is next");
    check(share_browser_remote_wants_list(&browser, true, &path) && path == "STATES", "STATES next");
    std::vector<NetShareEntry> states_top;
    states_top.push_back(make_entry(NetShareKind::folder, "mGBA", 0, 0));
    share_browser_set_remote_list(&browser, "STATES", NetShareStatus::ok, &states_top);
    check(share_browser_remote_wants_list(&browser, true, &path) && path == "SAVES/mGBA", "then SAVES' core folder");
    std::vector<NetShareEntry> core_saves;
    core_saves.push_back(make_entry(NetShareKind::file, "Metroid Fusion.World.srm", 8, DATE));
    core_saves.push_back(make_entry(NetShareKind::file, "Metroid Fusion Extra.srm", 8, DATE));
    share_browser_set_remote_list(&browser, "SAVES/mGBA", NetShareStatus::ok, &core_saves);
    check(share_browser_remote_wants_list(&browser, true, &path) && path == "STATES/mGBA", "and STATES' core folder");
    std::vector<NetShareEntry> core_states;
    core_states.push_back(make_entry(NetShareKind::file, "Metroid Fusion.state1", 20, DATE));
    core_states.push_back(make_entry(NetShareKind::file, "Metroid Fusion.state1.png", 5, DATE));
    core_states.push_back(make_entry(NetShareKind::file, "Metroid Fusion.state2", 20, DATE));
    share_browser_set_remote_list(&browser, "STATES/mGBA", NetShareStatus::ok, &core_states);
    check(!share_browser_companions_looking(&browser.companions) && !share_browser_remote_wants_list(&browser, true, &path),
          "all found, nothing more is asked");
    check(browser.companions.saves == 1 && browser.companions.states == 2 && browser.companions.files.size() == 4,
          "one save, two states and a picture on the other side");

    // Its copies come to this side.
    browser.local_roots.push_back(make_entry(NetShareKind::games, "roms", 0, 0));
    browser.local_roots.push_back(make_entry(NetShareKind::saves, "SAVES", 0, 0));
    browser.local_roots.push_back(make_entry(NetShareKind::states, "STATES", 0, 0));
    browser.local.path = "roms/here";
    browser.local.stale = false;
    std::vector<ShareCopy> copies;
    check(share_browser_copies(&browser, false, true, true, false, &copies) && copies.size() == 5 && !copies[0].to_remote &&
              copies[0].from == "ROMS/gba/Metroid Fusion.gba" && copies[0].to == "roms/gba/Metroid Fusion.gba",
          "to this side, mirrored");
    std::string from = "STATES/mGBA/Metroid Fusion.state2";
    std::string to = "STATES/mGBA/Metroid Fusion.state2";
    check(has_copy(&copies, &from, &to), "its states come along");
    copies.clear();
    check(share_browser_copies(&browser, false, true, false, false, &copies) && copies[0].to == "roms/here/Metroid Fusion.gba",
          "to this side, into the folder open");

    // A lookup interrupted by a listing that fails: the folder is skipped.
    ShareBrowser failing;
    failing.remote_roots = roots;
    failing.remote.entries = games;
    failing.remote.stale = false;
    failing.remote.selected = 0;
    share_browser_select(&failing, true, 0, nullptr);
    share_browser_remote_wants_list(&failing, true, &path);
    share_browser_set_remote_list(&failing, "SAVES", NetShareStatus::refused, &none);
    check(failing.companions.folders.size() == 1 && !failing.companions.waiting, "a failed folder is skipped");

    // The other piccolo leaves: its side starts over, ours stays.
    share_browser_add_conflict(&browser, &copies[0]);
    browser.local.selected = 3;
    share_browser_reset_remote(&browser);
    check(browser.remote.path.empty() && browser.remote.stale && browser.remote_roots.empty() && !browser.remote_asked &&
              browser.conflicts.empty() && browser.companions.game.empty() && browser.same_stale,
          "reset_remote: its listings, lookup and conflicts go");
    check(browser.local.selected == 3 && !browser.local_roots.empty(), "reset_remote leaves this side alone");
    // A lookup on this side is kept.
    ShareBrowser mine;
    mine.companions.remote = false;
    mine.companions.game = "roms/x.gba";
    share_browser_reset_remote(&mine);
    check(mine.companions.game == "roms/x.gba", "this side's lookup stays");

    // A new window: asked again whatever was on its way.
    ShareBrowser opened;
    opened.local.stale = false;
    opened.remote.stale = false;
    opened.remote.waiting = true;
    opened.remote_asked = true;
    opened.companions.waiting = true;
    opened.same_stale = false;
    share_browser_reset(&opened);
    check(opened.local.stale && opened.remote.stale && !opened.remote.waiting && !opened.remote_asked &&
              !opened.companions.waiting && opened.same_stale,
          "reset: everything listed again");
}

// Same name, size and date.
static void check_same()
{
    ShareBrowser browser;
    NetShareLinkStatus link = connected_link();
    browser.local.stale = false;
    browser.remote.stale = false;
    browser.local.entries.push_back(make_entry(NetShareKind::file, "Both.gba", 10, DATE));
    browser.local.entries.push_back(make_entry(NetShareKind::file, "OtherSize.gba", 10, DATE));
    browser.local.entries.push_back(make_entry(NetShareKind::file, "OtherDate.gba", 10, DATE));
    browser.local.entries.push_back(make_entry(NetShareKind::file, "NoDate.gba", 10, 0));
    browser.local.entries.push_back(make_entry(NetShareKind::file, "OnlyHere.gba", 10, DATE));
    browser.local.entries.push_back(make_entry(NetShareKind::folder, "Folder", 0, DATE));
    browser.remote.entries.push_back(make_entry(NetShareKind::file, "Both.gba", 10, DATE));
    browser.remote.entries.push_back(make_entry(NetShareKind::file, "OtherSize.gba", 11, DATE));
    browser.remote.entries.push_back(make_entry(NetShareKind::file, "OtherDate.gba", 10, DATE + 1));
    browser.remote.entries.push_back(make_entry(NetShareKind::file, "NoDate.gba", 10, 0));
    browser.remote.entries.push_back(make_entry(NetShareKind::file, "OnlyThere.gba", 10, DATE));
    browser.remote.entries.push_back(make_entry(NetShareKind::folder, "Folder", 0, DATE));
    share_browser_update(&browser, nullptr, &link);
    check(browser.any_same && !browser.same_stale, "some file is on both sides");
    check(browser.local.same.size() == 6 && browser.local.same[0] == 1, "the same name, size and date is grey");
    check(browser.local.same[1] == 0 && browser.local.same[2] == 0, "another size or date isn't");
    check(browser.local.same[3] == 0 && browser.local.same[4] == 0 && browser.local.same[5] == 0,
          "an unknown date, a file only here and a folder aren't");
    check(browser.remote.same.size() == 6 && browser.remote.same[0] == 1 && browser.remote.same[4] == 0,
          "the other side's marks too");

    // Not connected, or its listing on its way: no marks.
    browser.same_stale = true;
    share_browser_update(&browser, nullptr, nullptr);
    check(!browser.any_same && browser.local.same.empty() && browser.remote.same.empty(), "no connection: no marks");
    browser.same_stale = true;
    browser.remote.waiting = true;
    share_browser_update(&browser, nullptr, &link);
    check(!browser.any_same && browser.local.same.empty(), "the other side being listed: no marks");
    browser.remote.waiting = false;
    NetShareLinkStatus no_share = connected_link();
    no_share.caps = 0;
    browser.same_stale = true;
    share_browser_update(&browser, nullptr, &no_share);
    check(!browser.any_same, "connected without FILE TRANSFER: no marks");
    // A new listing of the other side asks for new marks.
    browser.remote.waiting = true;
    std::vector<NetShareEntry> entries;
    entries.push_back(make_entry(NetShareKind::file, "OnlyHere.gba", 10, DATE));
    browser.remote.path = "x";
    share_browser_set_remote_list(&browser, "x", NetShareStatus::ok, &entries);
    share_browser_update(&browser, nullptr, &link);
    check(browser.any_same && browser.local.same[4] == 1 && browser.local.same[0] == 0, "marks worked out again");
    // Marks not worked out again until something changes.
    browser.local.same[0] = 7;
    share_browser_update(&browser, nullptr, &link);
    check(browser.local.same[0] == 7, "not every frame");
}

// The queue of copies that found a file with their name.
static void check_conflicts()
{
    ShareBrowser browser;
    std::vector<ShareCopy> copies;
    share_browser_answer_conflict(&browser, ShareAnswer::replace, &copies);
    share_browser_answer_conflict(&browser, ShareAnswer::skip, &copies);
    share_browser_answer_conflict(&browser, ShareAnswer::skip_all, &copies);
    check(copies.empty() && browser.conflicts.empty(), "answering an empty queue does nothing");
    for (int i = 0; i < 4; i++)
    {
        ShareCopy copy;
        copy.to_remote = i % 2 == 0;
        copy.from = "from" + std::to_string(i);
        copy.to = "to" + std::to_string(i);
        copy.size = 100 + static_cast<uint64_t>(i);
        copy.mtime = 5;
        share_browser_add_conflict(&browser, &copy);
    }
    check(browser.conflicts.size() == 4, "conflicts queue up");
    share_browser_answer_conflict(&browser, ShareAnswer::none, &copies);
    check(browser.conflicts.size() == 4 && copies.empty(), "no answer, no change");
    share_browser_answer_conflict(&browser, ShareAnswer::replace, &copies);
    check(browser.conflicts.size() == 3 && copies.size() == 1 && copies[0].replace && copies[0].from == "from0" &&
              copies[0].to == "to0" && copies[0].to_remote && copies[0].size == 100,
          "REPLACE copies the first again, replacing");
    share_browser_answer_conflict(&browser, ShareAnswer::skip, &copies);
    check(browser.conflicts.size() == 2 && copies.size() == 1 && browser.conflicts[0].from == "from2", "SKIP drops the first");
    share_browser_answer_conflict(&browser, ShareAnswer::replace_all, &copies);
    check(browser.conflicts.empty() && copies.size() == 3 && copies[1].from == "from2" && copies[2].from == "from3" &&
              copies[1].replace && copies[2].replace && copies[1].to_remote && !copies[2].to_remote,
          "REPLACE ALL copies every one, in order");
    for (int i = 0; i < 3; i++)
    {
        ShareCopy copy;
        copy.from = "again" + std::to_string(i);
        share_browser_add_conflict(&browser, &copy);
    }
    copies.clear();
    share_browser_answer_conflict(&browser, ShareAnswer::skip_all, &copies);
    check(browser.conflicts.empty() && copies.empty(), "SKIP ALL drops every one");

    // The message of a copy that didn't go well.
    std::string message = "ALREADY THERE: x";
    share_browser_set_message(&browser, &message);
    check(browser.message == message, "the message is kept");
    std::string none;
    share_browser_set_message(&browser, &none);
    check(browser.message.empty(), "and cleared");

    // A copy that went well: both sides are listed again.
    browser.local.stale = false;
    browser.remote.stale = false;
    share_browser_copy_done(&browser);
    check(browser.local.stale && browser.remote.stale, "a finished copy lists both sides again");
}

static bool has_op(const std::vector<ShareOp>* ops, LocalOpKind kind, const char* path, const char* to)
{
    for (size_t i = 0; i < ops->size(); i++)
    {
        const ShareOp* op = &(*ops)[i];
        if (op->kind == kind && op->path == path && (to == nullptr || op->to == to))
        {
            return true;
        }
    }
    return false;
}

// FILE MANAGER (2026-12-01): focus, several picks, both panes on this
// piccolo, the changes it builds (rename with the saves and states, DELETE
// asked first, new folder), MOVE, and back to the top when SETTINGS changes.
static void check_file_manager(const std::string* folder)
{
    NetShareFolders folders;
    NetShareFolderPaths paths;
    paths.games.push_back(*folder + "/roms");
    paths.saves = *folder + "/saves";
    paths.states = *folder + "/states";
    net_share_set_folders(&folders, &paths);

    ShareBrowser browser;
    share_browser_set_right_here(&browser, true);
    update(&browser, &folders);
    std::string path;
    check(!browser.remote.stale && browser.remote.entries.size() == browser.local_roots.size() &&
              browser.remote_roots.size() == browser.local_roots.size(),
          "THIS PICCOLO on the right: listed from our folders");
    check(!share_browser_remote_wants_list(&browser, true, &path), "nothing asked over the network");
    check(share_browser_pane_here(&browser, true) && share_browser_pane_here(&browser, false), "both panes here");

    std::string games = root_name(&browser.local_roots, NetShareKind::games);
    std::string gba = games + "/gba";
    share_browser_go_to(&browser, false, &gba);
    share_browser_go_to(&browser, true, &games);
    update(&browser, &folders);

    // Picks: a click, Ctrl, Shift; the pane clicked takes the focus.
    int32_t fusion = find_entry(&browser.local, "Metroid Fusion.gba");
    int32_t extra = find_entry(&browser.local, "Metroid Fusion Extra.gba");
    share_browser_set_focus(&browser, true);
    share_browser_pick(&browser, false, fusion, SharePickMode::only, &folders);
    check(!browser.focus_remote, "a click on the left gives it the focus");
    check(share_browser_picked_count(&browser, false) == 1 && browser.companions.game == gba + "/Metroid Fusion.gba",
          "one game picked, its saves and states found");
    share_browser_pick(&browser, false, extra, SharePickMode::toggle, &folders);
    check(share_browser_picked_count(&browser, false) == 2, "Ctrl adds one");
    share_browser_pick(&browser, false, extra, SharePickMode::toggle, &folders);
    check(share_browser_picked_count(&browser, false) == 1, "Ctrl again takes it out");
    share_browser_pick(&browser, false, 0, SharePickMode::only, &folders);
    share_browser_pick(&browser, false, static_cast<int32_t>(browser.local.entries.size()) - 1, SharePickMode::range,
                       &folders);
    check(share_browser_picked_count(&browser, false) == browser.local.entries.size(), "Shift picks the range");

    // COPY of several files, here: no saves and states with more than one.
    share_browser_pick(&browser, false, fusion, SharePickMode::only, &folders);
    share_browser_pick(&browser, false, extra, SharePickMode::toggle, &folders);
    std::vector<ShareCopy> copies;
    std::string fusion_from = gba + "/Metroid Fusion.gba";
    std::string fusion_to = games + "/Metroid Fusion.gba";
    check(share_browser_copies(&browser, true, true, false, false, &copies) && copies.size() == 2 && copies[0].here &&
              !copies[0].move && has_copy(&copies, &fusion_from, &fusion_to),
          "two files copied into the folder open on the right, here");
    copies.clear();
    check(share_browser_copies(&browser, true, true, false, true, &copies) && copies.size() == 2 && copies[1].move,
          "MOVE marks them");
    ShareOp source = share_browser_move_source(&browser, &copies[0]);
    check(source.here && source.kind == LocalOpKind::remove && source.path == copies[0].from,
          "a confirmed MOVE deletes the original here");
    ShareCopy fetched;
    fetched.to_remote = false;
    fetched.from = "ROMS/x.gba";
    check(!share_browser_move_source(&browser, &fetched).here, "a MOVE from the other piccolo deletes there");
    share_browser_move_started(&browser, &copies[0]);
    share_browser_move_started(&browser, &copies[1]);
    std::vector<ShareOp> after;
    check(share_browser_is_move(&browser, true, &copies[0].from, &copies[0].to), "a MOVE waits for its copy");
    check(share_browser_move_ended(&browser, true, &copies[0].from, &copies[0].to, NetShareStatus::mismatch, &after) &&
              after.empty(),
          "a MOVE whose copy failed keeps the original");
    check(share_browser_move_ended(&browser, true, &copies[1].from, &copies[1].to, NetShareStatus::ok, &after) &&
              after.size() == 1 && after[0].kind == LocalOpKind::remove && after[0].path == copies[1].from,
          "a MOVE whose copy was confirmed deletes the original");
    check(browser.moves.empty() && !share_browser_move_ended(&browser, true, &copies[1].from, &copies[1].to,
                                                             NetShareStatus::ok, &after),
          "each MOVE ends once; a plain copy isn't one");

    // RENAME: one entry, not at the top; a game takes its saves and states.
    check(!share_browser_can_rename(&browser, false), "RENAME with two picked: grey");
    share_browser_pick(&browser, false, fusion, SharePickMode::only, &folders);
    check(share_browser_can_rename(&browser, false), "RENAME with one picked");
    std::string taken = "metroid fusion extra.gba";
    std::vector<ShareOp> ops;
    check(share_browser_name_problem(&browser, false, &taken, true) == ShareNameProblem::exists &&
              !share_browser_rename(&browser, false, &taken, &ops) && ops.empty(),
          "not to a name taken");
    std::string name = "Fusion.gba";
    check(share_browser_rename(&browser, false, &name, &ops) && ops.size() == 5 && ops[0].here,
          "the game and its save, two states and a picture");
    std::string saves = root_name(&browser.local_roots, NetShareKind::saves);
    std::string states = root_name(&browser.local_roots, NetShareKind::states);
    check(has_op(&ops, LocalOpKind::rename, (gba + "/Metroid Fusion.gba").c_str(), (gba + "/Fusion.gba").c_str()) &&
              has_op(&ops, LocalOpKind::rename, (saves + "/mGBA/Metroid Fusion.srm").c_str(),
                     (saves + "/mGBA/Fusion.srm").c_str()) &&
              has_op(&ops, LocalOpKind::rename, (states + "/mGBA/Metroid Fusion.state1.png").c_str(),
                     (states + "/mGBA/Fusion.state1.png").c_str()),
          "each to the new name");
    ops.clear();
    name = "Metroid Fusion.agb";
    check(share_browser_rename(&browser, false, &name, &ops) && ops.size() == 1,
          "only the extension changed: the saves and states stay");
    ops.clear();

    // NEW FOLDER: inside a shared folder, a name not taken.
    name = "new";
    check(share_browser_make_folder(&browser, false, &name, &ops) && ops.size() == 1 &&
              ops[0].kind == LocalOpKind::make_folder && ops[0].path == gba + "/new",
          "a new folder in the folder open");
    name = ".hidden";
    check(!share_browser_make_folder(&browser, false, &name, &ops) && ops.size() == 1, "not a hidden name");
    ops.clear();

    // DELETE: asked first, with the saves and states when ticked.
    share_browser_ask_delete(&browser, false, true);
    check(browser.delete_asked.size() == 5 && browser.delete_asked[0].kind == LocalOpKind::remove,
          "DELETE lists the game, its save and states");
    share_browser_answer_delete(&browser, false, &ops);
    check(ops.empty() && browser.delete_asked.empty(), "NO deletes nothing");
    share_browser_ask_delete(&browser, false, false);
    check(browser.delete_asked.size() == 1, "without its saves and states: the game alone");
    share_browser_answer_delete(&browser, true, &ops);
    check(ops.size() == 1 && ops[0].path == gba + "/Metroid Fusion.gba" && browser.delete_asked.empty(),
          "YES gives the deletes");
    ops.clear();

    // At the top: the shared folders are SETTINGS' to change.
    std::string top;
    share_browser_go_to(&browser, true, &top);
    update(&browser, &folders);
    share_browser_pick(&browser, true, 0, SharePickMode::only, &folders);
    check(browser.focus_remote && !share_browser_can_rename(&browser, true) && !share_browser_can_delete(&browser, true) &&
              !share_browser_can_make_folder(&browser, true),
          "no RENAME / DELETE / NEW FOLDER among the shared folders");

    // A change that failed says so; one that worked lists again.
    std::string said = "THAT NAME IS TAKEN.";
    share_browser_op_done(&browser, NetShareStatus::exists, &said);
    check(browser.message == said, "a failed change's message");
    share_browser_op_done(&browser, NetShareStatus::ok, &said);
    check(browser.local.stale && browser.remote.stale, "a change done: both panes listed again");

    // SETTINGS changed: both panes here back to the top.
    share_browser_go_to(&browser, true, &gba);
    update(&browser, &folders);
    share_browser_folders_changed(&browser);
    check(browser.local.path.empty() && browser.remote.path.empty() && browser.local.stale, "back to the top");

    // The other piccolo on the right again: asked over the network.
    share_browser_set_right_here(&browser, false);
    check(!browser.right_here && share_browser_remote_wants_list(&browser, true, &path) && path.empty() &&
              !share_browser_pane_here(&browser, true),
          "the other piccolo's pane is asked for again");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <scratch directory>\n", argv[0]);
        return 2;
    }
    host_log_set_min_level(LogLevel::error);
    std::string folder = argv[1];
    host_fs_make_directories(folder.c_str());
    char canonical[4096] = {};
    if (!host_fs_canonical(folder.c_str(), canonical, sizeof(canonical)))
    {
        std::printf("FAIL scratch folder\n");
        return 1;
    }
    std::string scratch = canonical;
    make_files(&scratch);
    check_local(&scratch);
    check_remote();
    check_same();
    check_conflicts();
    check_file_manager(&scratch);
    return test_result("share browser");
}
