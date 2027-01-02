#pragma once

// piccolo's "load game" window, in the retro style (retro_ui theme):
//
//   +- LOAD GAME ------------------------------------------+
//   | FILTER [ mario                                     ] |
//   | CORE   [ Snes9x 1.63                             v ] |
//   | FOLDER [ /home/user/roms                         v ] |
//   | +--------------------------------------------------+ |
//   | | ..                                               | |
//   | | Super Mario hacks             (a folder)         | |
//   | | Super Mario World (USA).sfc                      | |
//   | +--------------------------------------------------+ |
//   | /home/user/Downloads/...                             |
//   | [x] SHOW ALL FILES                   [BROWSE] [LOAD] |
//   +-------------------------------------------------------+
//
// The core is picked first; the file list shows only what that core says it
// can load (its own extension list, from the core catalog). Only cores that
// load games are offered (load_game_rules.h): a standalone core starts from
// GAME > START CORE, and one that does both (DOSBox) is here only to load a
// game (Andrés, 2026-12-15). FILTER narrows
// the list to the names with its text in them. Folders come first, then files,
// in one list as wide as the window (Andrés, 2026-12-26). Double-click a file or
// press LOAD to start it; click a folder to open it.
//
// Zip and 7z archives are always in the file list (never filtered: what's
// inside isn't known until one is opened). Selecting one peeks at its index
// and the line under the list says what LOAD will do (content_archive.h):
//   - the core takes archives whole (arcade cores, block_extract): the archive;
//   - else, exactly one file inside the core can load: that file
//     ("a.7z#dir/Game.sfc", extracted by the core session);
//   - else: opens it as a folder, like BROWSE, which always does that.
// FOLDER jumps to one of the game folders (SETTINGS > GENERAL), HOME or (Android)
// an SD card / USB drive, and shows the one we're in. The picker isn't limited to them: they're only
// places to start (the network is limited to them, not the local user).
// Esc or the window's close button closes the picker.
//
// The same window chooses a folder (file_picker_open_folder: SETTINGS' game
// folders): CHOOSE FOLDER, no core, only folders (archives aren't folders
// here), and USE THIS FOLDER picks the folder shown. On a phone or a console
// it's a page too, with LOAD GAME's rows.
//
// GAME > START CORE (the desktop, file_picker_open_start_core) is the same
// window, simpler: STANDALONE CORES, the cores that start without a game, in
// a list, and START. (On a phone or a console LOAD GAME's page has that list.)
//
// It also picks a shader preset (FilePickerMode::shader_preset, from
// SETTINGS > SHADER > CHOOSE): no core row, only presets (.slangp, or .glpreset on OpenGL ES), no archives
// (presets are always plain files), and NONE / USE instead of the game
// buttons. It can go to any folder (e.g. a full slang-shaders checkout).
//
// Split like every window: file_picker_update lists the folder when it
// changed and file_picker_state fills what the window shows (no GUI),
// file_picker_draw draws it and records what was clicked, and
// file_picker_apply acts on it (no GUI): goes to a folder, selects and peeks
// at a file, picks the core, makes the choice. The listing, the selection and
// SHOW ALL FILES stay the picker's own state.

#include <cstdint>
#include <string>
#include <vector>

#include "archive.h"
#include "core_catalog.h"
#include "game_choice.h"
#include "localization.h"
#include "piccolo_strings.h"

#include "retro_ui_font.h"
#include "touch_columns.h"
#include "touch_list.h"   // TouchDrag

constexpr size_t  FILE_PICKER_NAME_MAX    = 256;

// Another device in FOLDER's list (LOAD GAME only, Andrés, 2027-01-01): its
// game folders are browsed like the ones here. `directory` is then its
// address (device_address.h): "device:" the devices, "device:<key>" its game
// folders, "device:<key>/ROMS/gba" one of their folders.
struct FilePickerDevice
{
    std::string name;
    std::string address;       // "device:<key>"
    const char* state = "";    // ON THIS NETWORK, ONLINE...
    bool        lit = false;   // it can be reached now
};

// A file or a folder of another device, as it was listed.
struct FilePickerRemoteFile
{
    std::string name;
    std::string address;       // files
    uint64_t    size = 0;
    bool        folder = false;
    bool        cached = false;   // a copy is in the cache
};

// The folder of another device asked for, and how that went.
enum class FilePickerRemoteState
{
    none,        // nothing asked yet
    asking,      // connecting, or listing
    listed,
    away,        // not connected: its games in the cache are listed
    busy,        // the same, while FILE MANAGER's copy has the connection
    refused,     // it doesn't give us FILE TRANSFER
    not_found,   // the folder isn't there any more
};

enum class FilePickerMode
{
    game,            // LOAD GAME: a core and a file
    folder,          // CHOOSE FOLDER: a folder
    shader_preset,   // a preset for the SHADER setting (shader_extension)
    start_core,      // START CORE: a core started without a game (STANDALONE CORES)
};

// On a page: what it shows (load_game_page.h). CHOOSE FOLDER has only the first two.
enum class FilePickerPage
{
    files,
    places,       // FOLDER's list
    cores,        // the cores for the file picked
    standalone,   // STANDALONE CORES
};

enum class FilePickerPress;

// What LOAD GAME knows of other devices. The app fills `devices` and answers
// what is asked (app_devices.cpp): the picker never connects to anything.
struct FilePickerRemote
{
    bool                              offered = false;   // file_picker_offer_devices
    std::vector<FilePickerDevice>     devices;
    FilePickerRemoteState             state = FilePickerRemoteState::none;
    std::string                       folder;            // the folder `state` and `entries` are about
    std::vector<FilePickerRemoteFile> entries;           // all of them
    std::vector<FilePickerRemoteFile> files;             // the ones listed: picker->files, index by index
    // An archive there is copied here before its inside is read: the one
    // asked for, what was pressed on it, and the copy once it's here.
    std::string                       wanted_archive;
    FilePickerPress                   wanted_press = {};
    std::string                       archive;
    std::string                       archive_file;
};

struct FilePicker
{
    bool open = false;
    FilePickerMode mode = FilePickerMode::game;
    char directory[LIBRETRO_PATH_MAX] = {};

    int32_t core_index = -1;   // index into the catalog; -1 = none chosen yet
    std::vector<std::string> game_folders;   // FOLDER's choices (copied at open), then HOME
    std::vector<std::string> volumes;        // then SD cards / USB drives (Android), read when FOLDER opens
    bool    show_all   = false;
    char    shader_extension[16] = ".slangp";   // shader_preset mode: the files listed

    // Current folder's contents, sorted (case-insensitive). Re-read when the
    // folder, the core, "show all" or (on a page) the cores installed change;
    // the file selected stays selected while it is still listed.
    // Any number of them (a full No-Intro set is thousands); only the rows
    // in view are drawn (retro_ui_begin_clipped).
    std::vector<std::string> folders;
    std::vector<std::string> files;
    int32_t selected_file = -1;
    // FILTER: only the names with this text in them (any case) are listed;
    // cleared when the folder changes. Typed in the window (the drawing edits
    // it); file_picker_update lists the matches again when it changes.
    char filter[FILE_PICKER_NAME_MAX] = {};
    char filter_listed[FILE_PICKER_NAME_MAX] = {};    // what shown_* were made for
    char filter_folder[LIBRETRO_PATH_MAX] = {};       // the folder it was typed in
    std::vector<uint32_t> shown_folders;              // indices into folders / files
    std::vector<uint32_t> shown_files;
    bool    listing_stale = true;
    bool    list_from_top = false;   // another folder: the window's list shows from its first row (taken by the drawing)
    // ALTERNATE's tap (a gamepad, the keyboard's key): FILTER takes the focus (not typed in: A or a click types).
    // Set by the app, taken by the drawing.
    bool    focus_filter = false;

    // An archive's listing: the one browsed (`directory` is "a.7z#" or
    // "a.7z#dir") or peeked at, read once rather than on every change.
    std::string               archive_path;
    std::vector<ArchiveEntry> archive_entries;
    bool                      archive_readable = false;

    // The archive selected in the file list, from its listing.
    int32_t     peek_loadable = 0;   // files inside the chosen core can load
    std::string peek_single;         // the one file, when peek_loadable == 1

    // On a page (phones, consoles) the core is asked after the file (load_game_rules.h).
    bool                 on_page = false;
    FilePickerPage       page = FilePickerPage::files;
    bool                 page_opened = false;    // a list just came up: its first row takes the focus
    std::vector<int32_t> cores;                  // cores / standalone / START CORE: what's listed (indices into the catalog)
    bool                 browse_offered = false; // cores: BROWSE ARCHIVE first (an archive with several games)
    std::string          core_file;              // cores: the file, under `directory` ("a.zip#Game.gb")
    float                page_scroll = 0.0f;     // retro pixels
    TouchDrag            page_drag;
    TouchColumns         columns;                // the files sideways, by keys
    uint64_t             tapped_ms = 0;          // the last tap on a file's name
    bool                 focus_load = false;     // LOAD takes the focus (its file was just picked)
    bool                 folder_focused = false; // CHOOSE FOLDER: the gamepad's focus is on a folder (its A opens it)
    std::string          place_focused;          // ... in FOLDER's list: the path of the place with the focus
    // START A DIFFERENT GAME (the link cable's consoles): LOAD GAME for one
    // more console of the game's core. Its CORE is the game's, read-only (the
    // cable joins one core); no START WITHOUT GAME, no STANDALONE CORES, and
    // on a page no core asked after the file. `title` names the console
    // (LOAD GAME · GAME BOY ADVANCE 2); empty: LOAD GAME's own.
    bool                 core_locked = false;
    std::string          title;
    FilePickerRemote     remote;
};

// Opens the window in `directory` with `core_path` preselected (either may be
// "" or not exist: then the first game folder that exists, else the home
// folder / the first usable core).
void file_picker_open(FilePicker* picker, const CoreCatalog* catalog, const char* directory, const char* core_path,
                      const std::vector<std::string>* game_folders);

// After file_picker_open (and file_picker_on_page): FOLDER has other devices
// too, and `directory` may be a folder of one (the last game's).
void file_picker_offer_devices(FilePicker* picker, const char* directory);
// The folder of another device the picker waits for (nullptr: none), and the
// answer. `entries`: with `away` or `busy`, its games in the cache, in any folder.
const char* file_picker_wanted_folder(const FilePicker* picker);
void file_picker_give_folder(FilePicker* picker, const char* address, FilePickerRemoteState state,
                             const std::vector<FilePickerRemoteFile>* entries);
// It was `busy` and the connection is free: the folder is asked for again.
void file_picker_ask_again(FilePicker* picker);
// The archive of another device it waits for (nullptr: none), and its copy
// here ("": it didn't come, or CANCEL).
const char* file_picker_wanted_archive(const FilePicker* picker);
void file_picker_give_archive(FilePicker* picker, const char* address, const char* file);

// After file_picker_open (and file_picker_on_page): the CORE is `core_path`'s
// and can't change; `title` is the window's (see core_locked). False when the
// catalog doesn't have that core (the picker is left as it was).
bool file_picker_lock_core(FilePicker* picker, const CoreCatalog* catalog, const char* core_path, const char* title);

// After file_picker_open or file_picker_open_folder, on a phone or a console:
// a page with big rows (load_game_page.h). LOAD GAME asks for the core after the file.
void file_picker_on_page(FilePicker* picker);
// A gamepad's BACK there: out of a list, or up one folder. False: nothing to go back to
// (the folder above can't be read either: only file_picker_back finds that out).
bool file_picker_has_back(const FilePicker* picker);   // ... would it do something?
bool file_picker_back(FilePicker* picker);

// Opens CHOOSE FOLDER in `directory` (if it's a folder that exists; else
// the first game folder that does, else the home folder).
void file_picker_open_folder(FilePicker* picker, const char* directory, const std::vector<std::string>* game_folders);

// Opens START CORE: STANDALONE CORES, none selected yet.
void file_picker_open_start_core(FilePicker* picker, const CoreCatalog* catalog);

// The catalog's order changes when it's read again (a core installed, updated
// or removed), and the picker remembers cores by their place in it. So, around
// a scan: the chosen core's file before ("" none), and after it that core in
// its new place. Gone: as when the window opened. The lists of cores are made
// again, and on a page the files, which are the ones some core opens.
std::string file_picker_core_file(const FilePicker* picker, const CoreCatalog* catalog);
void file_picker_cores_scanned(FilePicker* picker, const CoreCatalog* catalog, const char* core_file);

// Opens the window to pick a shader preset, in `directory` (if it doesn't
// exist: the home folder).
// `extension`: the presets this GPU path takes (".slangp" on Vulkan, ".glpreset" on OpenGL ES).
void file_picker_open_shader(FilePicker* picker, const char* directory, const char* extension);

// A file's size at the right of its row, and if it's in the cache (a file of another device; else "").
std::string file_picker_row_detail(const FilePicker* picker, uint32_t file, const Localization* strings);
// What an empty list says: why nothing is in it.
Str file_picker_empty_text(const FilePicker* picker);

// FILTER is on screen: in the window always; on a page, in the files' list (not FOLDER's or the cores').
bool file_picker_shows_filter(const FilePicker* picker);
// A folder's or a file's row text, on a page and in the window alike: its
// symbol (a folder, an archive, any other file), a space, its name.
std::string file_picker_row_name(const char* name, bool folder);

// Every frame before file_picker_state: the folder listed again when the
// folder, the core, SHOW ALL FILES or the cores installed changed.
void file_picker_update(FilePicker* picker, const CoreCatalog* catalog);

// What the window shows from the rest of the program (and its own lines,
// made here so the drawing only draws them).
struct FilePickerState
{
    const Localization* strings = nullptr;
    const CoreCatalog*  catalog = nullptr;   // CORE's choices (only read)
    char        core_preview[LIBRETRO_INFO_TEXT_MAX * 2 + 8] = {};   // the chosen core, its version
    const char* folder_preview = "";         // FOLDER's text (a game folder, HOME or where we are)
    char        folder_text[LIBRETRO_PATH_MAX] = {};   // ...where we are, as shown (an archive's '#' as a '/')
    bool        standalone = false;          // some core starts alone: STANDALONE CORES shows (on_page)
    bool        selected_archive = false;    // the selected file is an archive (BROWSE)
    char        where[LIBRETRO_PATH_MAX + 300] = {};   // the line under the list
    const char* empty = "";                  // what an empty list says
};

enum class FilePickerPress
{
    none,
    core,          // a core from CORE (`index` into the catalog)
    game_folder,   // a game folder from FOLDER (`index`)
    home,          // HOME from FOLDER
    device,        // another device from FOLDER (`index` into remote.devices)
    volume,        // an SD card / USB drive / drive from FOLDER (`index`)
    parent,        // ".."
    open_folder,   // a folder in the list (`index`)
    show_all,      // SHOW ALL FILES changed
    load,          // LOAD, or a double click on a file
    browse,        // BROWSE: the selected archive as a folder
    start_alone,   // START CORE's START: the selected core without a game
    places,        // FOLDER's list (on_page)
    standalone,    // STANDALONE CORES' list (on_page)
    page_back,     // out of a list (on_page)
    use_folder,    // USE THIS FOLDER (CHOOSE FOLDER)
    shader_none,   // NONE (shader preset)
    shader_use,    // USE (shader preset)
};

struct FilePickerAction
{
    FilePickerPress press = FilePickerPress::none;
    int32_t index = -1;            // see FilePickerPress
    int32_t select_file = -1;      // a file clicked that wasn't selected
    bool    volumes_opened = false;   // FOLDER's list opened: the volumes read again
    bool    closed = false;        // Esc or the window's X
};

void file_picker_state(FilePickerState* state, const FilePicker* picker, const CoreCatalog* catalog,
                       const Localization* strings);

// Draws the window if open.
void file_picker_draw(FilePicker* picker, const FilePickerState* state, RetroUiFont* pixel_font, int32_t scale,
                      FilePickerAction* action);

// Returns true on the frame the user picked something; the picker closes
// itself then.
bool file_picker_apply(FilePicker* picker, const FilePickerAction* action, const CoreCatalog* catalog,
                       FilePickerChoice* choice);
