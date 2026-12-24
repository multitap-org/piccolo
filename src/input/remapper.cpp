#include "remapper.h"

#include "input_devices.h"
#include "remap_edit.h"
#include "touch_device.h"   // an on-screen pad has no remap

static RemapperPlace* place_of(Remapper* remapper, uint32_t controller, uint32_t port)
{
    for (size_t i = 0; i < remapper->places.size(); i++)
    {
        if (remapper->places[i].controller == controller && remapper->places[i].port == port)
        {
            return &remapper->places[i];
        }
    }
    return nullptr;
}

// Where it is now, kept for its controller and port (REMAP ALL: the menu).
static void keep_place(Remapper* remapper)
{
    RemapperPlace* place = place_of(remapper, remapper->controller, remapper->port);
    if (place == nullptr)
    {
        remapper->places.push_back(RemapperPlace{});
        place = &remapper->places.back();
    }
    place->controller = remapper->controller;
    place->port = remapper->port;
    place->device = remapper->device;
    place->page = remapper->page == RemapperPage::wizard ? RemapperPage::menu : remapper->page;
    place->edit_tab = remapper->edit_tab;
    place->focused = remapper->focused;
    place->draft = remapper->draft;
}

bool remapper_open(Remapper* remapper, const InputSystem* input, uint32_t controller, uint32_t port, unsigned device)
{
    if (controller >= input->controllers.size() || port >= INPUT_PORT_COUNT)
    {
        return false;
    }
    if (touch_device_screen_pad(input_devices_find_const(&input->devices, input->controllers[controller].device_id)))
    {
        return false;   // an on-screen pad: its layout editor, no remap (touch_device.h)
    }
    remapper->page = RemapperPage::menu;
    remapper->controller = controller;
    remapper->port = port;
    remapper->device = device;
    remapper->wizard = RemapWizard{};
    remapper->edit_tab = 0;
    remapper->select_tab = false;
    remapper->focused = RemapperItem::remap_all;
    remapper->draft = RemapperDraft{};
    remapper->restored = false;
    remapper->creator_list = false;
    const RemapperPlace* place = place_of(remapper, controller, port);
    if (place != nullptr && place->device == device)
    {
        remapper->page = place->page;
        remapper->edit_tab = place->edit_tab;
        remapper->select_tab = true;
        remapper->focused = place->focused;
        remapper->draft = place->draft;
        remapper->restored = true;
    }
    return true;
}

void remapper_forget_places(Remapper* remapper)
{
    remapper->places.clear();
}

void remapper_device_changed(Remapper* remapper, unsigned device)
{
    if (device == remapper->device)
    {
        return;
    }
    for (size_t i = 0; i < remapper->places.size(); i++)
    {
        if (remapper->places[i].controller == remapper->controller && remapper->places[i].port == remapper->port)
        {
            remapper->places.erase(remapper->places.begin() + static_cast<long>(i));
            break;
        }
    }
    remapper->device = device;
    remapper->draft = RemapperDraft{};
}

bool remapper_open_now(const Remapper* remapper)
{
    return remapper->page != RemapperPage::closed;
}

void remapper_close(Remapper* remapper, InputSystem* input)
{
    if (remapper->page != RemapperPage::closed)
    {
        keep_place(remapper);   // reopening goes back here
    }
    remap_wizard_close(&remapper->wizard, input);
    remapper->dirty = remapper->dirty || remapper->wizard.changed;
    remapper->wizard.changed = false;
    remapper->page = RemapperPage::closed;
}

void remapper_set_controls(Remapper* remapper, const std::vector<InputAction>* actions, const std::vector<std::string>* labels)
{
    remapper->actions = *actions;
    remapper->labels = *labels;
}

static void start_wizard(Remapper* remapper, InputSystem* input, bool intro, uint64_t now_ms)
{
    if (remap_wizard_open(&remapper->wizard, input, remapper->controller, remapper->port, &remapper->actions,
                          &remapper->labels, intro, now_ms))
    {
        remapper->page = RemapperPage::wizard;
    }
}

void remapper_choose(Remapper* remapper, InputSystem* input, RemapperItem item, uint64_t now_ms)
{
    if (remapper->page != RemapperPage::menu)
    {
        return;
    }
    remapper->creator_list = false;
    switch (item)
    {
        case RemapperItem::remap_all:
            start_wizard(remapper, input, true, now_ms);
            break;
        case RemapperItem::edit_mapping:
            remapper->page = RemapperPage::edit;
            break;
        case RemapperItem::combo_creator:
            remapper->page = RemapperPage::combo;
            break;
        case RemapperItem::macro_creator:
            remapper->page = RemapperPage::macro;
            break;
        case RemapperItem::count:
            break;
    }
}

void remapper_restart(Remapper* remapper, InputSystem* input, uint64_t now_ms)
{
    if (remapper->page == RemapperPage::menu)
    {
        start_wizard(remapper, input, false, now_ms);
    }
}

void remapper_reset_all(Remapper* remapper, InputSystem* input)
{
    if (remapper->page != RemapperPage::menu)
    {
        return;
    }
    remap_edit_reset_all(input, remapper->controller, remapper->port);
    remapper->dirty = true;
}

void remapper_back(Remapper* remapper, InputSystem* input)
{
    switch (remapper->page)
    {
        case RemapperPage::menu:
            remapper_close(remapper, input);   // PORT MANAGER (or the game) again
            break;
        case RemapperPage::wizard:
            remap_wizard_close(&remapper->wizard, input);
            remapper->page = RemapperPage::menu;
            break;
        case RemapperPage::edit:
        case RemapperPage::combo:
        case RemapperPage::macro:
            remapper->page = RemapperPage::menu;
            break;
        case RemapperPage::closed:
            break;
    }
}

bool remapper_game_scope(const Remapper* remapper, const InputSystem* input)
{
    return remap_edit_game_scope(input, remapper->controller, remapper->port);
}

void remapper_set_scope(Remapper* remapper, InputSystem* input, bool game)
{
    if (remap_edit_set_scope(input, remapper->controller, remapper->port, game))
    {
        remapper->dirty = true;
    }
}

uint32_t remapper_device_index(const uint32_t* ids, uint32_t count, uint32_t current)
{
    for (uint32_t i = 0; i < count; i++)
    {
        if (ids[i] == current)
        {
            return i;
        }
    }
    return count;
}

void remapper_update(Remapper* remapper, InputSystem* input, uint64_t now_ms, uint64_t close_ms)
{
    if (remapper->page == RemapperPage::closed)
    {
        return;
    }
    if (remapper->controller >= input->controllers.size() ||
        input_devices_find_const(&input->devices, input->controllers[remapper->controller].device_id) == nullptr)
    {
        remapper_close(remapper, input);   // the controller went away
        return;
    }
    if (remapper->page != RemapperPage::wizard)
    {
        return;
    }
    remap_wizard_update(&remapper->wizard, input, now_ms, close_ms);
    RemapWizard* wizard = &remapper->wizard;
    remapper->dirty = remapper->dirty || wizard->changed;
    wizard->changed = false;
    if (wizard->close_all)
    {
        remapper_close(remapper, input);
    }
    else if (wizard->finished || wizard->left)
    {
        remapper->page = RemapperPage::menu;   // no summary: EDIT MAPPING shows it
    }
}

RemapperEventRule remapper_controller_event(const Remapper* remapper, bool game_running, uint32_t controller)
{
    RemapperEventRule rule;
    if (remapper_open_now(remapper) && controller != remapper->controller)
    {
        rule.card = false;   // another controller is being mapped
        rule.may_open = false;
        return rule;
    }
    rule.may_open = !game_running && !remapper_open_now(remapper);
    return rule;
}

bool remapper_core_has(const InputSystem* input, bool macros)
{
    size_t total = macros ? input->macros.size() : input->combos.size();
    for (size_t k = 0; k < total; k++)
    {
        if ((macros ? input->macros[k].core : input->combos[k].core) == input->core_name)
        {
            return true;
        }
    }
    return false;
}
