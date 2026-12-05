#include "remapper.h"

#include "input_devices.h"
#include "remap_edit.h"

bool remapper_open(Remapper* remapper, const InputSystem* input, uint32_t controller, uint32_t port)
{
    if (controller >= input->controllers.size() || port >= INPUT_PORT_COUNT)
    {
        return false;
    }
    remapper->page = RemapperPage::menu;
    remapper->controller = controller;
    remapper->port = port;
    remapper->wizard = RemapWizard{};
    return true;
}

bool remapper_open_now(const Remapper* remapper)
{
    return remapper->page != RemapperPage::closed;
}

void remapper_close(Remapper* remapper, InputSystem* input)
{
    remap_wizard_close(&remapper->wizard, input);
    remapper->dirty = remapper->dirty || remapper->wizard.changed;
    remapper->wizard.changed = false;
    remapper->page = RemapperPage::closed;
}

void remapper_set_controls(Remapper* remapper, const std::vector<InputAction>& actions, const std::vector<std::string>& labels)
{
    remapper->actions = actions;
    remapper->labels = labels;
}

static void start_wizard(Remapper* remapper, InputSystem* input, bool intro, uint64_t now_ms)
{
    if (remap_wizard_open(&remapper->wizard, input, remapper->controller, remapper->port, remapper->actions,
                          remapper->labels, intro, now_ms))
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
