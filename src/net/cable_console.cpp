// The other player's console of a LINK CABLE netplay (cable_console.h).

#include "cable_console.h"

#include "host_fs.h"
#include "host_log.h"

// How deep a core's own folders are followed when they are emptied.
constexpr uint32_t CLEAN_DEPTH = 8;

static void clean_folder(const std::string& folder, uint32_t depth)
{
    std::vector<HostFsEntry> entries;
    if (!host_fs_list_entries(folder.c_str(), &entries))
    {
        return;
    }
    for (size_t i = 0; i < entries.size(); i++)
    {
        const HostFsEntry* entry = &entries[i];
        std::string path = folder + "/" + entry->name;
        if (entry->is_directory && !entry->is_symlink)
        {
            if (depth < CLEAN_DEPTH)
            {
                clean_folder(path, depth + 1);
            }
            continue;
        }
        host_fs_remove_file(path.c_str());
    }
}

void cable_console_clean(const char* folder)
{
    if (folder[0] != '\0' && host_fs_is_directory(folder) && !host_fs_is_symlink(folder))
    {
        clean_folder(folder, 0);
    }
}

// Its core as the other player's: that player's options are there before the
// game loads, since cores read some of them only then.
static bool load(CableConsole* console)
{
    const LibretroHost* own = console->own;
    std::vector<LibretroOptionValue> options;
    for (size_t i = 0; i < console->setup.options.size(); i++)
    {
        LibretroOptionValue option;
        option.key = console->setup.options[i].key.c_str();
        option.value = console->setup.options[i].value.c_str();
        options.push_back(option);
    }
    LibretroHostConfig config;
    config.core_options_version = own->core_options_version;
    config.language = own->language;
    config.system_directory = own->system_directory;
    config.save_directory = console->folder.c_str();
    config.files_core_name = "other";
    config.username = "PLAYER";
    config.target_sample_rate = own->target_sample_rate;   // (nobody hears it: only not to make more than ours does)
    config.saved_options = options.data();
    config.saved_option_count = static_cast<uint32_t>(options.size());
    LibretroHost* host = console->host;
    if (!libretro_host_load_core(host, console->core_copy.c_str(), &config))
    {
        return false;
    }
    const char* game = console->game_path.empty() ? nullptr : console->game_path.c_str();
    if (!libretro_host_load_game(host, game))
    {
        libretro_host_unload_core(host);
        return false;
    }
    host->saves_off = true;
    for (uint32_t port = 0; port < console->setup.port_count && port < LIBRETRO_MAX_PORTS; port++)
    {
        if (host->port_devices[port] != console->setup.port_devices[port])
        {
            libretro_host_set_port_device(host, port, console->setup.port_devices[port]);
        }
    }
    return true;
}

// Its whole life, on its thread, taking turns with our game's.
static void console_run(void* user)
{
    CableConsole* console = static_cast<CableConsole*>(user);
    if (load(console))
    {
        console->loaded = true;
        libretro_link_session_join(console->session, console->link_console);
        libretro_link_pair_follow(console->host);
        libretro_host_unload_game(console->host);
        libretro_link_session_leave(console->session, console->link_console);
        libretro_host_unload_core(console->host);
        return;
    }
    host_log(LogLevel::error, "Link cable: the other player's console didn't load %s", console->game_path.c_str());
    libretro_link_session_leave(console->session, console->link_console);
}

// What a start that went wrong leaves.
static bool start_failed(CableConsole* console, const char* why)
{
    host_log(LogLevel::error, "Link cable: the other player's console can't start: %s", why);
    cable_console_stop(console);
    return false;
}

bool cable_console_start(CableConsole* console, LibretroLinkSession* session, LibretroHost* own, uint32_t own_player)
{
    cable_console_stop(console);
    console->session = session;
    console->own = own;
    console->loaded = false;
    console->link_console = libretro_link_session_new_follower(session);
    if (console->link_console == 0)
    {
        return start_failed(console, "another console is on the cable");
    }
    cable_console_clean(console->folder.c_str());
    console->copies_made++;
    console->core_copy = console->folder + "/" + std::to_string(console->copies_made) + "-" + host_fs_file_name(own->core_path);
    if (!host_fs_make_directories(console->folder.c_str()) || !host_fs_copy(own->core_path, console->core_copy.c_str()))
    {
        return start_failed(console, "the core's copy can't be made");
    }
    console->host = new LibretroHost();
    console->host->link = session;
    console->host->link_console = console->link_console;
    console->host->calendar_ahead = own->calendar_ahead;
    if (!libretro_link_session_start_console(session, console->link_console, LibretroLinkRun::turns, console_run, console))
    {
        return start_failed(console, "it has no thread");
    }
    console->running = true;
    console->pair = LibretroLinkPair{};
    console->pair.session = session;
    console->pair.consoles[own_player] = own;
    console->pair.consoles[1 - own_player] = console->host;
    console->pair.shown = own_player;
    // Unseen: these frames only bring the two to the same edge.
    libretro_host_set_hidden(own, true);
    // Started over too, so player 1's console is the cable's first on both
    // devices: a state of the two is only for a pair in that order.
    bool settled = libretro_link_pair_settle(&console->pair) && console->loaded && libretro_link_pair_start(&console->pair);
    libretro_host_set_hidden(own, false);
    return settled || start_failed(console, "its game didn't start");
}

void cable_console_stop(CableConsole* console)
{
    if (console->link_console != 0)
    {
        libretro_link_session_finish_console(console->session, console->link_console);   // waits for its run to end
        console->link_console = 0;
    }
    delete console->host;
    console->host = nullptr;
    console->pair = LibretroLinkPair{};
    console->running = false;
    if (!console->core_copy.empty())
    {
        cable_console_clean(console->folder.c_str());
        console->core_copy.clear();
    }
}
