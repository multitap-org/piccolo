// Checks device_game_link.h over loopback: a game and its save from another
// piccolo (a net_service host) through the real connection, started again with
// nothing copied, CANCEL in the middle of a big file, the connection gone, and
// a device that gives no FILE TRANSFER.
//
// Usage: piccolo_device_game_link_test <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "device_address.h"
#include "device_game_link.h"
#include "host_fs.h"
#include "net_service.h"
#include "test_check.h"

static std::string g_code;   // the code the host shows: the client's user types it

static void host_round(NetService* service)
{
    net_service_lock(service);
    NetAccessEvent event;
    while (net_service_next(service, &event))
    {
        if (event.type == NetAccessEventType::pairing_requested)
        {
            g_code = event.code;
            net_access_set_pairing_grants(&service->access, event.peer, NET_CAP_GAMEPAD | NET_CAP_SHARE);
        }
    }
    net_service_unlock(service);
}

static DeviceGameStatus wait_end(DeviceGame* game, NetService* service)
{
    DeviceGameStatus status;
    for (int i = 0; i < 15000; i++)
    {
        host_round(service);
        device_game_status(game, &status);
        if (status.step == DeviceGameStep::ready || status.step == DeviceGameStep::failed)
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return status;
}

static bool pair(NetShareLink* link, NetService* service, NetAddress address)
{
    NetShareLinkStatus status;
    net_share_link_connect(link, address, true);
    for (int i = 0; i < 2000 && status.state != NetShareLinkState::ready; i++)
    {
        host_round(service);
        net_share_link_status(link, &status);
        if (status.code_needed && !g_code.empty())
        {
            net_share_link_enter_code(link, g_code.c_str());
            g_code.clear();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return status.state == NetShareLinkState::ready && (status.caps & NET_CAP_SHARE) != 0;
}

static void share_folders(NetService* service, const NetShareFolderPaths* paths)
{
    net_service_lock(service);
    net_service_set_share_folders(service, paths);
    net_service_unlock(service);
    bool shared = false;
    for (int i = 0; i < 1000 && !shared; i++)   // looked at on their own thread
    {
        net_service_lock(service);
        shared = service->share.folders.roots.size() == 2;
        net_service_unlock(service);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(shared, "the shared folders are there");
}

int main(int argc, char** argv)
{
    if (argc < 2 || !net_init())
    {
        std::printf("FAIL usage: piccolo_device_game_link_test <scratch folder>\n");
        return 1;
    }
    std::string base = std::string(argv[1]) + "/run-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::string host_games = base + "/host/ROMS";
    std::string host_saves = base + "/host/saves";
    host_fs_make_directories((host_games + "/gba").c_str());
    host_fs_make_directories((host_saves + "/mGBA").c_str());
    host_fs_write_file((host_games + "/gba/Game.gba").c_str(), "GAME BYTES", 10);
    host_fs_write_file((host_saves + "/mGBA/Game.srm").c_str(), "SAVE", 4);
    std::string big(64 * 1024 * 1024, 'b');
    host_fs_write_file((host_games + "/gba/Big.gba").c_str(), big.data(), big.size());

    NetKeypair host_key;
    NetKeypair client_key;
    check(net_identity_load_or_create((base + "/host_id.cfg").c_str(), &host_key) &&
              net_identity_load_or_create((base + "/client_id.cfg").c_str(), &client_key),
          "identities");
    NetDeviceInfo info;
    net_device_info_set_name(&info, "HOST");
    info.kind = NetAppKind::piccolo;
    info.offers = NET_CAPS_ALL;
    info.uses = NET_CAPS_ALL;
    NetService* service = new NetService();
    check(net_service_start(service, 0, &info, &host_key, (base + "/host_devices.cfg").c_str()), "host started");
    NetShareFolderPaths paths;
    paths.games.push_back(host_games);
    paths.saves = host_saves;
    share_folders(service, &paths);
    net_service_lock(service);
    uint16_t port = net_host_port(&service->access.session.host);
    net_service_unlock(service);

    NetShareLink* link = new NetShareLink();
    net_device_info_set_name(&info, "CLIENT");
    check(net_share_link_start(link, &client_key, &info, (base + "/client_hosts.cfg").c_str()), "link started");
    NetAddress address;
    net_address_from_text("127.0.0.1", port, &address);
    check(pair(link, service, address), "paired, with FILE TRANSFER");

    DeviceGameLink* device = new DeviceGameLink();
    device->link = link;
    net_share_link_status(link, &device->status);
    std::memcpy(device->key, device->status.paired_devices[0].key, NET_KEY_SIZE);
    DeviceGameSource source = device_game_link_source(device);
    DeviceGameRequest request;
    request.address = device_address_make(device->key, "ROMS/gba/Game.gba");
    request.device_name = "HOST";
    request.core = "mGBA";
    request.cache = base + "/client/cache";
    request.cache_max = 1024ull * 1024 * 1024;
    request.saves = base + "/client/saves";
    request.saves_folder = "mGBA";
    request.saves_record = base + "/client/device_saves.cfg";

    DeviceGame* game = new DeviceGame();
    device_game_start(game, &source, &request);
    DeviceGameStatus status = wait_end(game, service);
    uint64_t size = 0;
    uint64_t mtime = 0;
    check(status.step == DeviceGameStep::ready && host_fs_file_info(status.content_path.c_str(), &size, &mtime) &&
              size == 10 && status.save_copied &&
              host_fs_exists((request.saves + "/mGBA/Game.srm").c_str()),
          "the game and its save came through the connection");
    device_game_start(game, &source, &request);
    status = wait_end(game, service);
    check(status.step == DeviceGameStep::ready && !status.offline && !status.save_copied, "again: looked at, nothing copied");

    // CANCEL once the big one is on its way; then all of it.
    request.address = device_address_make(device->key, "ROMS/gba/Big.gba");
    device_game_start(game, &source, &request);
    for (int i = 0; i < 10000 && status.copied == 0; i++)
    {
        host_round(service);
        device_game_status(game, &status);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    device_game_cancel(game);
    status = wait_end(game, service);
    check(status.step == DeviceGameStep::failed && status.failure == DeviceGameFailure::cancelled, "cancelled on the way");
    device_game_start(game, &source, &request);
    status = wait_end(game, service);
    check(status.step == DeviceGameStep::ready && host_fs_file_info(status.content_path.c_str(), &size, &mtime) &&
              size == big.size(),
          "and copied whole the next time, on the same connection");

    // The host takes FILE TRANSFER away.
    net_service_lock(service);
    net_access_set_grants(&service->access, 0, NET_CAP_GAMEPAD);
    net_service_unlock(service);
    NetShareLinkStatus link_status;
    for (int i = 0; i < 1000 && (link_status.caps & NET_CAP_SHARE) == (i == 0 ? 0u : NET_CAP_SHARE); i++)
    {
        host_round(service);
        net_share_link_status(link, &link_status);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    request.address = device_address_make(device->key, "ROMS/gba/Other.gba");
    device_game_start(game, &source, &request);
    status = wait_end(game, service);
    check(status.step == DeviceGameStep::failed && status.failure == DeviceGameFailure::not_allowed,
          "without FILE TRANSFER it says so");

    // And goes away: no beacon, and nobody answers on the network.
    net_service_stop(service);
    net_share_link_disconnect(link);
    request.address = device_address_make(device->key, "ROMS/gba/Game.gba");
    device_game_start(game, &source, &request);
    status = wait_end(game, service);
    check(status.step == DeviceGameStep::ready && status.offline, "the device gone: the copy here starts");

    device_game_stop(game);
    net_share_link_stop(link);
    delete game;
    delete device;
    delete link;
    delete service;
    return test_result("device game link");
}
