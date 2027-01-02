// FILE MANAGER's LOAD (app_load.h).

#include "app_load.h"

#include "app.h"

#include <cstring>
#include <string>
#include <vector>

#include "archive.h"
#include "core_catalog.h"
#include "device_address.h"
#include "file_picker.h"
#include "load_game_rules.h"
#include "net_share_folders.h"
#include "piccolo_settings.h"
#include "share_browser.h"

#include "app_devices.h"
#include "app_game.h"

// The one file picked in the pane in focus, in a game folder ("": none, or
// several, or not a game's place).
static std::string picked_file(const App* app, bool* other_device)
{
    const ShareBrowser* browser = &app->share.browser;
    bool remote = browser->focus_remote;
    const SharePane* pane = remote ? &browser->remote : &browser->local;
    *other_device = !share_browser_pane_here(browser, remote);
    if (pane->path.empty() || share_browser_picked_count(browser, remote) != 1)
    {
        return "";
    }
    const std::vector<NetShareEntry>* roots = *other_device ? &browser->remote_roots : &browser->local_roots;
    if (share_browser_root_kind(roots, &pane->path) != NetShareKind::games)
    {
        return "";
    }
    for (size_t i = 0; i < pane->entries.size() && i < pane->picked.size(); i++)
    {
        if (pane->picked[i] != 0)
        {
            return pane->entries[i].kind == NetShareKind::file ? pane->path + "/" + pane->entries[i].name : std::string();
        }
    }
    return "";
}

// LOAD isn't greyed out: one file picked that some core opens, or an archive.
bool app_load_possible(const App* app)
{
    bool other_device = false;
    std::string path = picked_file(app, &other_device);
    return !path.empty() && (!other_device || !app->share.connected_device.empty()) &&
           (load_game_opens(&app->game.catalog, path.c_str()) || archive_format(path.c_str()) != ArchiveFormat::none);
}

// LOAD: FILE MANAGER closes, and the game starts (or its core is asked).
void app_load_pressed(App* app)
{
    if (!app_load_possible(app))
    {
        return;
    }
    bool other_device = false;
    std::string path = picked_file(app, &other_device);
    std::string content;
    uint64_t size = 0;
    uint64_t mtime = 0;
    if (other_device)
    {
        content = app->share.connected_device + path;
    }
    else if (net_share_resolve_get(&app->share.folders, path.c_str(), &content, &size, &mtime) != NetShareStatus::ok)
    {
        return;   // gone meanwhile: the pane lists again by itself
    }
    app->share.file_manager_window.open = false;
    app_load_content(app, content.c_str(), other_device ? "" : content.c_str());
}

// Its core asked, the last one used first; or just started when there's only one.
static void load_with(App* app, const std::string& content)
{
    AppLoad* load = &app->load;
    for (size_t i = 1; i < load->cores.size(); i++)
    {
        char path[LIBRETRO_PATH_MAX] = {};
        if (core_catalog_path(&app->game.catalog, &app->game.catalog.entries[load->cores[i]], path, sizeof(path)) &&
            std::strcmp(path, app->files.last_core) == 0)
        {
            int32_t last = load->cores[i];
            load->cores.erase(load->cores.begin() + static_cast<std::ptrdiff_t>(i));
            load->cores.insert(load->cores.begin(), last);
        }
    }
    load->content = content;
    load->selected = 0;
    load->core_open = true;
    if (load->cores.size() == 1)
    {
        LoadCoreWindowAction only;
        only.load = true;
        app_load_core_apply(app, &only);
    }
}

// LOAD GAME inside the archive: it has several games, or none a core takes.
static void open_inside(App* app, const char* content_path, const char* archive_file)
{
    FilePicker* picker = &app->settings_state.picker;
    std::vector<std::string> game_folders;
    piccolo_settings_game_folders(&app->settings, &game_folders);
    std::string inside = std::string(content_path) + "#";
    file_picker_open(picker, &app->game.catalog, inside.c_str(), app->files.last_core, &game_folders);
    if (app->phone_ui)
    {
        file_picker_on_page(picker);
    }
    file_picker_offer_devices(picker, inside.c_str());
    if (device_address_is(content_path))
    {
        picker->remote.archive = content_path;   // (its copy is here already)
        picker->remote.archive_file = archive_file;
    }
}

// `archive_file`: an archive's file here ("": it's on the other device, and
// comes first: app_devices_bring_archive calls this again with its copy).
void app_load_content(App* app, const char* content_path, const char* archive_file)
{
    AppLoad* load = &app->load;
    const CoreCatalog* catalog = &app->game.catalog;
    if (archive_format(content_path) == ArchiveFormat::none)
    {
        load_game_cores_for(catalog, content_path, &load->cores);
        load_with(app, content_path);
        return;
    }
    if (archive_file[0] == '\0')
    {
        app_devices_bring_archive(app, content_path, true);
        return;
    }
    std::vector<ArchiveEntry> entries;
    std::string single;
    archive_list(archive_file, &entries);   // (a failure is logged: nothing inside)
    if (load_game_archive_files(catalog, &entries, &single) == 1)
    {
        load_game_cores_for(catalog, single.c_str(), &load->cores);
        load_with(app, std::string(content_path) + "#" + single);
        return;
    }
    load_game_archive_cores(catalog, content_path, &load->cores);
    if (load->cores.empty())
    {
        open_inside(app, content_path, archive_file);
        return;
    }
    load_with(app, content_path);
}

void app_load_core_state(const App* app, LoadCoreWindowState* state)
{
    state->strings = &app->strings;
    state->catalog = &app->game.catalog;
    state->cores = &app->load.cores;
    state->selected = app->load.selected;
    size_t name = app->load.content.find_last_of("/\\#");
    state->file = name == std::string::npos ? app->load.content : app->load.content.substr(name + 1);
}

void app_load_core_apply(App* app, const LoadCoreWindowAction* action)
{
    AppLoad* load = &app->load;
    if (action->selected >= 0 && static_cast<size_t>(action->selected) < load->cores.size())
    {
        load->selected = action->selected;
    }
    char core[LIBRETRO_PATH_MAX] = {};
    if (action->load && static_cast<size_t>(load->selected) < load->cores.size() &&
        core_catalog_path(&app->game.catalog, &app->game.catalog.entries[load->cores[static_cast<size_t>(load->selected)]], core,
                          sizeof(core)))
    {
        request_start(app, core, load->content.c_str());
    }
    if (action->load || action->cancel)
    {
        load->core_open = false;
    }
}
