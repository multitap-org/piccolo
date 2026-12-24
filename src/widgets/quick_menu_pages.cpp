// The QUICK MENU's sublists and lists: what opens, where BACK goes, and how
// PAIRING's follow the process (pairing.h). No GUI: tests/quick_menu_pages_test.cpp.

#include <cstring>

#include "quick_menu.h"

void quick_menu_open_picker(QuickMenu* menu, QuickMenuPicker picker, uint32_t index)
{
    menu->picker = picker;
    menu->picker_index = index;
    menu->page_changed = true;   // the list at its top, the focus on the current value
}

void quick_menu_close_picker(QuickMenu* menu)
{
    menu->back_to = menu->picker;
    menu->back_to_index = menu->picker_index;
    menu->picker = QuickMenuPicker::none;
    menu->page_changed = true;
}

QuickMenuSub quick_menu_sub_parent(const QuickMenu* menu)
{
    switch (menu->sub)
    {
    case QuickMenuSub::code:
    case QuickMenuSub::discover:
    case QuickMenuSub::device:
        return QuickMenuSub::pairing;
    case QuickMenuSub::typing:
    case QuickMenuSub::paired:
        return QuickMenuSub::discover;
    case QuickMenuSub::guest:
        return QuickMenuSub::invite;
    case QuickMenuSub::unsigned_build:
        return menu->ask_from;
    case QuickMenuSub::none:
    case QuickMenuSub::settings:
    case QuickMenuSub::shaders:
    case QuickMenuSub::pairing:
    case QuickMenuSub::invite:
    case QuickMenuSub::count:
        break;
    }
    return QuickMenuSub::none;
}

void quick_menu_open_sub(QuickMenu* menu, QuickMenuSub sub)
{
    menu->sub = sub;
    menu->sub_from = QuickMenuSub::none;
    menu->picker = QuickMenuPicker::none;
    menu->back_to = QuickMenuPicker::none;
    menu->page_changed = true;
}

bool quick_menu_has_back(const QuickMenu* menu)
{
    return menu->picker != QuickMenuPicker::none || menu->sub != QuickMenuSub::none;
}

bool quick_menu_back(QuickMenu* menu)
{
    if (menu->picker != QuickMenuPicker::none)
    {
        quick_menu_close_picker(menu);
        return true;
    }
    if (menu->sub == QuickMenuSub::none)
    {
        return false;   // tabs, not pages: BACK closes the panel
    }
    QuickMenuSub left = menu->sub;
    menu->pair_cancel = menu->pair_cancel || left == QuickMenuSub::typing || left == QuickMenuSub::paired;
    quick_menu_open_sub(menu, quick_menu_sub_parent(menu));
    menu->sub_from = left;
    menu->sub_from_index = menu->sub_index;
    return true;
}

bool quick_menu_pairing_up(const QuickMenu* menu)
{
    if (!menu->open || menu->page != QuickMenuPage::remote)
    {
        return false;
    }
    switch (menu->sub)
    {
    case QuickMenuSub::pairing:
    case QuickMenuSub::code:
    case QuickMenuSub::discover:
    case QuickMenuSub::typing:
    case QuickMenuSub::paired:
    case QuickMenuSub::device:
    case QuickMenuSub::unsigned_build:
        return true;
    default:
        return false;
    }
}

// The pages that show the process, not the devices.
static bool process_sub(const QuickMenu* menu)
{
    QuickMenuSub sub = menu->sub == QuickMenuSub::unsigned_build ? menu->ask_from : menu->sub;
    return sub == QuickMenuSub::code || sub == QuickMenuSub::discover || sub == QuickMenuSub::typing ||
           sub == QuickMenuSub::paired;
}

bool quick_menu_pair_process_up(const QuickMenu* menu)
{
    return quick_menu_pairing_up(menu) && process_sub(menu);
}

void quick_menu_follow_pairing(QuickMenu* menu, const PairWindow* window, const Pairing* pairing)
{
    if (!quick_menu_pair_process_up(menu) || menu->pair_cancel)   // (BACK's cancel comes first)
    {
        return;
    }
    QuickMenuSub shown = menu->sub == QuickMenuSub::unsigned_build ? menu->ask_from : menu->sub;
    QuickMenuSub wanted = QuickMenuSub::pairing;   // it ended, or PAIR's own window took it
    if (window->panel && window->mode == PairMode::code)
    {
        wanted = QuickMenuSub::code;
    }
    else if (window->panel)
    {
        wanted = pairing->try_.step == NetPairStep::list   ? QuickMenuSub::discover
                 : pairing->try_.step == NetPairStep::done ? QuickMenuSub::paired
                                                           : QuickMenuSub::typing;
    }
    if (wanted != shown)
    {
        quick_menu_open_sub(menu, wanted);
        menu->sub_from = quick_menu_sub_parent(menu) == shown ? QuickMenuSub::none : shown;
    }
}

void quick_menu_type_digit(PairWindow* window, uint32_t digit)
{
    size_t length = std::strlen(window->typed);
    if (length < NET_PAIR_CODE_DIGITS && digit <= 9)
    {
        window->typed[length] = static_cast<char>('0' + digit);
        window->typed[length + 1] = '\0';
    }
}

void quick_menu_type_delete(PairWindow* window)
{
    size_t length = std::strlen(window->typed);
    if (length > 0)
    {
        window->typed[length - 1] = '\0';
    }
}

bool quick_menu_window_style(bool phone_ui, bool console)
{
    return !phone_ui && !console;
}

// A preset's file name without its folder and extension.
std::string quick_menu_preset_label(const char* path)
{
    std::string name = path;
    size_t slash = name.find_last_of("/\\");
    name = slash == std::string::npos ? name : name.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

bool quick_menu_press_enabled(const QuickMenu* menu, const QuickMenuState* state, QuickMenuPress press, uint32_t slot)
{
    switch (press)
    {
    case QuickMenuPress::quick_load:
        return menu->slots[QUICK_SLOT].used;
    case QuickMenuPress::load:
        return menu->slots[slot].used;
    case QuickMenuPress::undo_save:
        return state->undo_save;
    case QuickMenuPress::undo_load:
        return state->undo_load;
    case QuickMenuPress::shader_params:
        return state->params != nullptr;
    default:
        return true;
    }
}
