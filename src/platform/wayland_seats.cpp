#include "wayland_seats.h"

#include <SDL3/SDL.h>

#if defined(__linux__) && !defined(__ANDROID__)

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// The desktop's list of what it offers is asked for by hand, on a connection
// of our own: libwayland is SDL's, loaded by it only later.
constexpr uint32_t DISPLAY_ID = 1;    // wl_display is always object 1
constexpr uint32_t REGISTRY_ID = 2;   // ...and these two are ours
constexpr uint32_t DONE_ID = 3;
constexpr size_t   HEADER_SIZE = 8;   // the object, then the size and the message's number in one word
constexpr int      ANSWER_MS = 500;   // no answer by then: as if it had one seat
constexpr size_t   ANSWER_MAX = 16 * 1024;

static int connect_to_desktop()
{
    const char* display = std::getenv("WAYLAND_DISPLAY");
    const char* directory = std::getenv("XDG_RUNTIME_DIR");
    if (display == nullptr || display[0] == '\0' || (display[0] != '/' && directory == nullptr))
    {
        return -1;
    }
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    int length = display[0] == '/' ? std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", display)
                                   : std::snprintf(address.sun_path, sizeof(address.sun_path), "%s/%s", directory, display);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(address.sun_path))
    {
        return -1;
    }
    int connection = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (connection < 0)
    {
        return -1;
    }
    if (connect(connection, static_cast<const sockaddr*>(static_cast<const void*>(&address)), sizeof(address)) != 0)
    {
        close(connection);
        return -1;
    }
    return connection;
}

// The wl_seat among the whole messages in `data`; `done` once the list ended.
static uint32_t count_seats(const uint8_t* data, size_t size, bool* done)
{
    static const char SEAT[] = "wl_seat";
    uint32_t seats = 0;
    size_t   at = 0;
    while (size - at >= HEADER_SIZE)
    {
        uint32_t object = 0;
        uint32_t word = 0;
        std::memcpy(&object, data + at, sizeof(object));
        std::memcpy(&word, data + at + 4, sizeof(word));
        size_t   length = word >> 16;
        uint32_t message = word & 0xFFFFu;
        if (length < HEADER_SIZE || length > size - at)
        {
            break;
        }
        // wl_registry.global: its number, then the name's length (the 0 counted) and the name.
        const uint8_t* name = data + at + HEADER_SIZE + 8;
        if (object == REGISTRY_ID && message == 0 && length >= HEADER_SIZE + 8 + sizeof(SEAT) &&
            std::memcmp(name, SEAT, sizeof(SEAT)) == 0)
        {
            seats++;
        }
        *done = *done || object == DONE_ID;
        at += length;
    }
    return seats;
}

static uint32_t desktop_seats()
{
    int connection = connect_to_desktop();
    if (connection < 0)
    {
        return 0;
    }
    // wl_display.get_registry, then wl_display.sync: its answer comes after the list.
    const uint32_t request[6] = {DISPLAY_ID, (12u << 16) | 1u, REGISTRY_ID, DISPLAY_ID, 12u << 16, DONE_ID};
    uint32_t seats = 0;
    if (send(connection, request, sizeof(request), MSG_NOSIGNAL) == static_cast<ssize_t>(sizeof(request)))
    {
        uint8_t answer[ANSWER_MAX];
        size_t size = 0;
        bool   done = false;
        pollfd wait = {connection, POLLIN, 0};
        while (!done && size < sizeof(answer) && poll(&wait, 1, ANSWER_MS) > 0)
        {
            ssize_t got = recv(connection, answer + size, sizeof(answer) - size, 0);
            if (got <= 0)
            {
                break;
            }
            size += static_cast<size_t>(got);
            seats = count_seats(answer, size, &done);
        }
    }
    close(connection);
    return seats;
}

void wayland_seats_pick_driver()
{
    uint32_t seats = desktop_seats();
    if (seats >= 2 && SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland,x11"))
    {
        SDL_Log("Wayland: %u seats, a pointer each", static_cast<unsigned>(seats));
    }
}

#else

void wayland_seats_pick_driver()
{
}

#endif
