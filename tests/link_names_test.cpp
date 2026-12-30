// The link cable's console names (link_names.h): the system by protocol,
// then by extension, else the core's name.

#include <cstdio>
#include <cstring>

#include "link_names.h"
#include "test_check.h"

static void check_name(const char* protocol, const char* game, const char* core, uint32_t console, bool long_form,
                       const char* expected)
{
    char fallback[64] = {};
    LinkNames names = link_names_for(protocol, game, core, fallback, sizeof(fallback));
    char out[64] = {};
    link_names_console(&names, console, long_form, out, sizeof(out));
    if (std::strcmp(out, expected) != 0)
    {
        std::printf("FAIL: %s / %s / %s -> \"%s\", expected \"%s\"\n", protocol, game, core, out, expected);
        g_test_failures++;
    }
}

int main()
{
    check_name("gba-sio", "/games/Piccobots.gba", "mGBA Link", 2, false, "GBA 2");
    check_name("gba-sio", "/games/Piccobots.gba", "mGBA Link", 4, true, "GAME BOY ADVANCE 4");
    check_name("gb-sio", "/games/Tetris.gb", "Gambatte Link", 2, false, "GB 2");
    check_name("gb-sio", "/games/Pokemon Crystal.GBC", "Gambatte Link", 2, false, "GBC 2");
    check_name("gb-sio", "C:\\games\\set.zip#Zelda DX.gbc", "SameBoy Link", 3, true, "GAME BOY COLOR 3");
    check_name("ngp-sio", "/games/game.ngp", "Beetle NeoPop Link", 2, false, "NGP 2");
    check_name("ngp-sio", "/games/game.ngc", "Beetle NeoPop Link", 2, true, "NEO GEO POCKET COLOR 2");
    // Before the core said its protocol: by the extension.
    check_name("", "/games/Piccobots.gba", "mGBA Link", 2, false, "GBA 2");
    check_name(nullptr, "/games/Tetris.gb", "Gambatte Link", 2, true, "GAME BOY 2");
    // Unknown: the core's own name, upper-cased.
    check_name("", "/games/game.bin", "Test Link", 2, false, "TEST LINK 2");
    return test_result("link names");
}
