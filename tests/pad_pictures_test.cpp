// Checks which drawing shows a core's emulated controller (pad_pictures.h):
// the table's rows (snes9x's SNES Joypad: the SNES pad, the two-button cores:
// the NES pad, any joypad of theirs only), the RetroPad fallback, that each
// layout the table names is in layouts/ (the SNES one with no sticks or
// triggers), and where each RetroPad action is lit.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>
#include <string>

#include "input_layouts.h"
#include "host_fs.h"
#include "pad_pictures.h"
#include "test_check.h"

static bool is(const PadPictureRow* row, const char* id)
{
    return row != nullptr && row->layout == id;
}

static bool is_layout(const InputLayout* layout, const char* id)
{
    return layout != nullptr && layout->id == id;
}

static bool says(const char* text, const char* expected)
{
    return text != nullptr && std::strcmp(text, expected) == 0;
}

int main(int argc, char** argv)
{
    // A small table from text: order, wildcards, case, names.
    const char* text =
        "# a comment\n"
        "[ds]\ncore = melonDS DS\npicture = ds\nname = NINTENDO DS\n"
        "[a]\ncore = snes9x\ndevice = SNES Joypad\nlayout = Nintendo/snes\nname = SNES CONTROLLER\nname.es = MANDO DE SNES\n"
        "[b]\ncore = snes9x\nlayout = Nintendo/nes\n"
        "[c]\ncore = FCEUMM\nlayout = Nintendo/nes\nname = NES PAD\n"
        "[d]\nlayout = Generic/generic\nname.ES = ANY PAD\n"
        "[nolayout]\ncore = x\nname = lost\n"
        "[mouse]\ncore = snes9x\ndevice = SNES Mouse\npicture = Mouse\nname = SNES MOUSE\n";
    PadPictureTable small;
    check(pad_picture_table_parse(&small, text, std::strlen(text), "test") == 6, "parse: six rows, the pad row without a layout skipped, the mouse's and the DS's kept");
    check(is(pad_picture_find(&small, "snes9x", "snes joypad", true), "Nintendo/snes"), "the device's case doesn't matter");
    check(is(pad_picture_find(&small, "SNES9X", "SNES Joypad", true), "Nintendo/snes"), "the core's case doesn't matter");
    check(is(pad_picture_find(&small, "snes9x", "Multitap", true), "Nintendo/nes"), "first match wins: the any-joypad row of the same core");
    const PadPictureRow* parsed_mouse = pad_picture_find(&small, "snes9x", "SNES Mouse", false);
    check(parsed_mouse != nullptr && parsed_mouse->kind == PadPictureKind::mouse && parsed_mouse->layout.empty(),
          "picture = mouse: a mouse row with no layout");
    check(pad_picture_find(&small, "snes9x", "SNES Joypad", true)->kind == PadPictureKind::pad, "no picture key: a pad");
    check(pad_picture_find(&small, "snes9x", "Other Mouse", false) == nullptr, "a device-less row takes joypads only");
    check(is(pad_picture_find(&small, "fceumm", nullptr, true), "Nintendo/nes"), "a core row with no device: any joypad");
    check(is(pad_picture_find(&small, "other", "RetroPad", true), "Generic/generic"), "a row without core takes any core's joypad");
    const PadPictureRow* parsed_ds = pad_picture_find(&small, "melondsds", "RetroPad", true);
    check(parsed_ds != nullptr && parsed_ds->kind == PadPictureKind::ds && says(text_by_language(&parsed_ds->name, "es"), "NINTENDO DS"),
          "picture = ds: a DS row with no layout");
    const PadPictureRow* link_ds = pad_picture_find(&small, "melondsds_link", "RetroPad", true);
    check(link_ds != nullptr && link_ds->kind == PadPictureKind::ds, "a _link build with no row takes its base core's row, ahead of the any-core row");
    check(is(pad_picture_find(&small, "snes9x_link", "SNES Joypad", true), "Nintendo/snes"), "a _link build takes the base row that matches the device");
    check(is(pad_picture_find(&small, "other_link", "RetroPad", true), "Generic/generic"), "a _link build of a core with no rows: the any-core row");
    check(pad_picture_find(&small, "other", "Mouse", false) == nullptr, "no row for a non-joypad: nothing");
    check(pad_picture_find(&small, nullptr, nullptr, false) == nullptr, "no core, no joypad: nothing");
    const PadPictureRow* snes_row = pad_picture_find(&small, "snes9x", "SNES Joypad", true);
    check(snes_row != nullptr && says(text_by_language(&snes_row->name, "es"), "MANDO DE SNES"), "name.es for es");
    check(snes_row != nullptr && says(text_by_language(&snes_row->name, "ES"), "MANDO DE SNES"), "the language code's case doesn't matter");
    check(snes_row != nullptr && says(text_by_language(&snes_row->name, "en"), "SNES CONTROLLER"), "name for another language");
    check(snes_row != nullptr && says(text_by_language(&snes_row->name, nullptr), "SNES CONTROLLER"), "name for no language");
    const PadPictureRow* nameless = pad_picture_find(&small, "snes9x", "Multitap", true);
    check(nameless != nullptr && says(text_by_language(&nameless->name, "es"), ""), "no name: empty");
    const PadPictureRow* any = pad_picture_find(&small, "other", "RetroPad", true);
    check(any != nullptr && says(text_by_language(&any->name, "es"), "ANY PAD") && says(text_by_language(&any->name, "en"), ""),
          "a translation without a plain name");

    // Nothing loads: the built-in rows stand in.
    PadPictureTable fallback;
    check(!pad_picture_table_load(&fallback, "/nonexistent/pad_pictures.cfg") && fallback.rows.empty(), "a missing file loads nothing");
    pad_picture_table_builtin(&fallback);
    check(is(pad_picture_find(&fallback, "snes9x", "SNES Joypad", true), "Nintendo/snes"), "built in: snes9x's SNES Joypad");
    const PadPictureRow* mouse_row = pad_picture_find(&fallback, "snes9x", "SNES Mouse", false);
    check(mouse_row != nullptr && mouse_row->kind == PadPictureKind::mouse && mouse_row->layout.empty(), "built in: snes9x's mouse: the mouse drawing");
    check(is(pad_picture_find(&fallback, "snes9x", "SNES Joypad", true), "Nintendo/snes") &&
              pad_picture_find(&fallback, "snes9x", "SNES Joypad", true)->kind == PadPictureKind::pad, "built in: a pad row is a pad");
    check(pad_picture_find(&fallback, "snes9x", "Multitap", true) == nullptr, "built in: snes9x's Multitap: not listed yet");
    check(is(pad_picture_find(&fallback, "fceumm", "RetroPad", true), "Nintendo/nes"), "built in: a NES core's joypad");
    check(pad_picture_find(&fallback, "fceumm", "Zapper", false) == nullptr, "built in: a Zapper: no pad drawing");
    check(is(pad_picture_find(&fallback, "gambatte", nullptr, true), "Nintendo/gameboy"), "built in: Game Boy");
    check(is(pad_picture_find(&fallback, "Genesis Plus GX", "MD Joypad 6 Button", true), "Sega/genesis6"), "built in: six-button pad");
    check(is(pad_picture_find(&fallback, "genesis_plus_gx", "MD Joypad 6 Button", true), "Sega/genesis6"), "built in: ...by its file's name");
    check(pad_picture_find(&fallback, "genesis_plus", nullptr, true) == nullptr, "built in: part of a core's name is another core");
    check(is(pad_picture_find(&fallback, "Genesis Plus GX", "MD Joypad 3 Button", true), "Sega/genesis3"), "built in: three-button pad");
    const PadPictureRow* ds_row = pad_picture_find(&fallback, "melondsds", "Nintendo DS", true);
    check(ds_row != nullptr && ds_row->kind == PadPictureKind::ds && ds_row->layout.empty(), "built in: melonDS DS: a DS");
    check(pad_picture_find(&fallback, nullptr, nullptr, true) == nullptr, "built in: no core: the RetroPad");

    bool minus = true;
    check(pad_picture_control(InputAction::pad_b, &minus) == InputMapControl::south && !minus, "B: the bottom face button");
    check(pad_picture_control(InputAction::pad_y, &minus) == InputMapControl::west, "Y: the left one");
    check(pad_picture_control(InputAction::pad_select, &minus) == InputMapControl::back, "SELECT");
    check(pad_picture_control(InputAction::pad_l, &minus) == InputMapControl::left_shoulder, "L: the left shoulder");
    check(pad_picture_control(InputAction::pad_left_y_minus, &minus) == InputMapControl::left_y && minus,
          "the left stick up: pushed up");
    check(pad_picture_control(InputAction::pad_turbo, &minus) == InputMapControl::count, "TURBO: nothing lit");

    // The mouse's actions: its buttons and the cursor's directions, nothing else.
    check(pad_picture_mouse_part(InputAction::mouse_left) == PadPictureMousePart::left, "mouse: left button");
    check(pad_picture_mouse_part(InputAction::mouse_right) == PadPictureMousePart::right, "mouse: right button");
    check(pad_picture_mouse_part(InputAction::cursor_up) == PadPictureMousePart::movement &&
              pad_picture_mouse_part(InputAction::cursor_down) == PadPictureMousePart::movement &&
              pad_picture_mouse_part(InputAction::cursor_left) == PadPictureMousePart::movement &&
              pad_picture_mouse_part(InputAction::cursor_right) == PadPictureMousePart::movement,
          "mouse: the four directions are the movement");
    check(pad_picture_mouse_part(InputAction::mouse_wheel_up) == PadPictureMousePart::none &&
              pad_picture_mouse_part(InputAction::pad_b) == PadPictureMousePart::none, "mouse: wheel and pad buttons: no part");
    check(pad_picture_control(InputAction::mouse_left, &minus) == pad_picture_mouse_control(PadPictureMousePart::left) &&
              pad_picture_control(InputAction::cursor_left, &minus) == pad_picture_mouse_control(PadPictureMousePart::movement),
          "mouse actions ride on the mouse controls");
    check(pad_picture_control_on(PadPictureKind::ds, InputAction::cursor_left, &minus) == InputMapControl::right_trigger &&
              pad_picture_control_on(PadPictureKind::ds, InputAction::mouse_left, &minus) == InputMapControl::right_trigger &&
              pad_picture_control_on(PadPictureKind::pad, InputAction::mouse_left, &minus) == InputMapControl::count &&
              pad_picture_control_on(PadPictureKind::ds, InputAction::pad_b, &minus) == InputMapControl::south,
          "a console's pointer: the DS's touch screen, no button of another pad");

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
    if (argc > 1)
    {
        // What CORE MANAGER draws for a core: the table's row, else its layout, else the RetroPad.
        InputLayouts layouts;
        input_layouts_load_directory(&layouts, argv[1]);
        PadPictureTable table;
        pad_picture_table_builtin(&table);
        PadPictureChoice nes = pad_picture_of_core(&table, &layouts, "nestopia");
        check(nes.kind == PadPictureKind::pad && nes.layout != nullptr && nes.layout->id == "Nintendo/nes", "of a core: its row's");
        check(pad_picture_of_core(&table, &layouts, "melondsds").kind == PadPictureKind::ds, "of a core: the DS");
        PadPictureChoice snes = pad_picture_of_core(&table, &layouts, "snes9x");
        check(snes.kind == PadPictureKind::pad && snes.layout != nullptr && snes.layout->id == "Nintendo/snes",
              "of a core: a row for one device isn't the core's, its layout is");
        PadPictureChoice gba = pad_picture_of_core(&table, &layouts, "mgba_link");
        check(gba.layout != nullptr && gba.layout->id == "Nintendo/gba" && input_layout_has(gba.layout, InputMapControl::left_shoulder) &&
                  !input_layout_has(gba.layout, InputMapControl::north),
              "of a core: a touch pad only layout is drawn with its own buttons");
        check(pad_picture_of_core(&table, &layouts, "piccobots").layout == nullptr, "of a core: the RetroPad for the others");
        check(is_layout(pad_picture_of_core(&table, &layouts, "gearboy").layout, "Nintendo/gameboy") &&
                  is_layout(pad_picture_of_core(&table, &layouts, "gambatte").layout, "Nintendo/gameboy"),
              "of a core: a Game Boy core, with a row or without");
        check(is_layout(pad_picture_of_core(&table, &layouts, "dosbox_pure").layout, "PC/gravis") &&
                  is_layout(pad_picture_of_core(&table, &layouts, "geardox").layout, "PC/gravis"),
              "of a core: the MS-DOS cores' Gravis");
        check(is_layout(pad_picture_of_core(&table, &layouts, "genesis_plus_gx").layout, "Sega/genesis6") &&
                  is_layout(pad_picture_of_core(&table, &layouts, "gearsystem").layout, "Sega/mastersystem"),
              "of a core with several systems: its first one's");

        // The running game's.
        check(is_layout(pad_picture_of_game(&table, &layouts, "mgba", "Nintendo Game Boy Advance", true, "gb").layout, "Nintendo/gameboy") &&
                  is_layout(pad_picture_of_game(&table, &layouts, "mgba", "Nintendo Game Boy Advance", true, "gba").layout, "Nintendo/gba"),
              "of a game: mGBA draws the game's console");
        PadPictureChoice gear = pad_picture_of_game(&table, &layouts, "genesis_plus_gx", "MD Joypad 6 Button", true, "gg");
        check(is_layout(gear.layout, "Sega/gamegear") && gear.row == nullptr, "of a game: a .gg is a Game Gear whatever the pad's name");
        PadPictureChoice drive = pad_picture_of_game(&table, &layouts, "genesis_plus_gx", "MD Joypad 3 Button", true, "md");
        check(is_layout(drive.layout, "Sega/genesis3") && drive.row != nullptr, "of a game: a Mega Drive's by its device's row");
        check(is_layout(pad_picture_of_game(&table, &layouts, "genesis_plus_gx", "MS Joypad 2 Button", true, "sms").layout, "Sega/mastersystem"),
              "of a game: by the core's name for the device");
        check(pad_picture_of_game(&table, &layouts, "snes9x", "SNES Mouse", false, "sfc").kind == PadPictureKind::mouse,
              "of a game: a mouse on the port is a mouse");
        PadPictureChoice boy = pad_picture_of_game(&table, &layouts, "gambatte", nullptr, true, "gbc");
        check(is_layout(boy.layout, "Nintendo/gameboy") && boy.row != nullptr, "of a game: the core's row names the same drawing");
        check(pad_picture_of_game(&table, &layouts, "melondsds", "Nintendo DS", true, "nds").kind == PadPictureKind::ds, "of a game: a DS");
        check(pad_picture_of_game(&table, &layouts, "dosbox_pure", "Keyboard", false, "zip").layout == nullptr, "of a game: no joypad: nothing");
        check(pad_picture_of_game(&table, &layouts, "piccobots", "RetroPad", true, "").layout == nullptr, "of a game: the RetroPad for the others");
    }
    if (argc > 1)
    {
        // The shipped table: parses, every row's layout is a file in layouts/, and it says what the built-in rows do.
        std::string path = std::string(argv[1]) + "/pad_pictures.cfg";
        PadPictureTable shipped;
        check(pad_picture_table_load(&shipped, path.c_str()), "shipped: layouts/pad_pictures.cfg loads");
        PadPictureTable builtin;
        pad_picture_table_builtin(&builtin);
        check(shipped.rows.size() == builtin.rows.size(), "shipped: every built-in row is in the file");
        for (size_t i = 0; i < shipped.rows.size(); i++)
        {
            std::string layout_file = std::string(argv[1]) + "/" + shipped.rows[i].layout + ".cfg";
            check(shipped.rows[i].kind != PadPictureKind::pad || host_fs_exists(layout_file.c_str()), "shipped: the pad row's layout file exists");
            check(!shipped.rows[i].name.text.empty() && !shipped.rows[i].name.others.empty(), "shipped: the row has a name and a Spanish one");
            if (i < builtin.rows.size())
            {
                check(shipped.rows[i].core == builtin.rows[i].core && shipped.rows[i].device == builtin.rows[i].device &&
                          shipped.rows[i].layout == builtin.rows[i].layout,
                      "shipped: same row as the built-in one");
            }
        }
    }
    return test_result("pad pictures");
}
