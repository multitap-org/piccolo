#include "netplay_link.h"

#include <vector>

#include "host_fs.h"
#include "host_log.h"
#include "miniz.h"
#include "settings_file.h"

// The core downloader's list of what it installed, beside the cores
// (frontend-libretro's core_updater.cpp keeps it under this name).
constexpr const char* INSTALLED_FILE = "installed.cfg";

bool netplay_link_core(const LibretroHost* host, const char* build, NetGuestCore* core)
{
    const char* name = host->system_info.library_name != nullptr ? host->system_info.library_name : "";
    const char* version = host->system_info.library_version != nullptr ? host->system_info.library_version : "";
    return net_guest_core_set(core, name, version, build);
}

bool netplay_link_game(const LibretroHost* host, NetGuestGame* game)
{
    if (host->content_data != nullptr)
    {
        size_t size = host->content_size < NETPLAY_GAME_CRC_BYTES ? host->content_size : NETPLAY_GAME_CRC_BYTES;
        uint32_t crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, host->content_data, size));
        net_guest_game_set(game, crc, host->content_size, host->game_name);
        return true;
    }
    if (host->content_path[0] == '\0')
    {
        net_guest_game_set(game, 0, 0, host->game_name);   // a core that runs without one
        return true;
    }
    return netplay_link_file_game(host->content_path, host->game_name, game);
}

bool netplay_link_file_game(const char* path, const char* name, NetGuestGame* game)
{
    uint64_t size = 0;
    uint64_t mtime = 0;
    HostFsFile* file = host_fs_file_info(path, &size, &mtime) ? host_fs_open_read(path, 0) : nullptr;
    if (file == nullptr)
    {
        host_log(LogLevel::error, "Netplay: %s can't be read to tell which game it is", path);
        return false;
    }
    std::vector<uint8_t> chunk(256 * 1024);
    mz_ulong crc = MZ_CRC32_INIT;
    size_t done = 0;
    size_t read = 0;
    while (done < NETPLAY_GAME_CRC_BYTES && host_fs_file_read(file, chunk.data(), chunk.size(), &read) && read > 0)
    {
        crc = mz_crc32(crc, chunk.data(), read);
        done += read;
    }
    host_fs_file_close(file);
    uint64_t wanted = size < NETPLAY_GAME_CRC_BYTES ? size : NETPLAY_GAME_CRC_BYTES;
    if (done < wanted)
    {
        // (A drive that went away halfway: its CRC would name another game.)
        host_log(LogLevel::error, "Netplay: %s can't be read to tell which game it is", path);
        return false;
    }
    net_guest_game_set(game, static_cast<uint32_t>(crc), size, name);
    return true;
}

std::string netplay_link_installed_build(const char* cores_directory, const char* file_name)
{
    SettingsFile installed;
    std::string path = std::string(cores_directory) + "/" + INSTALLED_FILE;
    if (!settings_file_load(&installed, path.c_str()))
    {
        return std::string();
    }
    const char* build = settings_file_get(&installed, file_name, "build");
    return build != nullptr ? std::string(build) : std::string();
}

// --- The sink (the network thread, the service's lock held) -------------------

static void deliver(void* user, uint16_t from, const uint8_t* data, size_t size)
{
    libretro_netpacket_net_receive(static_cast<LibretroLinkSession*>(user), from, data, size);
}

static void peer(void* user, uint16_t seat, bool on)
{
    libretro_netpacket_net_peer(static_cast<LibretroLinkSession*>(user), seat, on);
}

// --- host-libretro's send (the game's thread, the session's lock held) ---------

static void send(void* user, uint16_t to, int flags, const void* buf, size_t len)
{
    // Everything on the link channel is reliable for now (net_guest.h), so
    // the core's flags change nothing; RETRO_NETPACKET_BROADCAST is the
    // pipe's NET_GUEST_NETPLAY_BROADCAST (both 0xffff).
    static_cast<void>(flags);
    net_link_pipe_send(static_cast<NetLinkPipe*>(user), to, static_cast<const uint8_t*>(buf), len);
}

bool netplay_link_on(LibretroLinkSession* session, NetLinkPipe* pipe, LibretroNetpacketRole role, uint16_t self)
{
    // The net first, then the sink: a peer the sink announces finds the net set.
    if (!libretro_netpacket_net_set(session, role, self, NET_GUEST_NETPLAY_MAX_PACKET, send, pipe))
    {
        return false;
    }
    NetLinkSink sink;
    sink.deliver = deliver;
    sink.peer = peer;
    sink.user = session;
    net_link_pipe_set_sink(pipe, &sink);
    return true;
}

void netplay_link_off(LibretroLinkSession* session, NetLinkPipe* pipe)
{
    NetLinkSink none;
    net_link_pipe_set_sink(pipe, &none);   // waits for a call in flight
    libretro_netpacket_net_clear(session);   // no send once it returns
}
