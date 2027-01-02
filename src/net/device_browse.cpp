// LOAD GAME's look at another device's folders (device_browse.h).

#include "device_browse.h"

#include <utility>   // std::swap

#include <SDL3/SDL_thread.h>

// As long as a game without a copy here waits (device_game.cpp).
constexpr double CONNECT_SECONDS = 20.0;

// The path on the device ("" for the device alone).
static std::string path_of(const std::string& address)
{
    size_t slash = address.find('/');
    return slash == std::string::npos ? std::string() : address.substr(slash + 1);
}

static void run(DeviceBrowse* browse, std::string path)
{
    DeviceGameAnswer answer = browse->source.connect(browse->source.user, CONNECT_SECONDS, &browse->cancel);
    std::vector<NetShareEntry> entries;
    if (answer == DeviceGameAnswer::ok)
    {
        {
            std::lock_guard<std::mutex> guard(browse->lock);
            browse->status.step = DeviceBrowseStep::listing;
        }
        answer = browse->source.list(browse->source.user, path.c_str(), &entries, &browse->cancel);
    }
    {
        std::lock_guard<std::mutex> guard(browse->lock);
        browse->status.step = answer == DeviceGameAnswer::ok ? DeviceBrowseStep::done : DeviceBrowseStep::failed;
        browse->status.answer = answer;
        browse->status.entries.swap(entries);
    }
    SDL_CleanupTLS();   // SDL's per-thread data: it didn't start this thread
    browse->ended = true;
}

void device_browse_stop(DeviceBrowse* browse)
{
    browse->cancel = true;
    if (browse->worker.joinable())
    {
        browse->worker.join();
    }
    browse->status = DeviceBrowseStatus();   // no worker: no lock needed
}

void device_browse_start(DeviceBrowse* browse, const DeviceGameSource* source, const char* address)
{
    device_browse_stop(browse);
    browse->source = *source;
    browse->cancel = false;
    browse->ended = false;
    browse->status.step = DeviceBrowseStep::connecting;
    browse->status.address = address;
    browse->worker = std::thread(run, browse, path_of(address));
}

void device_browse_take(DeviceBrowse* browse, DeviceBrowseStatus* status)
{
    std::lock_guard<std::mutex> guard(browse->lock);
    if (browse->status.step == DeviceBrowseStep::done || browse->status.step == DeviceBrowseStep::failed)
    {
        *status = DeviceBrowseStatus();
        std::swap(*status, browse->status);
        return;
    }
    *status = browse->status;
}

bool device_browse_busy(const DeviceBrowse* browse)
{
    return browse->worker.joinable() && !browse->ended;
}
