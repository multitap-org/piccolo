// NETPLAY's public rooms: the beacon's list and its pings (public_rooms.h).

#include "public_rooms.h"

#include <cstdio>

#include "host_fs.h"
#include "host_log.h"
#include "net_host.h"
#include "net_signal.h"
#if defined(PICCOLO_GUEST_CARD)   // this build has HTTP (CMakeLists.txt)
#include "net_http.h"
#endif
#if defined(SDL_PLATFORM_EMSCRIPTEN)
#include <emscripten/emscripten.h>
#endif

enum class PublicRoomsRequest
{
    none,
    running,
    finished,   // `answer` is the main thread's again
};

constexpr uint32_t PING_POLL_MS = 1;

// --- The request ------------------------------------------------------------

#if defined(SDL_PLATFORM_EMSCRIPTEN)
// On the request's thread, a worker: there a browser allows a request that
// waits for its answer. The size, or -1.
EM_JS(int, public_rooms_browser_get, (const char* url, uint8_t* out, int capacity), {
    var request = new XMLHttpRequest();
    try
    {
        request.open('GET', UTF8ToString(url), false);
        request.responseType = 'arraybuffer';
        request.send();
    }
    catch (error)
    {
        return -1;
    }
    if (request.status !== 200 || !request.response)
    {
        return -1;
    }
    var bytes = new Uint8Array(request.response);
    if (bytes.length > capacity)
    {
        return -1;
    }
    HEAPU8.set(bytes, out);
    return bytes.length;
});
#endif

#if defined(PICCOLO_GUEST_CARD)
static bool read_answer(const char* path, std::vector<uint8_t>* answer)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path, &data, &size))
    {
        return false;
    }
    answer->assign(data, data + size);
    delete[] data;
    return true;
}
#endif

static int request_thread(void* user)
{
    PublicRooms* rooms = static_cast<PublicRooms*>(user);
    rooms->answer.clear();
#if defined(PICCOLO_GUEST_CARD)
    char error[256] = {};
    if (!net_http_download(rooms->request_url.c_str(), rooms->request_path.c_str(),
                           static_cast<int64_t>(NET_PUBLIC_LIST_MAX_BYTES), error, sizeof(error)))
    {
        host_log(LogLevel::warning, "Netplay: the public rooms didn't come: %s", error);
    }
    else if (!read_answer(rooms->request_path.c_str(), &rooms->answer))
    {
        host_log(LogLevel::warning, "Netplay: the public rooms came, but %s can't be read", rooms->request_path.c_str());
    }
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
    rooms->answer.resize(NET_PUBLIC_LIST_MAX_BYTES);
    int size = public_rooms_browser_get(rooms->request_url.c_str(), rooms->answer.data(), static_cast<int>(rooms->answer.size()));
    rooms->answer.resize(size > 0 ? static_cast<size_t>(size) : 0);
#endif
    SDL_SetAtomicInt(&rooms->asking, static_cast<int>(PublicRoomsRequest::finished));
    return 0;
}

static PublicRoomsRequest request_state(PublicRooms* rooms)
{
    return static_cast<PublicRoomsRequest>(SDL_GetAtomicInt(&rooms->asking));
}

static void start_request(PublicRooms* rooms, double now)
{
    rooms->last_ask = now;
    rooms->next_ask = now + NET_PUBLIC_LIST_SECONDS;
    rooms->request_beacon = rooms->beacon;
    rooms->request_url = net_public_list_url(rooms->beacon.c_str());
    rooms->request_path = rooms->folder + "/public_rooms.bin";
    SDL_SetAtomicInt(&rooms->asking, static_cast<int>(PublicRoomsRequest::running));
    rooms->request = SDL_CreateThread(request_thread, "public rooms", rooms);
    if (rooms->request == nullptr)
    {
        SDL_SetAtomicInt(&rooms->asking, static_cast<int>(PublicRoomsRequest::none));
        host_log(LogLevel::warning, "Netplay: no thread to ask for the public rooms: %s", SDL_GetError());
    }
}

static void finish_request(PublicRooms* rooms)
{
    SDL_WaitThread(rooms->request, nullptr);
    rooms->request = nullptr;
    SDL_SetAtomicInt(&rooms->asking, static_cast<int>(PublicRoomsRequest::none));
}

// --- The pings --------------------------------------------------------------

static int ping_poll_thread(void* user)
{
    PublicRooms* rooms = static_cast<PublicRooms*>(user);
    while (SDL_GetAtomicInt(&rooms->ping_stop) == 0)
    {
        SDL_LockMutex(rooms->ping_lock);
        net_pings_poll(rooms->pings, net_seconds());
        SDL_UnlockMutex(rooms->ping_lock);
        SDL_Delay(PING_POLL_MS);
    }
    return 0;
}

static void stop_pings(PublicRooms* rooms)
{
    if (rooms->ping_thread != nullptr)
    {
        SDL_SetAtomicInt(&rooms->ping_stop, 1);
        SDL_WaitThread(rooms->ping_thread, nullptr);
        rooms->ping_thread = nullptr;
    }
    if (rooms->pings != nullptr)
    {
        net_pings_destroy(rooms->pings);
        rooms->pings = nullptr;
    }
    if (rooms->ping_lock != nullptr)
    {
        SDL_DestroyMutex(rooms->ping_lock);
        rooms->ping_lock = nullptr;
    }
}

// Without them (no WebRTC in this build, no thread) the rooms are listed with no ping.
static void start_pings(PublicRooms* rooms)
{
    rooms->pings = net_pings_create(net_signal_url(rooms->beacon.c_str()).c_str(), net_signal_stun(rooms->beacon.c_str()).c_str());
    if (rooms->pings == nullptr)
    {
        return;
    }
    rooms->ping_lock = SDL_CreateMutex();
    if (rooms->ping_lock == nullptr)
    {
        stop_pings(rooms);
        return;
    }
    SDL_SetAtomicInt(&rooms->ping_stop, 0);
    rooms->ping_thread = SDL_CreateThread(ping_poll_thread, "room pings", rooms);
    if (rooms->ping_thread == nullptr)
    {
        stop_pings(rooms);
    }
}

static void measure(PublicRooms* rooms)
{
    if (rooms->pings == nullptr)
    {
        return;
    }
    BeaconId meetings[NET_PUBLIC_LIST_MAX];
    for (uint32_t i = 0; i < rooms->list.count; i++)
    {
        meetings[i] = rooms->list.rooms[i].meeting;
    }
    SDL_LockMutex(rooms->ping_lock);
    net_pings_set_rooms(rooms->pings, meetings, rooms->list.count);
    SDL_UnlockMutex(rooms->ping_lock);
}

// --- The whole --------------------------------------------------------------

void public_rooms_start(PublicRooms* rooms, const char* beacon, const uint8_t* public_key, const char* folder)
{
    if (rooms->running)
    {
        return;
    }
    rooms->beacon = beacon;
    rooms->folder = folder;
    rooms->list = NetPublicList{};
    net_public_list_set_own_key(&rooms->list, public_key);
    // Closed and opened again soon after: the beacon's pace holds all the same.
    rooms->next_ask = rooms->last_ask < 0.0 ? 0.0 : rooms->last_ask + NET_PUBLIC_LIST_SECONDS;
    rooms->running = true;
    start_pings(rooms);
}

void public_rooms_stop(PublicRooms* rooms)
{
    if (!rooms->running)
    {
        return;
    }
    stop_pings(rooms);
    rooms->list = NetPublicList{};
    rooms->running = false;
}

void public_rooms_shutdown(PublicRooms* rooms)
{
    public_rooms_stop(rooms);
    if (rooms->request != nullptr)
    {
        finish_request(rooms);
    }
}

bool public_rooms_update(PublicRooms* rooms, double now)
{
    if (!rooms->running)
    {
        return false;
    }
    if (request_state(rooms) == PublicRoomsRequest::finished)
    {
        finish_request(rooms);
        if (rooms->request_beacon != rooms->beacon)
        {
            return false;   // BEACON SERVER changed while it was asked
        }
        bool taken = net_public_list_refresh(&rooms->list, rooms->answer.empty() ? nullptr : rooms->answer.data(), rooms->answer.size());
        if (taken)
        {
            measure(rooms);
        }
        return taken;
    }
    if (request_state(rooms) == PublicRoomsRequest::none && now >= rooms->next_ask)
    {
        start_request(rooms, now);
    }
    return false;
}

void public_rooms_refresh(PublicRooms* rooms)
{
    rooms->next_ask = rooms->last_ask < 0.0 ? 0.0 : rooms->last_ask + NET_PUBLIC_LIST_SECONDS;
}
