// The touch pad's STYLEs that ship (layouts/): each [touch] is understood, its
// parts are apart and on the screen both ways up, every button once; and which
// one AUTO gives a file or a core.

#include <cstdio>
#include <cstring>

#include "input_layouts.h"
#include "pad_arrangement.h"
#include "retropad.h"
#include "test_check.h"

static bool overlap(const PadPart* a, const PadPart* b)
{
    return a->x < b->x + b->width && b->x < a->x + a->width && a->y < b->y + b->height && b->y < a->y + a->height;
}

static int32_t buttons_in(const PadArrangement* arrangement)
{
    int32_t count = 0;
    while (count < PAD_ARRANGED_FACE && arrangement->buttons[count].part != nullptr)
    {
        count++;
    }
    return count;
}

static void check_style(const InputLayout* layout)
{
    char what[200];
    PadArrangement arrangement;
    arrangement.edits = layout->id;
    bool understood = true;
    for (size_t r = 0; r < layout->touch.size(); r++)
    {
        understood = pad_arrangement_set(&arrangement, layout->touch[r].key.c_str(), layout->touch[r].value.c_str()) && understood;
    }
    std::snprintf(what, sizeof(what), "%s: understood, with a button in each place", layout->id.c_str());
    check(understood && arrangement.face != PadFace::none && buttons_in(&arrangement) == pad_face_buttons(arrangement.face), what);
    for (int32_t way = 0; way < 2; way++)
    {
        PadPart parts[PAD_MAX_PARTS];
        int32_t count = pad_arrangement_parts(&arrangement, way == 1, parts);
        float width = way == 1 ? 844.0f : 390.0f;
        float height = way == 1 ? 390.0f : 420.0f;
        bool on_screen = count > 0 && count < PAD_MAX_PARTS;
        bool apart = true;
        bool once = true;
        for (int32_t i = 0; i < count; i++)
        {
            const PadPart* part = &parts[i];
            on_screen = on_screen && part->x >= 0.0f && part->y >= 0.0f && part->x + part->width <= width && part->y + part->height <= height;
            for (int32_t j = i + 1; j < count; j++)
            {
                apart = apart && !overlap(part, &parts[j]);
                once = once && std::strcmp(part->id, parts[j].id) != 0;
            }
        }
        std::snprintf(what, sizeof(what), "%s, %s: on the screen, apart, each button once", layout->id.c_str(), way == 1 ? "sideways" : "upright");
        check(on_screen && apart && once, what);
    }
}

static bool is(const InputLayout* layout, const char* id)
{
    return layout != nullptr && layout->id == id;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <layouts folder>\n", argv[0]);
        return 1;
    }
    InputLayouts layouts;
    input_layouts_load_directory(&layouts, argv[1]);
    size_t styles = 0;
    for (size_t l = 0; l < layouts.layouts.size(); l++)
    {
        const InputLayout* layout = &layouts.layouts[l];
        if (!layout->touch.empty())
        {
            check_style(layout);
            styles++;
        }
        check(!layout->touch_only || !layout->touch.empty() || !layout->picture.empty(),
              "a layout nobody maps has its touch buttons, or is a drawing");
    }
    check(styles == 23, "the 23 styles");

    check(is(input_layouts_for_controller(&layouts, "MD Joypad 3 Button"), "Sega/genesis3"), "AUTO: the core has a 3-button pad");
    check(is(input_layouts_for_controller(&layouts, "PlayStation Controller"), "Sony/playstation"), "AUTO: the first PlayStation's");
    check(is(input_layouts_for_controller(&layouts, "DualShock"), "Sony/dualshock"), "AUTO: a DualShock");
    check(is(input_layouts_for_controller(&layouts, "Avenue Pad 6"), "NEC/pcengine6"), "AUTO: PC Engine's 6 buttons");
    check(is(input_layouts_for_controller(&layouts, "First 2 Button Joystick"), "PC/joystick2"), "AUTO: MS-DOS's 2-button joystick");
    check(input_layouts_for_controller(&layouts, "Joypad Auto") == nullptr, "AUTO: a name that says nothing");

    check(is(input_layouts_for_extension(&layouts, "gba"), "Nintendo/gba"), "AUTO: a GBA game");
    check(is(input_layouts_for_extension(&layouts, "gbc"), "Nintendo/nes"), "AUTO: a Game Boy Color game");
    check(is(input_layouts_for_extension(&layouts, "md"), "Sega/genesis6"), "AUTO: a Genesis game");
    check(is(input_layouts_for_extension(&layouts, "sms"), "Sega/mastersystem"), "AUTO: a Master System game");
    check(is(input_layouts_for_core(&layouts, "genesis_plus_gx"), "Sega/genesis6"), "AUTO: a disc on Genesis Plus GX");
    check(is(input_layouts_for_core(&layouts, "mednafen_saturn"), "Sega/saturn"), "AUTO: Beetle Saturn");
    check(is(input_layouts_for_core(&layouts, "mednafen_psx"), "Sony/dualshock"), "AUTO: Beetle PSX, with its sticks");
    check(is(input_layouts_for_core(&layouts, "geartowns"), "Fujitsu/fmtowns"), "AUTO: Geartowns");
    // (Its Game Boy games say so by their extension, checked first; a zip doesn't.)
    check(is(input_layouts_for_core(&layouts, "mgba"), "Nintendo/gba"), "AUTO: a zip on mGBA");
    check(input_layouts_for_core(&layouts, "dosbox_pure") == nullptr, "AUTO: a core that doesn't say it: the RetroPad");

    std::vector<std::string> makers;
    input_layouts_makers(&layouts, &makers);
    bool only_real = true;
    for (size_t m = 0; m < makers.size(); m++)
    {
        only_real = only_real && makers[m] != "Coleco" && makers[m] != "NEC";
    }
    check(only_real, "MAP CONTROLLER doesn't offer the ones only for the touch pad");
    return test_result("touch styles");
}
