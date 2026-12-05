// Checks which drawing shows a core's emulated controller (pad_pictures.h):
// the table's rows (snes9x's SNES Joypad: the SNES pad, the two-button cores:
// the NES pad, any joypad of theirs only), the RetroPad fallback, that each
// layout the table names is in layouts/ (the SNES one with no sticks or
// triggers), and where each RetroPad action is lit.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "input_layouts.h"
#include "pad_pictures.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static bool is(const char* layout, const char* id)
{
    return layout != nullptr && std::strcmp(layout, id) == 0;
}

int main(int argc, char** argv)
{
    check(is(pad_picture_layout("snes9x", "SNES Joypad", true), "Nintendo/snes"), "snes9x's SNES Joypad: the SNES pad");
    check(is(pad_picture_layout("snes9x", "snes joypad", true), "Nintendo/snes"), "the device's case doesn't matter");
    check(pad_picture_layout("snes9x", "SNES Mouse", false) == nullptr, "snes9x's mouse: the RetroPad (not listed)");
    check(pad_picture_layout("snes9x", "Multitap", true) == nullptr, "snes9x's Multitap: not listed yet");
    check(is(pad_picture_layout("fceumm", "RetroPad", true), "Nintendo/nes"), "a NES core's joypad: the NES pad");
    check(pad_picture_layout("fceumm", "Zapper", false) == nullptr, "a NES core's Zapper: not a joypad, no pad drawing");
    check(is(pad_picture_layout("gambatte", nullptr, true), "Nintendo/nes"), "Game Boy: the two-button pad");
    check(pad_picture_layout("genesis_plus_gx", "6 Button Pad", true) == nullptr, "not listed: the RetroPad");
    check(pad_picture_layout(nullptr, nullptr, true) == nullptr, "no core: the RetroPad");

    bool minus = true;
    check(pad_picture_control(InputAction::pad_b, &minus) == InputMapControl::south && !minus, "B: the bottom face button");
    check(pad_picture_control(InputAction::pad_y, &minus) == InputMapControl::west, "Y: the left one");
    check(pad_picture_control(InputAction::pad_select, &minus) == InputMapControl::back, "SELECT");
    check(pad_picture_control(InputAction::pad_l, &minus) == InputMapControl::left_shoulder, "L: the left shoulder");
    check(pad_picture_control(InputAction::pad_left_y_minus, &minus) == InputMapControl::left_y && minus,
          "the left stick up: pushed up");
    check(pad_picture_control(InputAction::pad_turbo, &minus) == InputMapControl::count, "TURBO: nothing lit");

    if (argc > 1)
    {
        InputLayouts layouts;
        input_layouts_load_directory(&layouts, argv[1]);
        const InputLayout* snes = input_layouts_find(&layouts, "Nintendo/snes");
        check(snes != nullptr && input_layouts_find(&layouts, "Nintendo/nes") != nullptr, "layouts: the table's are there");
        check(snes != nullptr && snes->sticks == 0 && !input_layout_has(snes, InputMapControl::left_trigger) &&
                  input_layout_has(snes, InputMapControl::left_shoulder) && input_layout_has(snes, InputMapControl::north),
              "layouts: the SNES pad has L / R and four faces, no sticks or triggers");
    }
    if (g_failures != 0)
    {
        std::printf("pad pictures: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("pad pictures: all checks passed\n");
    check(std::strcmp(pad_picture_layout("Genesis Plus GX", "MD Joypad 6 Button", true), "Sega/genesis6") == 0,
          "Genesis Plus GX's six-button pad: the Genesis six-button drawing");
    check(pad_picture_layout("Genesis Plus GX", "MD Joypad 3 Button", true) == nullptr, "its 3-button pad: the RetroPad");
    return 0;
}
