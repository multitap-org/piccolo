// Checks the pick in FILE TRANSFER's and PAIR's device lists (device_pick.h)
// with no window and no network: the pick stays on its device while the found
// list moves, is dropped when its device leaves, a paired device is held by
// its key, which paired devices are known not to give us FILE TRANSFER, and
// what CHECK AGAIN decides from the connection's status.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "device_pick.h"
#include "net_trust.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

// A device on this network at 192.168.1.<last>; `key_byte` fills its key id
// (0: an older device that sends none).
static NetShareLinkFound found_device(const char* name, uint8_t last, uint8_t key_byte)
{
    NetShareLinkFound found;
    found.name = name;
    found.address.ip[10] = 0xff;
    found.address.ip[11] = 0xff;
    found.address.ip[12] = 192;
    found.address.ip[13] = 168;
    found.address.ip[14] = 1;
    found.address.ip[15] = last;
    found.address.port = 55435;
    if (key_byte != 0)
    {
        std::memset(found.key_id, key_byte, sizeof(found.key_id));
        found.key_id_known = true;
    }
    return found;
}

static void add_paired(NetShareLinkStatus* status, const char* name, uint8_t key_byte, NetCaps granted)
{
    NetTrustedDevice device;
    std::memset(device.key, key_byte, sizeof(device.key));
    device.name = name;
    device.granted = granted;
    status->paired.push_back(name);
    status->paired_devices.push_back(device);
}

static void check_found_list_moves()
{
    // Two devices called PICCOLO: a name can't tell them apart, an address can.
    NetShareLinkStatus status;
    status.found.push_back(found_device("PICCOLO", 20, 0));
    status.found.push_back(found_device("PICCOLO", 21, 0));
    DevicePick pick = device_pick_found(&status, 1);
    check(pick.kind == DevicePickKind::found, "row 1 picks a device");
    check(device_pick_found_row(&status, &pick) == 1, "the pick is on its row");

    // A newer device comes first (newest first): the pick moves with its device.
    status.found.insert(status.found.begin(), found_device("KITCHEN", 30, 0));
    check(device_pick_found_row(&status, &pick) == 2, "a device added above: the pick follows it");
    device_pick_follow(&pick, &status);
    check(pick.kind == DevicePickKind::found, "still there: still picked");

    // The first PICCOLO leaves: the pick stays on the second one.
    status.found.erase(status.found.begin() + 1);
    check(device_pick_found_row(&status, &pick) == 1, "a device above left: the pick follows its own");

    // Its own device leaves: no row, and following drops it (it doesn't move
    // to the device that took its row).
    status.found.erase(status.found.begin() + 1);
    check(device_pick_found_row(&status, &pick) == -1, "its device left: no row");
    device_pick_follow(&pick, &status);
    check(pick.kind == DevicePickKind::none, "its device left: nothing picked");

    check(device_pick_found(&status, 5).kind == DevicePickKind::none, "a row past the end picks nothing");
    check(device_pick_found(&status, -1).kind == DevicePickKind::none, "row -1 picks nothing");
}

static void check_paired_and_code()
{
    NetShareLinkStatus status;
    add_paired(&status, "LIVING ROOM", 0x11, NET_CAP_SHARE);
    add_paired(&status, "OFFICE", 0x22, NET_CAP_SHARE);
    DevicePick pick = device_pick_paired(&status, 1);
    check(device_pick_paired_row(&status, &pick) == 1, "a paired device is on its row");
    check(device_pick_found_row(&status, &pick) == -1, "a paired pick has no found row");

    // LIVING ROOM forgotten: OFFICE moves up a row, the pick with it.
    status.paired.erase(status.paired.begin());
    status.paired_devices.erase(status.paired_devices.begin());
    check(device_pick_paired_row(&status, &pick) == 0, "a paired device forgotten above: the pick follows");
    status.paired.clear();
    status.paired_devices.clear();
    device_pick_follow(&pick, &status);
    check(pick.kind == DevicePickKind::none, "its paired device forgotten: nothing picked");

    // ENTER A CODE is no device: it stays picked whatever the lists do.
    DevicePick code = device_pick_code();
    device_pick_follow(&code, &status);
    check(code.kind == DevicePickKind::code, "ENTER A CODE stays picked");
    check(device_pick_found_row(&status, &code) == -1 && device_pick_paired_row(&status, &code) == -1,
          "ENTER A CODE has no device row");
}

static void check_denies_share()
{
    NetShareLinkStatus status;
    add_paired(&status, "GIVES", 0x11, NET_CAP_SHARE | NET_CAP_GAMEPAD);
    add_paired(&status, "REFUSES", 0x22, NET_CAP_GAMEPAD);
    add_paired(&status, "UNKNOWN", 0x33, 0);
    status.found.push_back(found_device("REFUSES", 40, 0x22));
    status.found.push_back(found_device("GIVES", 41, 0x11));
    status.found.push_back(found_device("NEW", 42, 0x44));
    status.found.push_back(found_device("OLD", 43, 0));

    DevicePick gives = device_pick_paired(&status, 0);
    DevicePick refuses = device_pick_paired(&status, 1);
    DevicePick unknown = device_pick_paired(&status, 2);
    check(!device_pick_denies_share(&status, &gives), "paired, FILE TRANSFER granted: CONNECT");
    check(device_pick_denies_share(&status, &refuses), "paired, granted without FILE TRANSFER: grey");
    check(!device_pick_denies_share(&status, &unknown), "paired, granted 0 (not said yet): CONNECT");

    // On this network, matched to its record by the start of its key.
    DevicePick lan_refuses = device_pick_found(&status, 0);
    DevicePick lan_gives = device_pick_found(&status, 1);
    DevicePick lan_new = device_pick_found(&status, 2);
    DevicePick lan_old = device_pick_found(&status, 3);
    check(device_pick_denies_share(&status, &lan_refuses), "on this network, refuses: grey");
    check(!device_pick_denies_share(&status, &lan_gives), "on this network, gives: CONNECT");
    check(!device_pick_denies_share(&status, &lan_new), "on this network, not paired: not denied (PAIR)");
    check(!device_pick_denies_share(&status, &lan_old), "on this network, no key id: not denied");

    DevicePick none;
    DevicePick code = device_pick_code();
    check(!device_pick_denies_share(&status, &none), "nothing picked: not denied");
    check(!device_pick_denies_share(&status, &code), "ENTER A CODE: not denied");
}

static void check_again()
{
    NetShareLinkStatus status;
    status.state = NetShareLinkState::connecting;
    check(device_pick_check_step(&status) == DevicePickCheck::waiting, "CHECK AGAIN: connecting, wait");
    status.state = NetShareLinkState::ready;
    status.caps = NET_CAP_GAMEPAD;
    check(device_pick_check_step(&status) == DevicePickCheck::still_denied,
          "CHECK AGAIN: connected, still no FILE TRANSFER: disconnect");
    status.caps = NET_CAP_GAMEPAD | NET_CAP_SHARE;
    check(device_pick_check_step(&status) == DevicePickCheck::granted, "CHECK AGAIN: FILE TRANSFER now: stay");
    status.state = NetShareLinkState::idle;
    status.refusal = NetClientRefusal::host_offline;
    check(device_pick_check_step(&status) == DevicePickCheck::failed, "CHECK AGAIN: refused: ends");
    status.refusal = NetClientRefusal::none;
    check(device_pick_check_step(&status) == DevicePickCheck::waiting, "CHECK AGAIN: idle, nothing said yet: wait");
}

int main()
{
    check_found_list_moves();
    check_paired_and_code();
    check_denies_share();
    check_again();
    if (g_failures == 0)
    {
        std::printf("device pick: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
