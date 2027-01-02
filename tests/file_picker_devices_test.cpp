// LOAD GAME on other devices (file_picker.h, FilePickerRemote), no GUI and no
// network: what the picker asks the app for, what it lists from the answers,
// the content path each pick gives, archives that come first, going back up.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "miniz.h"

#include "file_picker.h"
#include "host_fs.h"
#include "piccolo_text.h"
#include "test_check.h"

static const char* const DEVICE = "device:00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
static CoreCatalog  g_catalog;
static Localization g_strings;

static void add_core(const char* file, const char* name, const char* extensions)
{
    CoreCatalogEntry* entry = &g_catalog.entries[g_catalog.count++];
    std::snprintf(entry->file_name, sizeof(entry->file_name), "%s", file);
    entry->info.usable = true;
    std::snprintf(entry->info.name, sizeof(entry->info.name), "%s", name);
    std::snprintf(entry->info.extensions, sizeof(entry->info.extensions), "%s", extensions);
}

static FilePickerRemoteFile remote_file(const std::string& folder, const char* name, bool is_folder, bool cached)
{
    FilePickerRemoteFile file;
    file.name = name;
    file.address = folder + "/" + name;
    file.size = 8 * 1024 * 1024;
    file.folder = is_folder;
    file.cached = cached;
    return file;
}

static void put(std::vector<uint8_t>* out, uint32_t value, uint32_t bytes)
{
    for (uint32_t i = 0; i < bytes; i++)
    {
        out->push_back(static_cast<uint8_t>(value >> (8 * i)));
    }
}

static std::vector<uint8_t> zip_of(const std::string& name, const std::vector<uint8_t>* bytes)
{
    uint32_t crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes->data(), bytes->size()));
    uint32_t size = static_cast<uint32_t>(bytes->size());
    std::vector<uint8_t> common;   // from "version needed" to the name's length, the same in both headers
    put(&common, 20, 2);
    put(&common, 0, 2);
    put(&common, 0, 2);
    put(&common, 0, 4);
    put(&common, crc, 4);
    put(&common, size, 4);
    put(&common, size, 4);
    put(&common, static_cast<uint32_t>(name.size()), 2);
    std::vector<uint8_t> zip;
    put(&zip, 0x04034b50, 4);
    zip.insert(zip.end(), common.begin(), common.end());
    put(&zip, 0, 2);
    zip.insert(zip.end(), name.begin(), name.end());
    zip.insert(zip.end(), bytes->begin(), bytes->end());
    uint32_t directory = static_cast<uint32_t>(zip.size());
    put(&zip, 0x02014b50, 4);
    put(&zip, 20, 2);
    zip.insert(zip.end(), common.begin(), common.end());
    put(&zip, 0, 2);
    put(&zip, 0, 4);
    put(&zip, 0, 2);
    put(&zip, 0, 4);
    put(&zip, 0, 4);
    zip.insert(zip.end(), name.begin(), name.end());
    uint32_t directory_size = static_cast<uint32_t>(zip.size()) - directory;
    put(&zip, 0x06054b50, 4);
    put(&zip, 0, 4);
    put(&zip, 1, 2);
    put(&zip, 1, 2);
    put(&zip, directory_size, 4);
    put(&zip, directory, 4);
    put(&zip, 0, 2);
    return zip;
}

static void open_picker(FilePicker* picker, const char* directory)
{
    std::vector<std::string> none;
    file_picker_open(picker, &g_catalog, "", "/cores/mgba.so", &none);
    FilePickerDevice device;
    device.name = "Living room";
    device.address = DEVICE;
    device.lit = true;
    picker->remote.devices.push_back(device);
    file_picker_offer_devices(picker, directory);
    file_picker_update(picker, &g_catalog);
}

static bool press(FilePicker* picker, FilePickerPress what, int32_t index, FilePickerChoice* choice)
{
    FilePickerAction action;
    action.press = what;
    action.index = index;
    bool picked = file_picker_apply(picker, &action, &g_catalog, choice);
    file_picker_update(picker, &g_catalog);
    return picked;
}

static void select(FilePicker* picker, int32_t file)
{
    FilePickerAction action;
    action.select_file = file;
    FilePickerChoice choice;
    file_picker_apply(picker, &action, &g_catalog, &choice);
}

static void give(FilePicker* picker, const std::string& folder, FilePickerRemoteState state,
                 const std::vector<FilePickerRemoteFile>* entries)
{
    file_picker_give_folder(picker, folder.c_str(), state, entries);
    file_picker_update(picker, &g_catalog);
}

static bool asks(const FilePicker* picker, const std::string& folder)
{
    const char* wanted = file_picker_wanted_folder(picker);
    return wanted != nullptr && folder == wanted;
}

static std::string where(const FilePicker* picker)
{
    FilePickerState state;
    file_picker_state(&state, picker, &g_catalog, &g_strings);
    return state.where;
}

static const std::string ROMS = std::string(DEVICE) + "/ROMS";

static void to_roms(FilePicker* picker)
{
    FilePickerChoice choice;
    open_picker(picker, "");
    press(picker, FilePickerPress::device, 0, &choice);
    std::vector<FilePickerRemoteFile> root = {remote_file(DEVICE, "ROMS", true, false)};
    give(picker, DEVICE, FilePickerRemoteState::listed, &root);
    press(picker, FilePickerPress::open_folder, 0, &choice);
}

static void test_folders()
{
    FilePicker picker;
    FilePickerChoice choice;
    open_picker(&picker, "");
    check(file_picker_wanted_folder(&picker) == nullptr, "nothing is asked until a device is picked");
    press(&picker, FilePickerPress::device, 0, &choice);
    check(asks(&picker, DEVICE) && where(&picker) == "CONNECTING TO Living room...", "a device picked: its folders are asked for");
    std::vector<FilePickerRemoteFile> root = {remote_file(DEVICE, "ROMS", true, false)};
    give(&picker, DEVICE, FilePickerRemoteState::listed, &root);
    check(picker.folders.size() == 1 && file_picker_wanted_folder(&picker) == nullptr &&
              where(&picker) == "PICK ONE OF ITS GAME FOLDERS.",
          "its game folders");
    press(&picker, FilePickerPress::open_folder, 0, &choice);
    check(asks(&picker, ROMS), "one of them: asked for");
    std::vector<FilePickerRemoteFile> late;
    file_picker_give_folder(&picker, DEVICE, FilePickerRemoteState::listed, &late);
    check(asks(&picker, ROMS), "an answer about another folder is left alone");
    std::vector<FilePickerRemoteFile> games = {remote_file(ROMS, "zelda.gba", false, false), remote_file(ROMS, "hacks", true, false),
                                               remote_file(ROMS, "Metroid.gba", false, true), remote_file(ROMS, "notes.txt", false, false),
                                               remote_file(ROMS, ".hidden.gba", false, false)};
    give(&picker, ROMS, FilePickerRemoteState::listed, &games);
    check(picker.files.size() == 2 && picker.files[0] == "Metroid.gba" && picker.files[1] == "zelda.gba" && picker.folders.size() == 1,
          "in order, only what the core loads");
    check(file_picker_row_detail(&picker, 0, &g_strings) == "8.0 MB · IN THE CACHE" &&
              file_picker_row_detail(&picker, 1, &g_strings) == "8.0 MB",
          "the size, and which is in the cache");
    select(&picker, 1);
    check(press(&picker, FilePickerPress::load, -1, &choice) && ROMS + "/zelda.gba" == choice.content_path && !picker.open,
          "LOAD: the game's address");
}

static void test_up()
{
    FilePicker picker;
    FilePickerChoice choice;
    to_roms(&picker);
    press(&picker, FilePickerPress::parent, -1, &choice);
    check(std::string(picker.directory) == DEVICE, "up: the device's game folders");
    press(&picker, FilePickerPress::parent, -1, &choice);
    check(picker.folders.size() == 1 && picker.folders[0] == "Living room" && !file_picker_has_back(&picker), "up again: the devices");
    press(&picker, FilePickerPress::open_folder, 0, &choice);
    check(asks(&picker, DEVICE), "a device in that list opens");

    to_roms(&picker);
    file_picker_on_page(&picker);
    press(&picker, FilePickerPress::parent, -1, &choice);
    press(&picker, FilePickerPress::parent, -1, &choice);
    check(picker.page == FilePickerPage::places, "on a page: FOLDER's list, with the devices in it");
}

static void test_away()
{
    FilePicker picker;
    FilePickerChoice choice;
    to_roms(&picker);
    std::vector<FilePickerRemoteFile> cached = {remote_file(ROMS + "/gba", "Metroid.gba", false, true),
                                                remote_file(std::string(DEVICE) + "/MORE", "zelda.gba", false, true)};
    give(&picker, ROMS, FilePickerRemoteState::away, &cached);
    check(picker.files.size() == 2 && where(&picker) == "Living room IS NOT CONNECTED. ONLY ITS GAMES IN THE CACHE ARE SHOWN.",
          "away: its games in the cache, from every folder");
    press(&picker, FilePickerPress::parent, -1, &choice);
    check(std::strcmp(picker.directory, "device:") == 0, "away: up is the devices");
    to_roms(&picker);
    give(&picker, ROMS, FilePickerRemoteState::away, &cached);
    select(&picker, 1);
    check(press(&picker, FilePickerPress::load, -1, &choice) &&
              std::string(DEVICE) + "/MORE/zelda.gba" == choice.content_path,
          "away: a game keeps its own address");
    std::vector<FilePickerRemoteFile> none;
    to_roms(&picker);
    give(&picker, ROMS, FilePickerRemoteState::away, &none);
    check(file_picker_empty_text(&picker) == Str::picker_no_cached, "away: none in the cache");
}

// FILE MANAGER has the connection: said so, and asked again once it's free.
static void test_busy()
{
    FilePicker picker;
    FilePickerChoice choice;
    to_roms(&picker);
    std::vector<FilePickerRemoteFile> cached = {remote_file(ROMS, "Metroid.gba", false, true)};
    give(&picker, ROMS, FilePickerRemoteState::busy, &cached);
    check(picker.files.size() == 1 && file_picker_wanted_folder(&picker) == nullptr &&
              where(&picker) == "FILE MANAGER IS COPYING FILES. ONLY THE GAMES OF Living room IN THE CACHE ARE SHOWN UNTIL IT ENDS.",
          "busy: the cache's games, and why");
    select(&picker, 0);
    file_picker_ask_again(&picker);
    file_picker_update(&picker, &g_catalog);
    check(asks(&picker, ROMS) && picker.files.size() == 1, "busy: the folder is asked for again, with the list as it was");
    std::vector<FilePickerRemoteFile> games = {remote_file(ROMS, "Advance.gba", false, false), remote_file(ROMS, "Metroid.gba", false, true)};
    give(&picker, ROMS, FilePickerRemoteState::listed, &games);
    check(picker.files.size() == 2 && picker.selected_file == 1, "busy: the folder comes, and the game selected stays selected");
    file_picker_ask_again(&picker);
    check(file_picker_wanted_folder(&picker) == nullptr, "busy: a folder that came isn't asked for again");
    give(&picker, ROMS, FilePickerRemoteState::busy, &cached);
    press(&picker, FilePickerPress::parent, -1, &choice);
    check(std::strcmp(picker.directory, "device:") == 0, "busy: up is the devices, as when it's away");
}

static void test_archive(const std::string& scratch)
{
    std::vector<uint8_t> game(100, 7);
    std::vector<uint8_t> zip = zip_of("Inner.gba", &game);
    host_fs_make_directories(scratch.c_str());
    std::string copy = scratch + "/Pack.zip";
    std::ofstream(copy, std::ios::binary).write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
    std::string address = ROMS + "/Pack.zip";
    std::vector<FilePickerRemoteFile> games = {remote_file(ROMS, "Pack.zip", false, false)};

    FilePicker picker;
    FilePickerChoice choice;
    to_roms(&picker);
    give(&picker, ROMS, FilePickerRemoteState::listed, &games);
    select(&picker, 0);
    check(file_picker_wanted_archive(&picker) == nullptr, "archive: selecting it asks for nothing");
    check(!press(&picker, FilePickerPress::load, -1, &choice) && file_picker_wanted_archive(&picker) != nullptr &&
              address == file_picker_wanted_archive(&picker),
          "archive: LOAD asks for its file first");
    check(!press(&picker, FilePickerPress::none, -1, &choice), "archive: it waits");
    file_picker_give_archive(&picker, address.c_str(), copy.c_str());
    check(press(&picker, FilePickerPress::none, -1, &choice) && address + "#Inner.gba" == choice.content_path,
          "archive: once it's here, its one game");

    to_roms(&picker);
    give(&picker, ROMS, FilePickerRemoteState::listed, &games);
    select(&picker, 0);
    press(&picker, FilePickerPress::browse, -1, &choice);
    file_picker_give_archive(&picker, address.c_str(), copy.c_str());
    press(&picker, FilePickerPress::none, -1, &choice);
    check(address + "#" == picker.directory && picker.files.size() == 1 && picker.files[0] == "Inner.gba", "archive: BROWSE shows its inside");
    select(&picker, 0);
    check(press(&picker, FilePickerPress::load, -1, &choice) && address + "#Inner.gba" == choice.content_path, "archive: a game from there");

    to_roms(&picker);
    give(&picker, ROMS, FilePickerRemoteState::listed, &games);
    select(&picker, 0);
    press(&picker, FilePickerPress::load, -1, &choice);
    file_picker_give_archive(&picker, address.c_str(), "");
    check(!press(&picker, FilePickerPress::none, -1, &choice) && picker.open && ROMS == picker.directory &&
              file_picker_wanted_archive(&picker) == nullptr,
          "archive: CANCEL leaves the list as it was");

    open_picker(&picker, (address + "#").c_str());   // the last game was inside it
    check(file_picker_wanted_archive(&picker) != nullptr, "archive: opened inside one, its file is asked for");
    file_picker_give_archive(&picker, address.c_str(), "");
    file_picker_update(&picker, &g_catalog);
    check(asks(&picker, ROMS), "archive: it didn't come, so its folder");
}

// The cores' folder read again with the window open: a new core goes first.
static void scan_with_new_core(FilePicker* picker, const char* file, const char* name, const char* extensions)
{
    std::string chosen = file_picker_core_file(picker, &g_catalog);
    add_core(file, name, extensions);
    CoreCatalogEntry added = g_catalog.entries[g_catalog.count - 1];
    for (int32_t i = g_catalog.count - 1; i > 0; i--)
    {
        g_catalog.entries[i] = g_catalog.entries[i - 1];
    }
    g_catalog.entries[0] = added;
    file_picker_cores_scanned(picker, &g_catalog, chosen.c_str());
}

static void remove_first_core(void)
{
    for (int32_t i = 1; i < g_catalog.count; i++)
    {
        g_catalog.entries[i - 1] = g_catalog.entries[i];
    }
    g_catalog.count--;
}

// A core installed or removed while LOAD GAME is open: the chosen one stays chosen.
static void test_cores_scanned(void)
{
    FilePicker picker;
    std::vector<std::string> none;
    file_picker_open(&picker, &g_catalog, "", "/cores/mgba.so", &none);
    scan_with_new_core(&picker, "aaa.so", "AAA", "gba");
    check(picker.core_index == 1 && file_picker_core_file(&picker, &g_catalog) == "mgba.so", "cores read again: the same core, in its new place");

    picker.core_index = 0;
    std::string chosen = file_picker_core_file(&picker, &g_catalog);
    picker.listing_stale = false;
    remove_first_core();
    file_picker_cores_scanned(&picker, &g_catalog, chosen.c_str());
    check(file_picker_core_file(&picker, &g_catalog) == "mgba.so" && picker.listing_stale, "the chosen core removed: the first one, its files listed");

    // On a page: the question is up when another core arrives.
    file_picker_on_page(&picker);
    picker.page = FilePickerPage::cores;
    picker.core_file = "Game.gba";
    picker.cores.assign(1, 0);
    scan_with_new_core(&picker, "aaa.so", "AAA", "gba");
    check(picker.core_index == -1 && picker.cores.size() == 2 && picker.cores[1] == 1, "on a page: both cores are offered, each in its place");
    remove_first_core();

    // ...while its files show: the new core's games appear, the one selected stays.
    std::vector<FilePickerRemoteFile> games = {remote_file(ROMS, "Mario.sfc", false, false), remote_file(ROMS, "Zelda.gba", false, false)};
    FilePicker files;
    FilePickerChoice choice;
    to_roms(&files);
    file_picker_on_page(&files);
    give(&files, ROMS, FilePickerRemoteState::listed, &games);
    select(&files, 0);
    check(files.files.size() == 1 && files.files[0] == "Zelda.gba", "on a page: what some core opens");
    scan_with_new_core(&files, "aaa.so", "AAA", "sfc|gba");
    file_picker_update(&files, &g_catalog);
    check(files.files.size() == 2 && files.selected_file == 1, "on a page: a new core's games are listed at once, the selection stays");

    // ...and while it asks for the core: the file picked isn't lost.
    press(&files, FilePickerPress::load, -1, &choice);
    check(files.page == FilePickerPage::cores && files.cores.size() == 2, "on a page: two cores, it asks");
    scan_with_new_core(&files, "bbb.so", "BBB", "nes");
    file_picker_update(&files, &g_catalog);
    check(files.selected_file == 1 && press(&files, FilePickerPress::core, files.cores[0], &choice) &&
              ROMS + "/Zelda.gba" == choice.content_path,
          "on a page: the core picked after another one came starts that file");
    remove_first_core();
    remove_first_core();

    FilePicker closed;
    closed.core_index = 0;
    check(file_picker_core_file(&closed, &g_catalog).empty(), "closed: no core to keep");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_file_picker_devices_test <scratch folder>\n");
        return 1;
    }
    localization_init(&g_strings, piccolo_strings_table(), text_id(Str::count));
    std::snprintf(g_catalog.directory, sizeof(g_catalog.directory), "/cores");
    add_core("mgba.so", "mGBA", "gba");
    test_folders();
    test_up();
    test_away();
    test_busy();
    test_archive(argv[1]);
    test_cores_scanned();
    return test_result("file picker devices: all checks passed");
}
