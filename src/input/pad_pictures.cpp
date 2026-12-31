#include "pad_pictures.h"

#include <cctype>
#include <cstring>

#include "host_fs.h"
#include "host_log.h"
#include "settings_file.h"

// The rows built in (the file's contents, docs/pad-pictures.md): first match
// wins. Confirmed rows first, then the safe defaults still "to try". Used only
// when layouts/pad_pictures.cfg can't be read.
struct BuiltinRow
{
    const char* core;
    const char* device;
    const char* layout;
    PadPictureKind kind;
};

static const BuiltinRow BUILTIN_ROWS[] = {
    {"snes9x", "SNES Joypad", "Nintendo/snes", PadPictureKind::pad},
    {"snes9x", "SNES Mouse", "", PadPictureKind::mouse},
    {"fceumm", "", "Nintendo/nes", PadPictureKind::pad},
    {"nestopia", "", "Nintendo/nes", PadPictureKind::pad},
    {"mesen", "", "Nintendo/nes", PadPictureKind::pad},
    {"gambatte", "", "Nintendo/gameboy", PadPictureKind::pad},
    {"sameboy", "", "Nintendo/gameboy", PadPictureKind::pad},
    {"genesis plus gx", "MD Joypad 6 Button", "Sega/genesis6", PadPictureKind::pad},
    {"genesis plus gx wide", "MD Joypad 6 Button", "Sega/genesis6", PadPictureKind::pad},
    {"genesis plus gx", "MD Joypad 3 Button", "Sega/genesis3", PadPictureKind::pad},
    {"genesis plus gx wide", "MD Joypad 3 Button", "Sega/genesis3", PadPictureKind::pad},
    {"melondsds", "", "", PadPictureKind::ds},
    {"melonds", "", "", PadPictureKind::ds},
    {"desmume", "", "", PadPictureKind::ds},
    {"dosbox_pure", "Gravis Gamepad (4 Buttons)", "PC/gravis", PadPictureKind::pad},
    {"geardox", "PC Joystick", "PC/gravis", PadPictureKind::pad},
};

static char lower_char(char c)
{
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

static bool same_text(const char* a, const char* b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++)
    {
        if (lower_char(*a) != lower_char(*b))
        {
            return false;
        }
    }
    return *a == *b;
}

size_t pad_picture_table_parse(PadPictureTable* table, const char* text, size_t size, const char* source_name)
{
    SettingsFile file = {};
    settings_file_parse(&file, text, size, source_name);
    PadPictureTable parsed;
    for (size_t s = 0; s < file.sections.size(); s++)
    {
        const SettingsFileSection* section = &file.sections[s];
        if (section->name.empty())
        {
            continue;
        }
        PadPictureRow row;
        for (size_t e = 0; e < section->entries.size(); e++)
        {
            const SettingsFileEntry* entry = &section->entries[e];
            if (entry->key == "core")
            {
                row.core = entry->value;
            }
            else if (entry->key == "device")
            {
                row.device = entry->value;
            }
            else if (entry->key == "picture")
            {
                const char* kind = entry->value.c_str();
                row.kind = same_text(kind, "mouse") ? PadPictureKind::mouse
                           : same_text(kind, "ds")  ? PadPictureKind::ds
                                                    : PadPictureKind::pad;
            }
            else if (entry->key == "layout")
            {
                row.layout = entry->value;
            }
            else
            {
                text_by_language_read(&row.name, "name", entry);
            }
        }
        if (row.layout.empty() && row.kind == PadPictureKind::pad)
        {
            host_log(LogLevel::warning, "%s: [%s] has no layout, skipped", source_name, section->name.c_str());
            continue;
        }
        parsed.rows.push_back(row);
    }
    table->rows = parsed.rows;
    return table->rows.size();
}

bool pad_picture_table_load(PadPictureTable* table, const char* path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path, &data, &size))
    {
        return false;
    }
    PadPictureTable parsed;
    size_t rows = pad_picture_table_parse(&parsed, reinterpret_cast<const char*>(data), size, path);
    delete[] data;
    if (rows == 0)
    {
        return false;
    }
    *table = parsed;
    return true;
}

void pad_picture_table_builtin(PadPictureTable* table)
{
    table->rows.clear();
    for (size_t i = 0; i < sizeof(BUILTIN_ROWS) / sizeof(BUILTIN_ROWS[0]); i++)
    {
        PadPictureRow row;
        row.core = BUILTIN_ROWS[i].core;
        row.device = BUILTIN_ROWS[i].device;
        row.layout = BUILTIN_ROWS[i].layout;
        row.kind = BUILTIN_ROWS[i].kind;
        table->rows.push_back(row);
    }
}

// The cores repo names every link cable build <base>_link (melondsds_link, mgba_link...): the
// base core's name, or "" when the core isn't one.
static std::string link_base_core(const char* core)
{
    static const char SUFFIX[] = "_link";
    size_t length = std::strlen(core);
    size_t suffix = sizeof(SUFFIX) - 1;
    if (length <= suffix || !same_text(core + length - suffix, SUFFIX))
    {
        return std::string();
    }
    return std::string(core, length - suffix);
}

static const PadPictureRow* find_row(const PadPictureTable* table, const char* core, const char* device_name, bool joypad)
{
    for (size_t i = 0; i < table->rows.size(); i++)
    {
        const PadPictureRow* row = &table->rows[i];
        bool core_ok = row->core.empty() || input_same_core(row->core.c_str(), core);
        bool device_ok = row->device.empty() ? joypad : same_text(row->device.c_str(), device_name);
        if (core_ok && device_ok)
        {
            return row;
        }
    }
    return nullptr;
}

const PadPictureRow* pad_picture_find(const PadPictureTable* table, const char* core, const char* device_name, bool joypad)
{
    core = core != nullptr ? core : "";
    device_name = device_name != nullptr ? device_name : "";
    const PadPictureRow* row = find_row(table, core, device_name, joypad);
    std::string base = link_base_core(core);
    if (base.empty() || (row != nullptr && !row->core.empty()))
    {
        return row;
    }
    // A link build with no row of its own takes its base core's rows, ahead of the rows for any core.
    const PadPictureRow* base_row = find_row(table, base.c_str(), device_name, joypad);
    return base_row != nullptr ? base_row : row;
}

static PadPictureChoice choice_of_row(const PadPictureRow* row, const InputLayouts* layouts)
{
    PadPictureChoice choice;
    choice.kind = row->kind;
    choice.layout = input_layouts_find(layouts, row->layout.c_str());
    choice.row = row;
    return choice;
}

PadPictureChoice pad_picture_of_game(const PadPictureTable* table, const InputLayouts* layouts, const char* core,
                                     const char* device_name, bool joypad, const char* extension)
{
    const PadPictureRow* row = pad_picture_find(table, core, device_name, joypad);
    const InputLayout* console = joypad ? input_layouts_picture_for(layouts, extension, nullptr) : nullptr;
    if (row != nullptr && (console == nullptr || row->layout == console->id))
    {
        return choice_of_row(row, layouts);   // (the same drawing: the row's name for it)
    }
    PadPictureChoice choice;
    choice.layout = console;
    if (choice.layout == nullptr && joypad)
    {
        choice.layout = input_layouts_for_controller(layouts, device_name);
    }
    if (choice.layout == nullptr && joypad)
    {
        choice.layout = input_layouts_for_extension(layouts, extension);
    }
    if (choice.layout == nullptr && joypad)
    {
        choice.layout = input_layouts_picture_for(layouts, nullptr, core);
    }
    if (choice.layout == nullptr && joypad)
    {
        choice.layout = input_layouts_for_core(layouts, core);
    }
    return choice;
}

PadPictureChoice pad_picture_of_core(const PadPictureTable* table, const InputLayouts* layouts, const char* core)
{
    for (size_t i = 0; i < table->rows.size(); i++)
    {
        if (!table->rows[i].core.empty() && input_same_core(table->rows[i].core.c_str(), core))
        {
            return choice_of_row(&table->rows[i], layouts);
        }
    }
    PadPictureChoice choice;
    choice.layout = input_layouts_picture_for(layouts, nullptr, core);
    if (choice.layout == nullptr)
    {
        choice.layout = input_layouts_for_core(layouts, core);
    }
    return choice;
}

InputMapControl pad_picture_control(InputAction action, bool* minus)
{
    *minus = false;
    switch (action)
    {
        case InputAction::pad_b:            return InputMapControl::south;
        case InputAction::pad_a:            return InputMapControl::east;
        case InputAction::pad_y:            return InputMapControl::west;
        case InputAction::pad_x:            return InputMapControl::north;
        case InputAction::pad_up:           return InputMapControl::dpad_up;
        case InputAction::pad_down:         return InputMapControl::dpad_down;
        case InputAction::pad_left:         return InputMapControl::dpad_left;
        case InputAction::pad_right:        return InputMapControl::dpad_right;
        case InputAction::pad_l:            return InputMapControl::left_shoulder;
        case InputAction::pad_r:            return InputMapControl::right_shoulder;
        case InputAction::pad_l2:           return InputMapControl::left_trigger;
        case InputAction::pad_r2:           return InputMapControl::right_trigger;
        case InputAction::pad_l3:           return InputMapControl::left_stick;
        case InputAction::pad_r3:           return InputMapControl::right_stick;
        case InputAction::pad_select:       return InputMapControl::back;
        case InputAction::pad_start:        return InputMapControl::start;
        case InputAction::pad_left_x_plus:  return InputMapControl::left_x;
        case InputAction::pad_left_y_plus:  return InputMapControl::left_y;
        case InputAction::pad_right_x_plus: return InputMapControl::right_x;
        case InputAction::pad_right_y_plus: return InputMapControl::right_y;
        case InputAction::pad_left_x_minus:
            *minus = true;
            return InputMapControl::left_x;
        case InputAction::pad_left_y_minus:
            *minus = true;
            return InputMapControl::left_y;
        case InputAction::pad_right_x_minus:
            *minus = true;
            return InputMapControl::right_x;
        case InputAction::pad_right_y_minus:
            *minus = true;
            return InputMapControl::right_y;
        default:
            return pad_picture_mouse_control(pad_picture_mouse_part(action));
    }
}

PadPictureMousePart pad_picture_mouse_part(InputAction action)
{
    switch (action)
    {
        case InputAction::mouse_left:   return PadPictureMousePart::left;
        case InputAction::mouse_right:  return PadPictureMousePart::right;
        case InputAction::cursor_up:
        case InputAction::cursor_down:
        case InputAction::cursor_left:
        case InputAction::cursor_right: return PadPictureMousePart::movement;
        default:                        return PadPictureMousePart::none;
    }
}

InputMapControl pad_picture_mouse_control(PadPictureMousePart part)
{
    switch (part)
    {
        case PadPictureMousePart::left:     return InputMapControl::south;
        case PadPictureMousePart::right:    return InputMapControl::east;
        case PadPictureMousePart::movement: return InputMapControl::dpad_up;
        default:                            return InputMapControl::count;
    }
}

InputMapControl pad_picture_control_on(PadPictureKind kind, InputAction action, bool* minus)
{
    PadPictureMousePart part = pad_picture_mouse_part(action);
    if (kind == PadPictureKind::mouse || part == PadPictureMousePart::none)
    {
        return pad_picture_control(action, minus);
    }
    *minus = false;
    // (R2 lights the DS's touch screen: pad_picture.cpp.)
    return kind == PadPictureKind::ds && part != PadPictureMousePart::right ? InputMapControl::right_trigger : InputMapControl::count;
}
