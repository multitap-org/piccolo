// The browser only (CMake adds it for Emscripten): the functions the page
// calls into web_shell.h. The page calls from its events on the main thread,
// where the loop runs between frames.

#include "web_shell.h"

#include <emscripten/emscripten.h>

// 0 until main() attached it and the document exists: the page asks again.
extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccolo_web_revision(int32_t document)
{
    WebShell* shell = web_shell_attached();
    return shell != nullptr ? web_shell_revision(shell, document) : 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* piccolo_web_document(int32_t document)
{
    const WebShell* shell = web_shell_attached();
    return shell != nullptr ? web_shell_document(shell, document) : "";
}

// The page's ?invite: a guest link is wanted (app_web.cpp makes it once the
// game runs), and the link once it shows ("" until then). 0: main() hasn't
// attached the shell yet, the page asks again.
extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccolo_web_invite()
{
    WebShell* shell = web_shell_attached();
    if (shell == nullptr)
    {
        return 0;
    }
    shell->invite = true;
    return 1;
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* piccolo_web_invite_link()
{
    const WebShell* shell = web_shell_attached();
    return shell != nullptr ? shell->invite_link : "";
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* piccolo_web_invite_qr()
{
    const WebShell* shell = web_shell_attached();
    return shell != nullptr ? shell->invite_qr : "";
}

// The page's #join= link (a netplay room), given after the join panel's
// game was opened: app_web.cpp holds it until that game runs. 0: main()
// hasn't attached the shell yet, the page asks again.
extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccolo_web_join(const char* link)
{
    WebShell* shell = web_shell_attached();
    if (shell == nullptr || link == nullptr)
    {
        return 0;
    }
    shell->join_link = link;
    return 1;
}

// Where the save of the game the page just opened (multitap_web_open) is
// read from as it starts ("": none kept, or nothing opened): the join
// panel writes the save it was given there before the start.
extern "C" EMSCRIPTEN_KEEPALIVE const char* piccolo_web_opened_save()
{
    const WebShell* shell = web_shell_attached();
    return shell != nullptr ? shell->opened_save.c_str() : "";
}

extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccolo_web_command(int32_t command, int32_t a, int32_t b, const char* key,
                                                           const char* text)
{
    WebShell* shell = web_shell_attached();
    return shell != nullptr && web_shell_command(shell, command, a, b, key, text) ? 1 : 0;
}
