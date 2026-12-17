// A phone's paired link is invisible in piccolo (Andrés, 2026-12-17: a light
// keepalive that shows "connected" on the phone and nothing more): over
// loopback, a NetAccess holds two phones' links and one phone's real session
// (GAMEPAD's connection); SETTINGS > NETWORK > DEVICES (net_window_state)
// lists only the session under CONNECTED NOW and marks only that phone
// connected, and nothing can be sent to a link (the game state, the stream's
// setup, FILE TRANSFER: net_access_send, net_access_peer_caps).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "host_fs.h"
#include "net_access.h"
#include "net_client.h"
#include "net_paired_links.h"
#include "net_trust.h"
#include "net_window.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static NetDeviceInfo make_info(const char* name, NetAppKind kind, NetCaps offers, NetCaps uses)
{
    NetDeviceInfo info;
    net_device_info_set_name(&info, name);
    info.kind = kind;
    info.offers = offers;
    info.uses = uses;
    return info;
}

constexpr uint32_t PHONES = 2;

struct Loop
{
    NetAccess host;
    NetKeypair host_key;
    NetKeypair phone_keys[PHONES];
    NetClient links[PHONES];
    NetClient session;   // phone 0's GAMEPAD
    bool links_ready[PHONES] = {};
    bool session_ready = false;
    uint32_t authorized_events = 0;
};

static void pump_for(Loop* loop, int milliseconds)
{
    double end = net_seconds() + milliseconds / 1000.0;
    while (net_seconds() < end)
    {
        NetAccessEvent event;
        while (net_access_poll(&loop->host, &event))
        {
            loop->authorized_events += event.type == NetAccessEventType::authorized ? 1u : 0u;
        }
        for (uint32_t i = 0; i < PHONES; i++)
        {
            NetClientEvent client_event;
            while (net_client_poll(&loop->links[i], &client_event))
            {
                loop->links_ready[i] = loop->links_ready[i] || client_event.type == NetClientEventType::ready;
            }
        }
        NetClientEvent client_event;
        while (net_client_poll(&loop->session, &client_event))
        {
            loop->session_ready = loop->session_ready || client_event.type == NetClientEventType::ready;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

int main(int argc, char** argv)
{
    if (argc < 2 || !net_init())
    {
        std::printf("FAIL no scratch folder given, or net_init\n");
        return 1;
    }
    std::string folder = argv[1];
    host_fs_make_directories(folder.c_str());
    std::string host_trust = folder + "/host_devices.cfg";
    std::remove(host_trust.c_str());
    Loop* loop = new Loop();
    net_keypair_generate(&loop->host_key);
    NetDeviceInfo host_info = make_info("Living room", NetAppKind::piccolo, NET_CAPS_ALL, NET_CAP_SHARE | NET_CAP_SETTINGS);
    NetDeviceInfo phone_info = make_info("Phone", NetAppKind::piccoletto, 0, NET_CAP_GAMEPAD | NET_CAP_STREAM);
    NetTrust host_list;
    std::string phone_trust[PHONES];
    for (uint32_t i = 0; i < PHONES; i++)
    {
        net_keypair_generate(&loop->phone_keys[i]);
        uint32_t device = net_trust_add(&host_list, loop->phone_keys[i].public_key, i == 0 ? "Phone A" : "Phone B");
        host_list.devices[device].grants = NET_CAP_GAMEPAD | NET_CAP_STREAM;
        phone_trust[i] = folder + "/phone_" + std::to_string(i) + ".cfg";
        std::remove(phone_trust[i].c_str());
        NetTrust phone_list;
        net_trust_add(&phone_list, loop->host_key.public_key, "Living room");
        net_trust_save(&phone_list, phone_trust[i].c_str());
        check(net_client_create(&loop->links[i], &loop->phone_keys[i], &phone_info, phone_trust[i].c_str()),
              "a phone's link client");
        net_client_set_timeout(&loop->links[i], NET_PAIRED_LINK_PING_MS, NET_PAIRED_LINK_TIMEOUT_MS);
        net_client_set_link(&loop->links[i], true);   // as NetPairedLinks makes them
    }
    net_trust_save(&host_list, host_trust.c_str());
    check(net_client_create(&loop->session, &loop->phone_keys[0], &phone_info, phone_trust[0].c_str()),
          "phone A's GAMEPAD client");
    check(net_access_create(&loop->host, 0, &host_info, &loop->host_key, host_trust.c_str()), "the host");
    NetAddress address;
    net_address_from_text("127.0.0.1", net_host_port(&loop->host.session.host), &address);

    for (uint32_t i = 0; i < PHONES; i++)
    {
        net_client_connect(&loop->links[i], address, false);
    }
    net_client_connect(&loop->session, address, false);
    pump_for(loop, 800);
    check(loop->links_ready[0] && loop->links_ready[1] && loop->session_ready, "two links and a session are up");
    check(loop->authorized_events == 1, "piccolo heard of one connection (the session), not of the links");

    std::vector<NetSpeedSummary> speed;
    NetWindowState* state = new NetWindowState();
    net_window_state(state, nullptr, nullptr, &loop->host, nullptr, 0, 0, "LIVING ROOM", &speed, false, NET_CAPS_ALL,
                     NET_CAP_SHARE | NET_CAP_SETTINGS);
    uint32_t rows = 0;
    bool row_is_a = false;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (state->peers[peer].connected)
        {
            rows++;
            row_is_a = std::memcmp(state->peers[peer].key, loop->phone_keys[0].public_key, NET_KEY_SIZE) == 0;
        }
    }
    check(rows == 1 && row_is_a, "DEVICES: CONNECTED NOW lists phone A's session only, no link");
    bool a_connected = false;
    bool b_connected = true;
    for (size_t i = 0; i < state->devices.size(); i++)
    {
        if (std::memcmp(state->devices[i].record.key, loop->phone_keys[0].public_key, NET_KEY_SIZE) == 0)
        {
            a_connected = state->devices[i].connected;
        }
        else if (std::memcmp(state->devices[i].record.key, loop->phone_keys[1].public_key, NET_KEY_SIZE) == 0)
        {
            b_connected = state->devices[i].connected;
        }
    }
    check(state->devices.size() == 2 && a_connected && !b_connected,
          "DEVICES: phone A (a session) is connected, phone B (a link only) isn't");

    // Nothing reaches a link: the game state, the stream's setup, FILE TRANSFER, the players.
    uint32_t link_peers = 0;
    bool silent = true;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (loop->host.peers[peer].state != NetAccessPeerState::link)
        {
            continue;
        }
        link_peers++;
        uint8_t game_state[2] = {NET_MESSAGE_FIRST_APP, 0};
        uint8_t stream_setup[2] = {NET_MESSAGE_FIRST_STREAM, 0};
        uint8_t share[2] = {NET_MESSAGE_FIRST_SHARE, 0};
        NetLinkStats stats;
        silent = silent && !net_access_send(&loop->host, peer, NetChannel::control, game_state, sizeof(game_state)) &&
                 !net_access_send(&loop->host, peer, NetChannel::control, stream_setup, sizeof(stream_setup)) &&
                 !net_access_send(&loop->host, peer, NetChannel::files, share, sizeof(share)) &&
                 !net_access_send(&loop->host, peer, NetChannel::stream, share, sizeof(share)) &&
                 net_access_peer_caps(&loop->host, peer) == 0 && !net_access_peer_stats(&loop->host, peer, &stats);
    }
    check(link_peers == 2 && silent, "a link gets no game state, stream setup or file, and counts as no player");
    check(net_access_session_count(&loop->host) == 1 && net_access_link_count(&loop->host) == 2,
          "one session place taken, two links beside");

    delete state;
    for (uint32_t i = 0; i < PHONES; i++)
    {
        net_client_close(&loop->links[i]);
    }
    net_client_close(&loop->session);
    pump_for(loop, 200);
    for (uint32_t i = 0; i < PHONES; i++)
    {
        net_client_destroy(&loop->links[i]);
    }
    net_client_destroy(&loop->session);
    net_access_destroy(&loop->host);
    delete loop;
    net_shutdown();
    if (g_failures == 0)
    {
        std::printf("net window links: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
