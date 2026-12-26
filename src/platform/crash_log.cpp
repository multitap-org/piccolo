// The report a crash leaves on Windows (crash_log.h).

#include "crash_log.h"

#if defined(PICCOLO_DRMINGW)

#include <exchndl.h>

#include <SDL3/SDL_log.h>

void crash_log_start()
{
    ExcHndlInit();
    SDL_Log("Crash log: a crash writes piccolo-debug.RPT next to piccolo-debug.exe (Dr. Mingw)");
}

#else

void crash_log_start()
{
}

#endif
