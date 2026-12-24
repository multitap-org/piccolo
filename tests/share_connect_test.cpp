// Checks FILE MANAGER's connection to another piccolo (share_connect.h) with
// no window and no network: the calls to the connection are the fakes below,
// which count what was asked. A pick connects, pairs or waits; CHECK AGAIN
// stays or leaves by the grant it read; a pick whose device left is dropped.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>

#include "net_trust.h"
#include "share_connect.h"
#include "test_check.h"

struct Asked
{
    uint32_t connects = 0;          // to a piccolo on this network
    uint32_t paired_connects = 0;   // to a paired one
    uint32_t paired_row = 0;
    uint32_t disconnects = 0;
};
static Asked g_asked;
static bool g_started = true;

bool net_share_link_started(const NetShareLink*) { return g_started; }
void net_share_link_set_beacon(NetShareLink*, const char*) {}
void net_share_link_disconnect(NetShareLink*) { g_asked.disconnects++; }
bool net_share_link_connect(NetShareLink*, NetAddress, bool)
{
    g_asked.connects++;
    return true;
}
bool net_share_link_connect_paired(NetShareLink*, uint32_t device)
{
    g_asked.paired_connects++;
    g_asked.paired_row = device;
    return true;
}
uint32_t net_share_link_op(NetShareLink*, NetShareOpKind, const char*, const char*) { return 0; }
uint32_t net_share_link_copy(NetShareLink*, bool, const char*, const char*, uint64_t, uint64_t, uint8_t) { return 0; }

static void add_paired(NetShareLinkStatus* status, const char* name, uint8_t key_byte, NetCaps granted)
{
    NetTrustedDevice device;
    std::memset(device.key, key_byte, sizeof(device.key));
    device.name = name;
    device.granted = granted;
    status->paired.push_back(name);
    status->paired_devices.push_back(device);
}

static void check_picks()
{
    NetShareLinkStatus status;
    NetShareLinkFound found;
    found.name = "KITCHEN";
    found.address.port = 55435;
    status.found.push_back(found);
    add_paired(&status, "OFFICE", 1, NET_CAP_SHARE);
    add_paired(&status, "TUBE", 2, NET_CAP_GAMEPAD);   // known not to give FILE TRANSFER

    ShareConnect connect;
    g_asked = Asked{};
    DevicePick pick = device_pick_found(&status, 0);
    check(share_connect_pick(&connect, &pick, nullptr, &status, "") == ShareConnectNeeds::pair, "not paired: PAIR first");
    check(g_asked.connects == 0, "... and no connection");
    status.found[0].paired = true;
    check(share_connect_pick(&connect, &pick, nullptr, &status, "") == ShareConnectNeeds::nothing && g_asked.connects == 1,
          "a paired one on this network connects at once");
    pick = device_pick_paired(&status, 0);
    share_connect_pick(&connect, &pick, nullptr, &status, "");
    check(g_asked.paired_connects == 1 && g_asked.paired_row == 0, "a paired one across the internet connects by its row");
    pick = device_pick_paired(&status, 1);
    share_connect_pick(&connect, &pick, nullptr, &status, "");
    share_connect_start(&connect, nullptr, &status, "");
    check(g_asked.paired_connects == 1, "one that denies FILE TRANSFER waits, CONNECT too");
    pick = device_pick_code();
    check(share_connect_pick(&connect, &pick, nullptr, &status, "") == ShareConnectNeeds::pair_internet, "ENTER A CODE");

    // Connected already: that connection ends first. THIS PICCOLO ends it too.
    check(g_asked.disconnects == 0, "nothing to disconnect so far");
    status.state = NetShareLinkState::ready;
    pick = device_pick_paired(&status, 0);
    share_connect_pick(&connect, &pick, nullptr, &status, "");
    check(g_asked.disconnects == 1 && g_asked.paired_connects == 2, "another piccolo: the old connection ends");
    share_connect_here(&connect, nullptr, &status);
    check(g_asked.disconnects == 2 && connect.pick.kind == DevicePickKind::none, "THIS PICCOLO: nothing picked, disconnected");

    // Networking off: the pick is kept, nothing is asked.
    g_started = false;
    g_asked = Asked{};
    share_connect_pick(&connect, &pick, nullptr, &status, "");
    check(connect.pick.kind == DevicePickKind::paired && g_asked.paired_connects == 0, "no link: picked, not connected");
    g_started = true;
}

static void check_again()
{
    NetShareLinkStatus status;
    add_paired(&status, "TUBE", 2, NET_CAP_GAMEPAD);
    ShareConnect connect;
    connect.pick = device_pick_paired(&status, 0);
    g_asked = Asked{};
    share_connect_check(&connect, nullptr, &status, "");
    check(connect.checking && g_asked.paired_connects == 1, "CHECK AGAIN connects to one that denied it");
    status.state = NetShareLinkState::connecting;
    share_connect_update(&connect, nullptr, &status);
    check(connect.checking, "still connecting: it waits");
    status.state = NetShareLinkState::ready;
    status.caps = NET_CAP_GAMEPAD;
    share_connect_update(&connect, nullptr, &status);
    check(!connect.checking && g_asked.disconnects == 1, "still denied: disconnected at once");

    share_connect_check(&connect, nullptr, &status, "");
    status.caps = NET_CAP_SHARE;
    share_connect_update(&connect, nullptr, &status);
    check(!connect.checking && g_asked.disconnects == 1, "granted: it stays connected");

    status.paired.clear();
    status.paired_devices.clear();
    share_connect_update(&connect, nullptr, &status);
    check(connect.pick.kind == DevicePickKind::none, "a device that left is no longer picked");
}

int main()
{
    check_picks();
    check_again();
    return test_result("share connect: all checks passed");
}
