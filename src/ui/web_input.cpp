#include "web_input.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "input_devices.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_HOLD_RING

static const char* const MAPPING = "input:mapping";
static const char* const HOTKEY_MODE = "input:hotkey_mode";
static constexpr int32_t ROWS = static_cast<int32_t>(INPUT_SOURCES_PER_ACTION);   // a button's number: action * ROWS + row

struct BindingRange
{
    InputAction first;
    InputAction last;
};

static BindingRange range_of(const char* page)
{
    if (std::strcmp(page, WEB_PAGE_INPUT_HOTKEYS) == 0)
    {
        return BindingRange{InputAction::hotkey_enable, InputAction::hotkey_touch_controls};
    }
    return BindingRange{InputAction::ui_up, InputAction::ui_reset};
}

static const InputDevice* device_of(const InputSystem* input, uint32_t controller)
{
    return input_devices_find_const(&input->devices, input->controllers[controller].device_id);
}

// A controller by its number and its device: the numbers move when one goes.
static std::string controller_id(const InputSystem* input, uint32_t controller)
{
    return std::to_string(controller) + "/" + std::to_string(input->controllers[controller].device_id);
}

static bool controller_from(const InputSystem* input, const char* id, uint32_t* controller)
{
    unsigned number = 0;
    *controller = std::sscanf(id, "%u/", &number) == 1 ? number : UINT32_MAX;
    return *controller < input->controllers.size() && controller_id(input, *controller) == id;
}

// --- INTERFACE and HOTKEYS --------------------------------------------------------

// (The ring of what is held is a glyph of piccolo's font: the page hasn't got it.)
static std::string action_name(const Localization* strings, uint32_t index)
{
    char own[160] = {};
    std::string name = input_window_action_title(strings, index, own, sizeof(own));
    size_t ring = std::strlen(PIXEL_FONT_UTF8_HOLD_RING);
    return name.compare(0, ring, PIXEL_FONT_UTF8_HOLD_RING) == 0 ? name.substr(ring + 1) : name;
}

static std::string waiting_text(const WebInputView* view, const InputDevice* device)
{
    char text[100] = {};
    bool keyboard = device != nullptr && device->kind == InputDeviceKind::keyboard;
    uint64_t left = bind_capture_seconds_left(view->capture, view->state->now_ms);
    std::snprintf(text, sizeof(text), piccolo_text(view->state->strings, keyboard ? Str::input_press_key : Str::input_press_button),
                  static_cast<int>(left));
    return text;
}

static void bind_button(WebPageRow* row, const char* key, const char* label, const char* help, const char* controller,
                        uint32_t action, uint32_t source, bool enabled)
{
    WebPageButton* button = web_page_button(row, key, label, help);
    button->a = static_cast<int32_t>(action) * ROWS + static_cast<int32_t>(source);
    button->text = controller;
    button->enabled = enabled;
    button->canvas = std::strcmp(key, "input:set") == 0;
}

static void action_rows(const WebInputView* view, WebPageSection* section, uint32_t controller, const InputBindingSet* defaults,
                        InputAction action)
{
    const InputWindowState* state = view->state;
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    const InputDevice* device = device_of(input, controller);
    const InputLayout* layout = input_window_layout(input, state->layouts, device);
    const InputProfile* profile = input_profile(input, input_controller_profile_id(input, controller).c_str());
    uint32_t index = static_cast<uint32_t>(action);
    const InputSource* sources = input->controllers[controller].bindings.sources[index];
    bool waiting = view->capture->active && bind_capture_action(view->capture) == action &&
                   view->window->capture_controller == controller;
    uint32_t count = input_sources_count(sources);
    uint32_t rows = bind_capture_rows(view->capture, waiting, count);
    bool usable = !view->capture->active && device != nullptr && device->connected;
    std::string id = controller_id(input, controller);
    for (uint32_t r = 0; r < rows; r++)
    {
        std::string key = "bind:" + std::to_string(index) + ":" + std::to_string(r);
        WebPageRow* row = web_page_row(section, WebRowType::info, key.c_str(), r == 0 ? action_name(strings, index).c_str() : "", "");
        if (waiting && view->capture->row == r)
        {
            row->value = waiting_text(view, device);
        }
        else if (r < count)
        {
            char label[96] = {};
            input_window_source_label(state->sdl, device, layout, profile, sources[r], label, sizeof(label));
            char before[64] = {};   // "LEFT SHIFT + "
            input_window_modifier_label(state->sdl, device, layout, profile, &input->controllers[controller].bindings, action,
                                        sources[r], before, sizeof(before));
            row->value = std::string(before) + label;
        }
        else
        {
            row->value = piccolo_text(strings, Str::input_none);
        }
        InputAction clash = input_binding_conflict_with(&input->controllers[controller].bindings, action);
        if (r == 0 && clash != InputAction::count)
        {
            char also[200] = {};
            std::snprintf(also, sizeof(also), piccolo_text(strings, Str::input_conflict_also),
                          action_name(strings, static_cast<uint32_t>(clash)).c_str());
            row->note = also;
        }
        if (r == 0 && !input_sources_same(sources, defaults->sources[index]))
        {
            bind_button(row, "input:reset", piccolo_text(strings, Str::input_reset), "", id.c_str(), index, 0, !view->capture->active);
        }
        if (r == 0 && count > 0 && count < INPUT_SOURCES_PER_ACTION)
        {
            bind_button(row, "input:set", "+", piccolo_text(strings, Str::input_add_help), id.c_str(), index, count, usable);
        }
        bind_button(row, "input:set", piccolo_text(strings, Str::input_set), "", id.c_str(), index, r < count ? r : count, usable);
        if (r < count)
        {
            bind_button(row, "input:clear", piccolo_text(strings, Str::input_clear), "", id.c_str(), index, r, usable);
        }
    }
}

// An action of the whole page: `argument` says of which controller.
static WebPageRow* whole_row(WebPageSection* section, const char* key, const char* label, const char* help, const char* id)
{
    WebPageRow* row = web_page_row(section, WebRowType::action, key, label, help);
    row->argument = id;
    return row;
}

static void bindings_page(const WebInputView* view, WebPage* page)
{
    const InputWindowState* state = view->state;
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    if (input->controllers.empty())
    {
        return;
    }
    uint32_t controller = input_window_mapped_controller(view->window, input);
    std::string id = controller_id(input, controller);
    WebPageSection* top = web_page_section(page, "mapping", "");
    WebPageRow* mapping = web_page_row(top, WebRowType::choice, MAPPING, piccolo_text(strings, Str::input_mapping), "");
    mapping->value = id;
    mapping->enabled = !view->capture->active;
    for (uint32_t c = 0; c < input->controllers.size(); c++)
    {
        const InputDevice* candidate = device_of(input, c);
        if (candidate != nullptr && input_devices_ignored(candidate))
        {
            continue;   // ignored devices aren't mapped
        }
        char label[200] = {};
        input_window_controller_title(state, c, label, sizeof(label));
        mapping->options.push_back(WebPageOption{controller_id(input, c), label});
    }
    const InputDevice* device = device_of(input, controller);
    BindingRange range = range_of(page->id.c_str());
    // Not the keyboard's: its hotkeys work by themselves in the game.
    if (range.first == InputAction::hotkey_enable && (device == nullptr || device->kind != InputDeviceKind::keyboard))
    {
        WebPageRow* mode = web_page_row(top, WebRowType::choice, HOTKEY_MODE, piccolo_text(strings, Str::input_hotkey_mode),
                                        piccolo_text(strings, Str::input_hotkey_mode_help));
        mode->enabled = !view->capture->active;
        for (uint32_t m = 0; m < INPUT_WINDOW_HOTKEY_MODE_COUNT; m++)
        {
            InputHotkeyMode which = input_window_hotkey_mode_at(m);
            mode->options.push_back(WebPageOption{std::to_string(m), input_window_hotkey_mode_label(strings, which)});
            mode->value = input->controllers[controller].hotkey_mode == which ? std::to_string(m) : mode->value;
        }
    }
    if (view->capture->active)
    {
        whole_row(top, "input:cancel", piccolo_text(strings, Str::input_cancel_binding),
                  piccolo_text(strings, Str::input_cancel_binding_help), id.c_str());
    }
    else
    {
        WebPageRow* all = whole_row(top, "input:bind_all", piccolo_text(strings, Str::input_bind_all),
                                    piccolo_text(strings, Str::input_bind_all_help), id.c_str());
        all->enabled = device != nullptr && device->connected;
        all->canvas = true;
        whole_row(top, "input:defaults", piccolo_text(strings, Str::input_defaults),
                  piccolo_text(strings, Str::input_defaults_help), id.c_str());
    }
    InputBindingSet defaults = {};
    input_window_controller_defaults(input, controller, &defaults);
    WebPageSection* rows = web_page_section(page, "bindings", page->label.c_str());
    for (uint32_t a = static_cast<uint32_t>(range.first); a <= static_cast<uint32_t>(range.last); a++)
    {
        if (input_window_action_listed(input, controller, static_cast<InputAction>(a)))
        {
            action_rows(view, rows, controller, &defaults, static_cast<InputAction>(a));
        }
    }
}

// --- DEVICES --------------------------------------------------------------------

static const Str IGNORE_LABELS[] = {Str::input_ignore_auto, Str::input_ignore_yes, Str::input_ignore_no};
static const InputIgnore IGNORE_VALUES[] = {InputIgnore::automatic, InputIgnore::yes, InputIgnore::no};

static std::string device_key(uint32_t device, const char* what)
{
    return "input_device:" + std::to_string(device) + ":" + what;
}

static void name_row(WebPageSection* section, const InputSystem* input, uint32_t controller, const char* label)
{
    std::string key = "input_name:" + controller_id(input, controller);
    WebPageRow* row = web_page_row(section, WebRowType::text, key.c_str(), label, "");
    row->value = input->controllers[controller].name;
    row->max = static_cast<int32_t>(INPUT_WINDOW_NAME_MAX) - 1;
}

static void gamepad_rows(const InputWindowState* state, WebPageSection* section, const InputDevice* device, uint32_t controller)
{
    const Localization* strings = state->strings;
    const InputController* pad = &state->input->controllers[controller];
    name_row(section, state->input, controller, piccolo_text(strings, Str::input_name));
    WebPageRow* deadzone = web_page_row(section, WebRowType::integer, device_key(device->id, "deadzone").c_str(),
                                        piccolo_text(strings, Str::input_deadzone), piccolo_text(strings, Str::input_deadzone_help));
    deadzone->max = 50;
    deadzone->value = std::to_string(static_cast<int32_t>(pad->deadzone * 100.0f + 0.5f));
    deadzone->shown = deadzone->value + "%";
    WebPageRow* ignore = web_page_row(section, WebRowType::choice, device_key(device->id, "ignore").c_str(),
                                      piccolo_text(strings, Str::input_ignore), piccolo_text(strings, Str::input_ignore_help));
    for (uint32_t i = 0; i < 3; i++)
    {
        ignore->options.push_back(WebPageOption{std::to_string(i), piccolo_text(strings, IGNORE_LABELS[i])});
        ignore->value = device->ignore == IGNORE_VALUES[i] ? std::to_string(i) : ignore->value;
    }
    for (uint32_t e = 0; e < INPUT_WINDOW_EXTRA_BUTTONS; e++)
    {
        InputWindowExtraButton extra;
        if (!input_window_extra_button(state, controller, e, &extra))
        {
            continue;
        }
        std::string key = "input_extra:" + std::to_string(e) + ":" + controller_id(state->input, controller);
        WebPageRow* row = web_page_row(section, WebRowType::text, key.c_str(), extra.own,
                                       piccolo_text(strings, Str::input_extra_names_help));
        row->value = extra.given;
        row->max = static_cast<int32_t>(INPUT_WINDOW_LABEL_MAX) - 1;
    }
    uint32_t joystick = input_sdl_joystick_of(state->sdl, device->id);
    if (joystick != 0)
    {
        WebPageRow* map = web_page_row(section, WebRowType::action, device_key(device->id, "map").c_str(),
                                       piccolo_text(strings, Str::input_map), "");
        map->a = static_cast<int32_t>(joystick);
        map->native = true;
    }
}

static void keyboard_rows(const InputWindowState* state, WebPageSection* section, const InputDevice* device, uint32_t first)
{
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    uint32_t number = 0;
    for (uint32_t c = 0; c < input->controllers.size(); c++)
    {
        if (input->controllers[c].device_id != device->id)
        {
            continue;
        }
        number++;
        std::string player = std::string(piccolo_text(strings, Str::input_player)) + " " + std::to_string(number);
        name_row(section, input, c, player.c_str());
        if (c != first)
        {
            WebPageRow* remove = web_page_row(section, WebRowType::action, ("input_remove:" + controller_id(input, c)).c_str(),
                                              piccolo_text(strings, Str::input_remove_part), player.c_str());
            remove->argument = controller_id(input, c);
            remove->enabled = !input->capture.active;   // (the numbers move under a SET)
        }
    }
    web_page_row(section, WebRowType::action, device_key(device->id, "split").c_str(), piccolo_text(strings, Str::input_add_part),
                 piccolo_text(strings, Str::input_add_part_help))->enabled = !input->capture.active;
}

static void device_section(const InputWindowState* state, WebPage* page, const InputDevice* device)
{
    const Localization* strings = state->strings;
    std::string id = "device_" + std::to_string(device->id);
    WebPageSection* section = web_page_section(page, id.c_str(), input_devices_label(&state->input->devices, device->id).c_str());
    if (!device->connected || input_devices_ignored(device))
    {
        section->note = piccolo_text(strings, !device->connected                   ? Str::input_device_disconnected
                                              : device->ignore == InputIgnore::yes ? Str::input_device_ignored
                                                                                   : Str::input_device_ignored_auto);
    }
    int32_t first = input_first_controller(state->input, device->id);
    if (first >= 0 && device->kind == InputDeviceKind::gamepad)
    {
        gamepad_rows(state, section, device, static_cast<uint32_t>(first));
    }
    else if (first >= 0 && device->kind == InputDeviceKind::keyboard)
    {
        keyboard_rows(state, section, device, static_cast<uint32_t>(first));
    }
}

static void devices_page(const InputWindowState* state, WebPage* page)
{
    const Localization* strings = state->strings;
    const std::vector<uint32_t>* unmapped = &state->sdl->unmapped;
    WebPageSection* to_map = unmapped->empty() ? nullptr
                                               : web_page_section(page, "unmapped", piccolo_text(strings, Str::input_map_unmapped));
    for (size_t u = 0; u < unmapped->size(); u++)
    {
        std::string key = "input_map:" + std::to_string((*unmapped)[u]);
        std::string label = input_sdl_joystick_name((*unmapped)[u]) + " \xC2\xB7 " + piccolo_text(strings, Str::input_map);
        WebPageRow* map = web_page_row(to_map, WebRowType::action, key.c_str(), label.c_str(), "");
        map->a = static_cast<int32_t>((*unmapped)[u]);
        map->native = true;
    }
    // Those in use, then the ignored and the ones not connected now.
    for (int pass = 0; pass < 2; pass++)
    {
        for (size_t d = 0; d < state->input->devices.devices.size(); d++)
        {
            const InputDevice* device = &state->input->devices.devices[d];
            if ((device->connected && !input_devices_ignored(device)) == (pass == 0))
            {
                device_section(state, page, device);
            }
        }
    }
}

// --- All of them ------------------------------------------------------------------

void web_input_pages(const WebInputView* view, std::vector<WebPage>* pages)
{
    static const char* const IDS[] = {WEB_PAGE_INPUT_INTERFACE, WEB_PAGE_INPUT_HOTKEYS, WEB_PAGE_INPUT_DEVICES};
    static const Str LABELS[] = {Str::input_section_interface, Str::input_section_hotkeys, Str::input_tab_devices};
    for (uint32_t i = 0; i < 3; i++)
    {
        WebPage* page = web_page_add(pages, IDS[i], piccolo_text(view->state->strings, LABELS[i]));
        page->parent = "input";
        if (std::strcmp(view->page, IDS[i]) != 0)
        {
            continue;
        }
        if (i == 2)
        {
            devices_page(view->state, page);
        }
        else
        {
            bindings_page(view, page);
        }
    }
}

// "input_device:3:deadzone" -> the device 3's controller; `what`: "deadzone".
static int32_t device_row(const InputSystem* input, const char* key, uint32_t* device, const char** what)
{
    unsigned id = 0;
    int length = 0;
    if (std::sscanf(key, "input_device:%u:%n", &id, &length) != 1 || length == 0)
    {
        return -1;
    }
    *device = id;
    *what = key + length;
    return input_first_controller(input, id);
}

static void set_device(const InputSystem* input, const char* key, const char* text, InputWindowAction* action)
{
    uint32_t device = 0;
    const char* what = "";
    int32_t first = device_row(input, key, &device, &what);
    int value = 0;
    char after = '\0';
    if (first < 0 || std::sscanf(text, "%d%c", &value, &after) != 1)
    {
        return;
    }
    if (std::strcmp(what, "deadzone") == 0 && value >= 0 && value <= 50)
    {
        action->press = InputWindowPress::deadzone;
        action->controller = static_cast<uint32_t>(first);
        action->deadzone = static_cast<float>(value) / 100.0f;
    }
    else if (std::strcmp(what, "ignore") == 0 && value >= 0 && value < 3)
    {
        action->press = InputWindowPress::ignore;
        action->device_id = device;
        action->ignore = IGNORE_VALUES[value];
    }
}

static void set_extra(const InputWindowState* state, const char* key, const char* text, InputWindowAction* action)
{
    unsigned e = 0;
    int length = 0;
    uint32_t controller = 0;
    InputWindowExtraButton extra;
    if (std::sscanf(key, "input_extra:%u:%n", &e, &length) == 1 && length > 0 && e < INPUT_WINDOW_EXTRA_BUTTONS &&
        controller_from(state->input, key + length, &controller) && input_window_extra_button(state, controller, e, &extra))
    {
        action->button_label = true;
        action->label_controller = controller;
        action->label_button = extra.button;
        std::snprintf(action->label, sizeof(action->label), "%s", text);
    }
}

bool web_input_set(const WebInputView* view, const std::vector<WebPage>* pages, const char* key, const char* text,
                   InputWindowAction* action)
{
    if (std::strncmp(key, "input", 5) != 0)
    {
        return false;
    }
    const WebPageRow* row = web_page_find_row(pages, key);
    if (row == nullptr)
    {
        return false;   // (INPUT's settings start like that too)
    }
    const InputSystem* input = view->state->input;
    uint32_t controller = 0;
    if (std::strcmp(key, MAPPING) == 0)
    {
        if (web_page_offers(row, text) && controller_from(input, text, &controller))
        {
            view->window->mapping = controller;
            view->window->mapping_picked = true;
        }
    }
    else if (std::strcmp(key, HOTKEY_MODE) == 0)
    {
        if (web_page_offers(row, text))
        {
            action->press = InputWindowPress::hotkey_mode;
            action->controller = input_window_mapped_controller(view->window, input);
            action->hotkey_mode = input_window_hotkey_mode_at(static_cast<uint32_t>(std::strtoul(text, nullptr, 10)));
        }
    }
    else if (std::strncmp(key, "input_name:", 11) == 0)
    {
        if (text[0] != '\0' && controller_from(input, key + 11, &controller))
        {
            action->rename = true;
            action->rename_controller = controller;
            std::snprintf(action->name, sizeof(action->name), "%s", text);
        }
    }
    else
    {
        set_device(input, key, text, action);
        set_extra(view->state, key, text, action);
    }
    return true;
}

// SET, +, CLEAR, RESET: a row's buttons. BIND ALL, DEFAULTS, CANCEL: the page's.
static void run_binding(const WebInputView* view, const char* key, int32_t argument, uint32_t controller, InputWindowAction* action)
{
    BindingRange range = range_of(view->page);
    action->controller = controller;
    action->input_action = range.first;
    action->last = range.last;
    if (std::strcmp(key, "input:cancel") == 0)
    {
        action->press = InputWindowPress::cancel;
        return;
    }
    const InputDevice* device = device_of(view->state->input, controller);
    if (view->capture->active)
    {
        return;
    }
    if (std::strcmp(key, "input:defaults") == 0)
    {
        action->press = InputWindowPress::defaults;
        return;
    }
    bool connected = device != nullptr && device->connected;
    if (std::strcmp(key, "input:bind_all") == 0)
    {
        action->press = connected ? InputWindowPress::bind_all : InputWindowPress::none;
        return;
    }
    if (argument < static_cast<int32_t>(range.first) * ROWS || argument >= (static_cast<int32_t>(range.last) + 1) * ROWS)
    {
        return;
    }
    action->input_action = static_cast<InputAction>(argument / ROWS);
    action->row = static_cast<uint32_t>(argument % ROWS);
    if (std::strcmp(key, "input:reset") == 0)
    {
        action->press = InputWindowPress::reset;
    }
    else if (std::strcmp(key, "input:set") == 0 && connected)
    {
        action->press = InputWindowPress::set;
    }
    else if (std::strcmp(key, "input:clear") == 0 && connected)
    {
        action->press = InputWindowPress::clear;
    }
}

bool web_input_run(const WebInputView* view, const std::vector<WebPage>* pages, const char* key, int32_t argument,
                   const char* text, InputWindowAction* action)
{
    const InputSystem* input = view->state->input;
    uint32_t controller = 0;
    if (std::strncmp(key, "input:", 6) == 0)
    {
        bool bindings = std::strcmp(view->page, WEB_PAGE_INPUT_INTERFACE) == 0 || std::strcmp(view->page, WEB_PAGE_INPUT_HOTKEYS) == 0;
        if (bindings && controller_from(input, text, &controller))
        {
            run_binding(view, key, argument, controller, action);
        }
        return true;
    }
    if (std::strncmp(key, "input_", 6) != 0)
    {
        return false;
    }
    const WebPageRow* row = web_page_find_row(pages, key);
    if (row == nullptr)
    {
        return false;
    }
    uint32_t device = 0;
    const char* what = "";
    device_row(input, key, &device, &what);
    if (std::strncmp(key, "input_map:", 10) == 0 || std::strcmp(what, "map") == 0)
    {
        action->press = InputWindowPress::map;
        action->joystick = static_cast<uint32_t>(row->a);
    }
    else if (std::strcmp(what, "split") == 0)
    {
        action->press = InputWindowPress::add_player;
        action->device_id = device;
    }
    else if (std::strncmp(key, "input_remove:", 13) == 0 && controller_from(input, text, &controller))
    {
        action->press = InputWindowPress::remove_player;
        action->controller = controller;
    }
    return true;
}
