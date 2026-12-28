#pragma once

// Which drawing shows a core's emulated controller (piccolo-agents
// docs/pad-pictures.md; Andrés, 2026-12-04: "poco a poco, con lo que vamos
// probando, vamos haciendo una tabla de qué control mostrar para qué control
// de cores"). One table, PAD_PICTURES in pad_pictures.cpp: a core (its short
// name, "" any) and the device it has on the port (as SET_CONTROLLER_INFO
// names it, "" any joypad) give a layout from layouts/ (its parts only: the
// SNES pad has no sticks or triggers). Not listed: the layout the touch pad's
// STYLE would take (pad_picture_of_game), else the RetroPad drawing.
// Adding a row is the only change a new pairing needs, and no rebuild: the
// file is text. A row may also carry a name for the drawing ("name = SNES
// CONTROLLER", "name.es = MANDO DE SNES"): `name.<language code>` replaces
// `name` when piccolo is in that language. No GUI.

#include <cstdint>
#include <string>
#include <vector>

#include "input_bindings.h"
#include "input_layouts.h"
#include "input_sdl_mapping.h"

// What a row draws: the pad (its layout) or another device. More kinds come
// with their drawings (a lightgun).
enum class PadPictureKind
{
    pad,
    mouse,
    ds,      // a Nintendo DS, open
};

// A row's name in one language ("name.es = ...").
struct PadPictureName
{
    std::string language;   // the code, lower case ("es")
    std::string text;
};

struct PadPictureRow
{
    std::string core;     // the core's short name, its file's without _libretro ("" any); case, spaces, _ and - don't matter
    std::string device;   // the device on the port as the core names it ("" any joypad); case doesn't matter
    PadPictureKind kind = PadPictureKind::pad;   // "picture = pad | mouse | ds"
    std::string layout;   // layouts/<id>.cfg (a pad's; the others have none)
    std::string name;     // what the remapper calls the drawing ("" none: the core's own device name)
    std::vector<PadPictureName> names;   // the same in other languages
};

// The rows in file order; the first that matches wins.
struct PadPictureTable
{
    std::vector<PadPictureRow> rows;
};

// Fills `table` from the text of a pad_pictures.cfg (settings_file.h's format;
// one section per row, keys core, device, picture, layout, name, name.<language>).
// A pad row without a layout is skipped (logged); the others need none. Returns the rows kept.
size_t pad_picture_table_parse(PadPictureTable* table, const char* text, size_t size, const char* source_name);

// Reads `path`. False if it can't be read or has no rows: `table` is then
// left as it was.
bool pad_picture_table_load(PadPictureTable* table, const char* path);

// The rows piccolo ships built in: the table when the file is missing.
void pad_picture_table_builtin(PadPictureTable* table);

// The row for that core's device, or nullptr (the RetroPad drawing: every
// part). `joypad`: the device is a joypad (rows that name no device take only
// those).
const PadPictureRow* pad_picture_find(const PadPictureTable* table, const char* core, const char* device_name, bool joypad);

// What is drawn, and the row that said so (nullptr: a layout did; the core's own
// name for the device stays). No layout: the RetroPad, or `kind`'s drawing.
struct PadPictureChoice
{
    PadPictureKind       kind = PadPictureKind::pad;
    const InputLayout*   layout = nullptr;
    const PadPictureRow* row = nullptr;
};

// The controller of a port of the running game (Andrés, 2026-12-27: a core with
// several systems shows the game's). In order: a console with its own screen by
// the game's file (`extension`, lowercase: a .gg is played on a Game Gear,
// whatever pad the core names), the core's and device's row, the layout of the
// device as the core names it, the game's, the core's. Else the RetroPad.
PadPictureChoice pad_picture_of_game(const PadPictureTable* table, const InputLayouts* layouts, const char* core,
                                     const char* device_name, bool joypad, const char* extension);

// The one of a core that isn't running (CORE MANAGER's cards): its first
// system's. Its first row in the table, whatever the device, else its layout.
PadPictureChoice pad_picture_of_core(const PadPictureTable* table, const InputLayouts* layouts, const char* core);

// The row's name in `language` (a code: "es"; nullptr or "" none), else its
// plain name; "" if it has none.
const char* pad_picture_name(const PadPictureRow* row, const char* language);

// Where a RetroPad action is on the drawing (B: the bottom face button, L:
// the left shoulder...), and for a stick direction whether it's pushed left
// or up (*minus). InputMapControl::count: not a RetroPad button or stick.
InputMapControl pad_picture_control(InputAction action, bool* minus);

// The parts of a mouse drawing an action lights.
enum class PadPictureMousePart
{
    none,
    left,       // the left button
    right,      // the right button
    movement,   // the cursor's four directions
};

// Which part of the mouse drawing a router action is (mouse_left, mouse_right,
// cursor_*); none for anything else (the middle button and the wheel have no part yet).
PadPictureMousePart pad_picture_mouse_part(InputAction action);

// The sets the remapper builds hold InputMapControls: a mouse part rides on
// controls a mouse never has (pad_picture_control returns these for the mouse's
// actions) and the widget reads them back when it draws the mouse.
InputMapControl pad_picture_mouse_control(PadPictureMousePart part);

// pad_picture_control on what the core's device is drawn as: the pointer a
// console has besides its buttons is the DS's touch screen, and nothing on
// another pad's drawing (never the buttons a mouse's parts ride on).
InputMapControl pad_picture_control_on(PadPictureKind kind, InputAction action, bool* minus);
