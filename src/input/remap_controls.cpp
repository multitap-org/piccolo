#include "remap_controls.h"

#include "piccolo_text.h"

// RetroPad button names when the core gives none (RETRO_DEVICE_ID_JOYPAD order).
static const Str PAD_NAMES[INPUT_PAD_BUTTON_COUNT] = {
    Str::input_action_pad_b, Str::input_action_pad_y, Str::input_action_pad_select, Str::input_action_pad_start,
    Str::input_action_pad_up, Str::input_action_pad_down, Str::input_action_pad_left, Str::input_action_pad_right,
    Str::input_action_pad_a, Str::input_action_pad_x, Str::input_action_pad_l, Str::input_action_pad_r,
    Str::input_action_pad_l2, Str::input_action_pad_r2, Str::input_action_pad_l3, Str::input_action_pad_r3,
};

// The RetroPad's stick directions, from pad_left_x_plus on.
static const Str STICK_NAMES[8] = {
    Str::input_action_left_x_plus,  Str::input_action_left_x_minus,  Str::input_action_left_y_plus,
    Str::input_action_left_y_minus, Str::input_action_right_x_plus, Str::input_action_right_x_minus,
    Str::input_action_right_y_plus, Str::input_action_right_y_minus,
};

static void add(std::vector<RemapControl>* controls, InputAction action, const char* label)
{
    for (size_t i = 0; i < controls->size(); i++)
    {
        if ((*controls)[i].action == action)
        {
            return;   // each once (the first description names it)
        }
    }
    RemapControl control = {action, label};
    controls->push_back(control);
}

static void add_named(std::vector<RemapControl>* controls, InputAction action, const Localization* strings, Str name)
{
    add(controls, action, piccolo_text(strings, name));
}

// A cursor axis (a mouse's movement, a lightgun's or a pointer's aim) as two
// directions: X right / left, Y down / up, each "<description> <direction>".
static void add_axis(std::vector<RemapControl>* controls, bool x, const char* description, const Localization* strings)
{
    std::string base = description;
    add(controls, x ? InputAction::cursor_right : InputAction::cursor_down,
        (base + " " + piccolo_text(strings, x ? Str::input_action_pad_right : Str::input_action_pad_down)).c_str());
    add(controls, x ? InputAction::cursor_left : InputAction::cursor_up,
        (base + " " + piccolo_text(strings, x ? Str::input_action_pad_left : Str::input_action_pad_up)).c_str());
}

static void add_movement(std::vector<RemapControl>* controls, const Localization* strings)
{
    add_named(controls, InputAction::cursor_up, strings, Str::input_action_cursor_up);
    add_named(controls, InputAction::cursor_down, strings, Str::input_action_cursor_down);
    add_named(controls, InputAction::cursor_left, strings, Str::input_action_cursor_left);
    add_named(controls, InputAction::cursor_right, strings, Str::input_action_cursor_right);
}

// One descriptor of a cursor device (mouse, lightgun, pointer) as its controls.
static void add_cursor_part(std::vector<RemapControl>* controls, unsigned base, const LibretroInputDescriptor* descriptor,
                            const Localization* strings)
{
    const char* name = descriptor->description;
    unsigned id = descriptor->id;
    if (base == RETRO_DEVICE_MOUSE)
    {
        switch (id)
        {
            case RETRO_DEVICE_ID_MOUSE_X:         add_axis(controls, true, name, strings); break;
            case RETRO_DEVICE_ID_MOUSE_Y:         add_axis(controls, false, name, strings); break;
            case RETRO_DEVICE_ID_MOUSE_LEFT:      add(controls, InputAction::mouse_left, name); break;
            case RETRO_DEVICE_ID_MOUSE_RIGHT:     add(controls, InputAction::mouse_right, name); break;
            case RETRO_DEVICE_ID_MOUSE_MIDDLE:    add(controls, InputAction::mouse_middle, name); break;
            case RETRO_DEVICE_ID_MOUSE_WHEELUP:   add(controls, InputAction::mouse_wheel_up, name); break;
            case RETRO_DEVICE_ID_MOUSE_WHEELDOWN: add(controls, InputAction::mouse_wheel_down, name); break;
            default:                              break;   // (the horizontal wheel, buttons 4 and 5: no action for them)
        }
        return;
    }
    if (base == RETRO_DEVICE_LIGHTGUN)
    {
        switch (id)
        {
            case RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X:
            case RETRO_DEVICE_ID_LIGHTGUN_X:      add_axis(controls, true, name, strings); break;
            case RETRO_DEVICE_ID_LIGHTGUN_SCREEN_Y:
            case RETRO_DEVICE_ID_LIGHTGUN_Y:      add_axis(controls, false, name, strings); break;
            case RETRO_DEVICE_ID_LIGHTGUN_TRIGGER: add(controls, InputAction::mouse_left, name); break;
            case RETRO_DEVICE_ID_LIGHTGUN_RELOAD: add(controls, InputAction::gun_reload, name); break;
            case RETRO_DEVICE_ID_LIGHTGUN_AUX_A:  add(controls, InputAction::gun_aux_a, name); break;
            case RETRO_DEVICE_ID_LIGHTGUN_AUX_B:  add(controls, InputAction::gun_aux_b, name); break;
            case RETRO_DEVICE_ID_LIGHTGUN_AUX_C:  add(controls, InputAction::gun_aux_c, name); break;
            case RETRO_DEVICE_ID_LIGHTGUN_START:
            case RETRO_DEVICE_ID_LIGHTGUN_PAUSE:  add(controls, InputAction::gun_start, name); break;
            case RETRO_DEVICE_ID_LIGHTGUN_SELECT: add(controls, InputAction::gun_select, name); break;
            default:                              break;   // (off-screen state, the gun's d-pad: no action for them)
        }
        return;
    }
    switch (id)   // a pointer
    {
        case RETRO_DEVICE_ID_POINTER_X:       add_axis(controls, true, name, strings); break;
        case RETRO_DEVICE_ID_POINTER_Y:       add_axis(controls, false, name, strings); break;
        case RETRO_DEVICE_ID_POINTER_PRESSED: add(controls, InputAction::mouse_left, name); break;
        default:                              break;
    }
}

static bool cursor_device(unsigned base)
{
    return base == RETRO_DEVICE_MOUSE || base == RETRO_DEVICE_LIGHTGUN || base == RETRO_DEVICE_POINTER;
}

// The descriptors of this port's device (a joypad's: its buttons and analog sticks).
static bool matches(const LibretroInputDescriptor* descriptor, unsigned base, uint32_t port)
{
    unsigned device = descriptor->device & RETRO_DEVICE_MASK;
    if (descriptor->port != port)
    {
        return false;
    }
    return base == RETRO_DEVICE_JOYPAD ? device == RETRO_DEVICE_JOYPAD || device == RETRO_DEVICE_ANALOG : device == base;
}

bool remap_controls_described(const LibretroInputInfo* info, unsigned device, uint32_t port)
{
    unsigned base = device & RETRO_DEVICE_MASK;
    base = cursor_device(base) ? base : RETRO_DEVICE_JOYPAD;
    for (uint32_t d = 0; info != nullptr && d < info->descriptor_count; d++)
    {
        if (matches(&info->descriptors[d], base, port))
        {
            return true;
        }
    }
    return false;
}

bool remap_controls_mouse_plays(const LibretroInputInfo* info, unsigned device, uint32_t port)
{
    if (cursor_device(device & RETRO_DEVICE_MASK))
    {
        return true;
    }
    for (uint32_t d = 0; info != nullptr && d < info->descriptor_count; d++)
    {
        if (matches(&info->descriptors[d], RETRO_DEVICE_POINTER, port))
        {
            return true;
        }
    }
    return false;
}

// The joypad's parts by its descriptors (each button once, each stick axis as
// its two directions: libretro's +Y is down), and the pointer a console has
// besides its buttons (the DS's touch screen), described on the same port.
static void joypad_described(const LibretroInputInfo* info, uint32_t port, const Localization* strings,
                             std::vector<RemapControl>* controls)
{
    uint32_t first_stick = static_cast<uint32_t>(InputAction::pad_left_x_plus);
    for (uint32_t d = 0; d < info->descriptor_count; d++)
    {
        const LibretroInputDescriptor* descriptor = &info->descriptors[d];
        if (matches(descriptor, RETRO_DEVICE_POINTER, port))
        {
            add_cursor_part(controls, RETRO_DEVICE_POINTER, descriptor, strings);
            continue;
        }
        if (!matches(descriptor, RETRO_DEVICE_JOYPAD, port))
        {
            continue;
        }
        unsigned device = descriptor->device & RETRO_DEVICE_MASK;
        if (device == RETRO_DEVICE_JOYPAD && descriptor->id < INPUT_PAD_BUTTON_COUNT)
        {
            add(controls, static_cast<InputAction>(descriptor->id), descriptor->description);
        }
        else if (device == RETRO_DEVICE_ANALOG && descriptor->index <= RETRO_DEVICE_INDEX_ANALOG_RIGHT &&
                 descriptor->id <= RETRO_DEVICE_ID_ANALOG_Y)
        {
            bool x = descriptor->id == RETRO_DEVICE_ID_ANALOG_X;
            uint32_t plus = first_stick + descriptor->index * 4 + descriptor->id * 2;
            std::string base = descriptor->description;
            add(controls, static_cast<InputAction>(plus),
                (base + " " + piccolo_text(strings, x ? Str::input_action_pad_right : Str::input_action_pad_down)).c_str());
            add(controls, static_cast<InputAction>(plus + 1),
                (base + " " + piccolo_text(strings, x ? Str::input_action_pad_left : Str::input_action_pad_up)).c_str());
        }
    }
}

// What the device has when the core describes nothing; `walk`: REMAP ALL's
// shorter list (a mouse's movement, LEFT, RIGHT; a lightgun's aim, TRIGGER).
static void undescribed(unsigned base, bool walk, const Localization* strings, std::vector<RemapControl>* controls)
{
    if (base == RETRO_DEVICE_MOUSE)
    {
        add_movement(controls, strings);
        add_named(controls, InputAction::mouse_left, strings, Str::input_action_mouse_left);
        add_named(controls, InputAction::mouse_right, strings, Str::input_action_mouse_right);
        if (!walk)
        {
            add_named(controls, InputAction::mouse_middle, strings, Str::input_action_mouse_middle);
            add_named(controls, InputAction::mouse_wheel_up, strings, Str::input_action_mouse_wheel_up);
            add_named(controls, InputAction::mouse_wheel_down, strings, Str::input_action_mouse_wheel_down);
        }
        return;
    }
    if (base == RETRO_DEVICE_LIGHTGUN)
    {
        add_movement(controls, strings);
        add_named(controls, InputAction::mouse_left, strings, Str::input_action_mouse_left);
        if (!walk)
        {
            add_named(controls, InputAction::gun_reload, strings, Str::input_action_gun_reload);
            add_named(controls, InputAction::gun_aux_a, strings, Str::input_action_gun_aux_a);
            add_named(controls, InputAction::gun_aux_b, strings, Str::input_action_gun_aux_b);
            add_named(controls, InputAction::gun_aux_c, strings, Str::input_action_gun_aux_c);
            add_named(controls, InputAction::gun_start, strings, Str::input_action_gun_start);
            add_named(controls, InputAction::gun_select, strings, Str::input_action_gun_select);
        }
        return;
    }
    if (base == RETRO_DEVICE_POINTER)
    {
        add_movement(controls, strings);
        add_named(controls, InputAction::mouse_left, strings, Str::input_action_mouse_left);
        return;
    }
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        add_named(controls, static_cast<InputAction>(b), strings, PAD_NAMES[b]);
    }
    uint32_t first_stick = static_cast<uint32_t>(InputAction::pad_left_x_plus);
    for (uint32_t s = 0; s < 8; s++)
    {
        add_named(controls, static_cast<InputAction>(first_stick + s), strings, STICK_NAMES[s]);
    }
}

static void controls_for(const LibretroInputInfo* info, unsigned device, uint32_t port, const Localization* strings, bool walk,
                         std::vector<RemapControl>* controls)
{
    controls->clear();
    unsigned base = device & RETRO_DEVICE_MASK;
    base = cursor_device(base) ? base : RETRO_DEVICE_JOYPAD;
    if (!remap_controls_described(info, device, port))
    {
        undescribed(base, walk, strings, controls);
        return;
    }
    if (base == RETRO_DEVICE_JOYPAD)
    {
        joypad_described(info, port, strings, controls);
        return;
    }
    for (uint32_t d = 0; d < info->descriptor_count; d++)
    {
        if (matches(&info->descriptors[d], base, port))
        {
            add_cursor_part(controls, base, &info->descriptors[d], strings);
        }
    }
    if (controls->empty())
    {
        undescribed(base, walk, strings, controls);   // (it described only parts with no action)
    }
}

void remap_controls_list(const LibretroInputInfo* info, unsigned device, uint32_t port, const Localization* strings,
                         std::vector<RemapControl>* controls)
{
    controls_for(info, device, port, strings, false, controls);
}

void remap_controls_walk(const LibretroInputInfo* info, unsigned device, uint32_t port, const Localization* strings,
                         std::vector<RemapControl>* controls)
{
    controls_for(info, device, port, strings, true, controls);
}
