#include "map_window.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "input_sdl.h"
#include "input_window.h"
#include "map_result.h"
#include "pad_picture.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

constexpr uint64_t OFFER_MS = 15000;      // NOT NOW by itself after this long
constexpr uint64_t START_MS = 10000;      // a step's first page STARTs by itself after this long (untouched)
constexpr uint64_t QUESTION_MS = 15000;   // a STEP 4 question: NO by itself after this long

// The window's size and where the controller drawing sits, in UI blocks:
// always the same place, whatever the text above it.
constexpr float WINDOW_WIDTH = 320.0f;
constexpr float WINDOW_HEIGHT = 262.0f;   // (a line for SKIPPING IN, 2026-12-04)
constexpr float PAD_TOP = 112.0f;
constexpr float PAD_UNIT = 1.25f;

// The names of the controls a layout doesn't name: the d-pad and the
// sticks (and any button a layout leaves without a label).
static const Str DEFAULT_LABELS[INPUT_MAP_CONTROL_COUNT] = {
    Str::map_bottom, Str::map_right, Str::map_left, Str::map_top, Str::map_dpad_up, Str::map_dpad_down,
    Str::map_dpad_left, Str::map_dpad_right, Str::map_title, Str::map_title, Str::map_title, Str::map_title,
    Str::map_title, Str::map_title, Str::map_title, Str::map_title, Str::map_guide, Str::map_left_x, Str::map_left_y,
    Str::map_right_x, Str::map_right_y, Str::map_paddle_1, Str::map_paddle_2, Str::map_paddle_3, Str::map_paddle_4,
    Str::map_other_button, Str::map_other_button, Str::map_other_button, Str::map_other_button, Str::map_l4, Str::map_r4,
};

// STEP 3: what each role is called, in the order asked (map_result_role()'s).
static const Str ROLE_LABELS[] = {
    Str::map_role_up, Str::map_role_down, Str::map_role_left, Str::map_role_right, Str::map_role_page_left,
    Str::map_role_page_right, Str::map_role_accept, Str::map_role_back, Str::map_role_menu, Str::map_role_modifier,
};
constexpr uint32_t ROLE_COUNT = MAP_RESULT_ROLE_COUNT;
static_assert(sizeof(ROLE_LABELS) / sizeof(ROLE_LABELS[0]) == ROLE_COUNT, "a label per role");

constexpr uint32_t TAKEN_RED = 0xFFFF9090u;   // a refused button

// --- SDL's mapping and closing ----------------------------------------------

// The layout the wizard draws the pad with (the one chosen, window->layout), else the generic one.
static const InputLayout* picked_layout(const MapWindow* window, const InputLayouts* layouts)
{
    const InputLayout* layout = input_layouts_find(layouts, window->layout.c_str());
    return layout != nullptr ? layout : input_layouts_find(layouts, "Generic/generic");
}

static void forget_extras(MapWindow* window)
{
    for (uint32_t i = 0; i < MAP_EXTRAS_PARTS; i++)
    {
        window->extras_mapped[i] = 0;
    }
}

// SDL's mapping as it was when the wizard opened (nothing made is kept).
static void restore_mapping(MapWindow* window)
{
    if (window->mapping_changed)
    {
        SDL_SetGamepadMapping(static_cast<SDL_JoystickID>(window->joystick_id),
                              window->original_mapping.empty() ? nullptr : window->original_mapping.c_str());
        window->mapping_changed = false;
    }
    window->pending_mapping.clear();
}

// The mapping made, given to SDL now (not kept until FINISH).
static void use_mapping(MapWindow* window, const char* line)
{
    if (SDL_SetGamepadMapping(static_cast<SDL_JoystickID>(window->joystick_id), line))
    {
        window->pending_mapping = line;
        window->mapping_changed = true;
    }
    else
    {
        SDL_Log("Mapping refused (%s): %s", SDL_GetError(), line);
    }
}

void map_window_close(MapWindow* window, InputSystem* input)
{
    input_sdl_mapper_cancel(&window->mapper);
    input_sdl_press_close(&window->press);
    restore_mapping(window);
    window->press_stage = MapStage::closed;
    window->drawn_stage = MapStage::closed;
    window->stage = MapStage::closed;
    input->suspended = false;
}

// --- Opening ----------------------------------------------------------------

// Everything a run of the wizard decides, back to nothing (opening, RESTART).
static void forget_choices(MapWindow* window)
{
    window->skip_type = false;
    window->skip_buttons = false;
    window->roles_done = false;
    for (uint32_t r = 0; r < MAP_RESULT_ROLES_MAX; r++)
    {
        window->role_sources[r] = InputSource{};
    }
    window->pending_mapping.clear();
    window->interface_intro_done = false;
    window->extras_part = MapStage::closed;
    forget_extras(window);
    window->shoulders_mapped = false;
    window->others_total = 0;
    window->layout = window->initial_layout;
    window->hotkey_mode = window->initial_hotkey_mode;
}

void map_window_open(MapWindow* window, uint32_t joystick_id, const InputLayouts* layouts, const InputSystem* input)
{
    window->stage = MapStage::type;
    window->offered = false;
    window->take_focus = true;
    window->joystick_id = joystick_id;
    window->name = input_sdl_joystick_name(joystick_id);
    window->guid = input_sdl_joystick_guid(joystick_id);
    window->needed = !SDL_IsGamepad(static_cast<SDL_JoystickID>(joystick_id));
    // Preselected from what SDL knows of it ("ps5", "xboxone"...), or from its profile.
    const char* type = SDL_GetGamepadStringForType(SDL_GetGamepadTypeForID(static_cast<SDL_JoystickID>(joystick_id)));
    const InputLayout* layout = layouts != nullptr ? input_layouts_for_type(layouts, type) : nullptr;
    window->initial_layout = layout != nullptr ? layout->id : std::string("Generic/generic");
    window->initial_hotkey_mode = InputHotkeyMode::hold;
    const InputProfile* profile = input != nullptr ? input_profile(input, window->guid.c_str()) : nullptr;
    if (profile != nullptr)
    {
        if (layouts != nullptr && input_layouts_find(layouts, profile->appearance.c_str()) != nullptr)
        {
            window->initial_layout = profile->appearance;
        }
        window->initial_hotkey_mode = profile->hotkey_mode;
    }
    // SDL's mapping now, to put back unless FINISH.
    char* mapping = SDL_GetGamepadMappingForID(static_cast<SDL_JoystickID>(joystick_id));
    window->original_mapping = mapping != nullptr ? mapping : "";
    SDL_free(mapping);
    window->mapping_changed = false;
    forget_choices(window);
}

void map_window_offer(MapWindow* window, uint32_t joystick_id, bool needed, const InputLayouts* layouts,
                      const InputSystem* input, uint64_t now_ms)
{
    map_window_open(window, joystick_id, layouts, input);
    window->stage = MapStage::offer;
    window->offered = true;
    window->needed = needed;
    window->offer_started_ms = now_ms;
}

bool map_window_open_now(const MapWindow* window)
{
    return window->stage != MapStage::closed;
}

// --- The wizard's steps -----------------------------------------------------

// A page's countdown ran out: it answers by itself (START, NO).
static bool page_timed_out(const MapWindow* window, uint64_t now_ms, uint64_t limit_ms)
{
    return now_ms - window->page_started_ms >= limit_ms;
}

// The STEP 4 question before this one (BACK); STEP 3's comes before the first.
static MapStage previous_part(MapStage part)
{
    switch (part)
    {
        case MapStage::extras_paddles:   return MapStage::extras_guide;
        case MapStage::extras_shoulders: return MapStage::extras_paddles;
        case MapStage::extras_others:    return MapStage::extras_shoulders;
        default:                         return MapStage::intro_interface;
    }
}

static void go(MapWindow* window, uint64_t now_ms, MapStage stage)
{
    window->stage = stage;
    window->page_started_ms = now_ms;
}

// A press of any button on the controller being mapped, for pages it can
// answer that way: one SDL doesn't know can't drive the interface. Each page
// starts from everything let go (the press that opened it doesn't count).
static bool raw_press(MapWindow* window)
{
    if (window->press_stage != window->stage)
    {
        window->press_stage = window->stage;
        input_sdl_press_wait_release(&window->press);
    }
    return input_sdl_press_poll(&window->press, window->joystick_id);
}

// Starts the mapper on STEP 2's positions (the layout's), or on none (STEP 2
// skipped, or STEP 3 again: SDL's mapping now is loaded, so STEP 3 finds its
// buttons there), then STEP 3's roles. The router is suspended from then on.
static void start_mapper(MapWindow* window, InputSystem* input, const InputLayouts* layouts, uint64_t now_ms,
                         bool positions)
{
    const InputLayout* layout = picked_layout(window, layouts);
    bool wanted[INPUT_MAP_CONTROL_COUNT] = {};
    for (uint32_t c = 0; positions && c < static_cast<uint32_t>(INPUT_MAP_FIRST_EXTRA); c++)
    {
        wanted[c] = layout == nullptr || input_layout_has(layout, static_cast<InputMapControl>(c));
    }
    wanted[static_cast<uint32_t>(InputMapControl::guide)] = false;   // GUIDE / HOME: STEP 4's
    bool optional[ROLE_COUNT] = {};
    for (uint32_t r = 0; r < ROLE_COUNT; r++)
    {
        optional[r] = map_result_role(r)->optional;
    }
    if (!input_sdl_mapper_begin(&window->mapper, window->joystick_id, ROLE_COUNT, optional, wanted, now_ms))
    {
        map_window_close(window, input);   // went away
        return;
    }
    window->mapper.hold_ms = input->settings.hold_ms;   // SETTINGS > INPUT
    window->mapper.wait_ms = window->press_ms;
    if (!positions)
    {
        char* mapping = SDL_GetGamepadMappingForID(static_cast<SDL_JoystickID>(window->joystick_id));
        input_sdl_mapper_load(&window->mapper, mapping);
        SDL_free(mapping);
    }
    window->interface_intro_done = false;
    go(window, now_ms, MapStage::mapping);
    input->suspended = true;   // its presses are the mapping's alone
    input->suspended_one = true;   // (the others drive the wizard's buttons)
}

// After STEP 3: STEP 4 from SETTINGS, else the summary.
static void after_interface(MapWindow* window, InputSystem* input, uint64_t now_ms)
{
    input_sdl_mapper_cancel(&window->mapper);
    input->suspended = false;
    go(window, now_ms, window->offered ? MapStage::summary : MapStage::extras_guide);
}

// STEP 3 done: its buttons kept for FINISH.
static void roles_done(MapWindow* window, InputSystem* input, uint64_t now_ms)
{
    for (uint32_t r = 0; r < ROLE_COUNT; r++)
    {
        window->role_sources[r] = input_sdl_mapper_role_source(&window->mapper, r);
    }
    window->roles_done = true;
    after_interface(window, input, now_ms);
}

// A wizard BACK into STEP 2: what it made goes (SDL's mapping as it was).
static void back_to_buttons(MapWindow* window, InputSystem* input, uint64_t now_ms)
{
    input_sdl_mapper_cancel(&window->mapper);
    input->suspended = false;
    restore_mapping(window);
    forget_extras(window);   // restore_mapping took STEP 4's inputs out too
    window->shoulders_mapped = false;
    window->skip_buttons = false;
    go(window, now_ms, MapStage::intro_buttons);
}

// The STEP 4 part after this one (its question's stage), the summary after the last.
static MapStage next_part(MapStage part)
{
    switch (part)
    {
        case MapStage::extras_guide:     return MapStage::extras_paddles;
        case MapStage::extras_paddles:   return MapStage::extras_shoulders;
        case MapStage::extras_shoulders: return MapStage::extras_others;
        default:                         return MapStage::summary;
    }
}

static bool mapping_has(const char* mapping, const char* field)
{
    return mapping != nullptr && std::strstr(mapping, field) != nullptr;
}

// A STEP 4 part answered YES: its inputs, added to the mapping SDL has now.
static void start_extras(MapWindow* window, InputSystem* input, uint64_t now_ms, MapStage part)
{
    char* mapping = SDL_GetGamepadMappingForID(static_cast<SDL_JoystickID>(window->joystick_id));
    bool wanted[INPUT_MAP_CONTROL_COUNT] = {};
    InputMapControl first = InputMapControl::count;
    window->others_total = 0;
    switch (part)
    {
        case MapStage::extras_guide:
            wanted[static_cast<uint32_t>(InputMapControl::guide)] = true;
            break;
        case MapStage::extras_paddles:
            for (uint32_t c = static_cast<uint32_t>(InputMapControl::left_paddle1);
                 c <= static_cast<uint32_t>(InputMapControl::right_paddle2); c++)
            {
                wanted[c] = true;
            }
            first = InputMapControl::left_paddle1;   // a pad with two paddles: ends when the third doesn't come
            break;
        case MapStage::extras_shoulders:
            wanted[static_cast<uint32_t>(InputMapControl::l4)] = true;
            wanted[static_cast<uint32_t>(InputMapControl::r4)] = true;
            break;
        default:
        {
            // Other buttons: misc1..4, and misc5 / misc6 (L4 / R4's) when nothing uses them.
            bool shoulders_free = !window->shoulders_mapped && !mapping_has(mapping, "misc5:") && !mapping_has(mapping, "misc6:");
            for (uint32_t c = static_cast<uint32_t>(InputMapControl::misc1); c <= static_cast<uint32_t>(InputMapControl::r4); c++)
            {
                bool shoulder = c >= static_cast<uint32_t>(InputMapControl::l4);
                wanted[c] = !shoulder || shoulders_free;
                window->others_total += wanted[c] ? 1u : 0u;
            }
            first = InputMapControl::misc1;   // until one doesn't come
            break;
        }
    }
    if (!input_sdl_mapper_begin(&window->mapper, window->joystick_id, 0, nullptr, wanted, now_ms))
    {
        SDL_free(mapping);
        map_window_close(window, input);   // went away
        return;
    }
    window->mapper.hold_ms = input->settings.hold_ms;
    window->mapper.wait_ms = window->press_ms;
    window->mapper.end_on_skip_from = first;
    input_sdl_mapper_load(&window->mapper, mapping);
    SDL_free(mapping);
    window->extras_part = part;
    go(window, now_ms, MapStage::extras_mapping);
    input->suspended = true;
    input->suspended_one = true;
}

// A STEP 4 part's inputs done: into the mapping SDL uses now; the next part.
static void extras_done(MapWindow* window, InputSystem* input, uint64_t now_ms)
{
    uint32_t mapped = 0;
    for (uint32_t c = 0; c < INPUT_MAP_CONTROL_COUNT; c++)
    {
        if (window->mapper.wanted[c] && !window->mapper.elements[c].empty())
        {
            mapped++;
        }
    }
    std::string line;
    if (mapped > 0 && input_sdl_mapper_line(&window->mapper, &line))
    {
        use_mapping(window, line.c_str());
        window->extras_mapped[static_cast<uint32_t>(window->extras_part) - static_cast<uint32_t>(MapStage::extras_guide)] = mapped;
        if (window->extras_part == MapStage::extras_shoulders)
        {
            window->shoulders_mapped = true;
        }
    }
    input_sdl_mapper_cancel(&window->mapper);
    input->suspended = false;
    go(window, now_ms, next_part(window->extras_part));
}

// --- State: following the mapper --------------------------------------------

void map_window_update(MapWindow* window, InputSystem* input, uint64_t now_ms)
{
    window->pressed = false;
    // The stages that hold the controller (the router is suspended in all of
    // them, the intro page included): if it is unplugged nothing else could
    // get the user out, a gamepad-only device has no Escape or mouse.
    bool holds_controller = window->stage == MapStage::mapping || window->stage == MapStage::intro_interface ||
                            window->stage == MapStage::extras_mapping;
    if (holds_controller && (window->mapper.joystick == nullptr || !SDL_JoystickConnected(window->mapper.joystick)))
    {
        map_window_close(window, input);   // went away: as CANCEL
        return;
    }
    if (window->stage == MapStage::mapping)
    {
        // STEP 2's inputs, then STEP 3's.
        if (input_sdl_mapper_update(&window->mapper, now_ms))
        {
            roles_done(window, input, now_ms);
        }
        else if (!window->mapper.active)
        {
            map_window_close(window, input);   // went away
        }
        else if (input_sdl_mapper_role(&window->mapper) >= 0 && !window->interface_intro_done)
        {
            // STEP 2 is done: its mapping, given to SDL now (kept on FINISH).
            std::string line;
            if (!window->skip_buttons && input_sdl_mapper_line(&window->mapper, &line))
            {
                use_mapping(window, line.c_str());
            }
            go(window, now_ms, MapStage::intro_interface);
        }
    }
    else if (window->stage == MapStage::extras_mapping)
    {
        // A STEP 4 part's inputs.
        if (input_sdl_mapper_update(&window->mapper, now_ms))
        {
            extras_done(window, input, now_ms);
        }
        else if (!window->mapper.active)
        {
            map_window_close(window, input);   // went away
        }
    }
    // Any button on the controller is the page's main button where it can
    // answer that way (STEP 1 only for one SDL doesn't know).
    bool answers = window->stage == MapStage::offer || (window->stage == MapStage::type && window->needed) ||
                   window->stage == MapStage::intro_buttons || window->stage == MapStage::intro_interface;
    if (answers)
    {
        window->pressed = raw_press(window);
    }
}

void map_window_state(MapWindowState* state, const MapWindow* window, const Localization* strings,
                      const InputLayouts* layouts, uint64_t now_ms)
{
    state->strings = strings;
    state->layouts = layouts;
    state->now_ms = now_ms;
    state->is_gamepad = window->stage != MapStage::closed && SDL_IsGamepad(static_cast<SDL_JoystickID>(window->joystick_id));
}

// --- What FINISH keeps ------------------------------------------------------

// FINISH: the profile gets what the wizard made; SDL keeps the mapping.
static void finish(MapWindow* window, InputSystem* input, const Localization* strings)
{
    MapChoices choices;
    choices.guid = window->guid;
    choices.pending_mapping = window->pending_mapping;
    choices.skip_type = window->skip_type;
    choices.layout = window->layout;
    choices.hotkey_mode = window->hotkey_mode;
    choices.roles_done = window->roles_done;
    for (uint32_t r = 0; r < ROLE_COUNT; r++)
    {
        choices.role_sources[r] = window->role_sources[r];
    }
    choices.shoulders_mapped = window->shoulders_mapped;
    choices.l4_label = piccolo_text(strings, Str::map_l4);
    choices.r4_label = piccolo_text(strings, Str::map_r4);
    map_result_apply(&choices, input);
    if (!window->pending_mapping.empty())
    {
        window->mapping_changed = false;   // stays in SDL
    }
    window->profiles_dirty = true;
    char text[300] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_done), window->name.c_str());
    window->result = text;
    map_window_close(window, input);
}

static void not_now(MapWindow* window, InputSystem* input)
{
    if (map_result_not_now(window->guid.c_str(), input))
    {
        window->profiles_dirty = true;
    }
    map_window_close(window, input);
}

// --- Drawing: page pieces ---------------------------------------------------

static const char* control_label(const InputLayout* layout, const Localization* strings, InputMapControl control)
{
    uint32_t index = static_cast<uint32_t>(control);
    if (layout != nullptr && !layout->labels[index].empty())
    {
        return layout->labels[index].c_str();
    }
    return piccolo_text(strings, DEFAULT_LABELS[index]);
}

static void wrapped(const char* text)
{
    retro_ui_text_wrapped(text);
}

static uint32_t section_color()
{
    return retro_ui_page_mode() ? retro_ui_palette()->lit : retro_ui_section_color();   // (the full screen's, as the mockup's)
}

static void section(const char* text)
{
    retro_ui_text_wrapped_colored(section_color(), text);
}

// On a page (phones and consoles) the wizard is a modal over the whole screen,
// its drawing right under the step's title and its words under it; sideways the
// drawing is at the left and the title and the words at its right. What a page
// says before its drawing waits here for it.
constexpr float PAGE_PAD_UNIT = 1.75f;    // the drawing's, at most
constexpr float PAGE_PAD_SHARE = 0.45f;   // sideways: the drawing's column
constexpr uint32_t PAGE_WORDS_MAX = 2;

struct PageWords
{
    const char* title = nullptr;
    const char* texts[PAGE_WORDS_MAX] = {};
    uint32_t    count = 0;
    bool        beside = false;   // the words are being drawn beside the drawing
};
static PageWords g_words;

static void draw_words()
{
    if (g_words.title != nullptr)
    {
        section(g_words.title);
        g_words.title = nullptr;
    }
    for (uint32_t i = 0; i < g_words.count; i++)
    {
        wrapped(g_words.texts[i]);
    }
    g_words.count = 0;
}

// A text over the drawing (under it on a page).
static void page_text(const char* text)
{
    if (retro_ui_page_mode() && g_words.count < PAGE_WORDS_MAX)
    {
        g_words.texts[g_words.count] = text;
        g_words.count++;
        return;
    }
    wrapped(text);
}

// The controller's name, the step's title, what it is about.
static void header(const MapWindow* window, const Localization* strings, Str title, const char* text)
{
    g_words = PageWords{};
    retro_ui_separator_text(window->name.c_str());
    if (retro_ui_page_mode() && !retro_ui_page_upright())
    {
        g_words.title = piccolo_text(strings, title);
    }
    else
    {
        section(piccolo_text(strings, title));
    }
    if (text != nullptr)
    {
        page_text(text);
    }
}

static float page_pad_unit(float width, float block)
{
    float unit = std::floor(width / block / 100.0f * 4.0f) * 0.25f;   // quarters of a block
    return (unit < PAGE_PAD_UNIT ? unit : PAGE_PAD_UNIT) * block;
}

// The controller drawing, always in the same place.
static void pad_area(const InputLayout* layout, PadView view, InputMapControl lit, bool minus, float block)
{
    if (!retro_ui_page_mode())
    {
        retro_ui_down_to(PAD_TOP * block);
        pad_picture_draw_view(layout, view, lit, minus, PAD_UNIT * block);
        return;
    }
    retro_ui_spacing();
    float width = retro_ui_width_left();
    if (!retro_ui_page_upright())
    {
        width = std::floor(width * PAGE_PAD_SHARE);
    }
    pad_picture_draw_on_dark(layout, view, lit, minus, page_pad_unit(width, block), width);
    if (!retro_ui_page_upright())
    {
        retro_ui_same_line();
        retro_ui_begin_group();
        g_words.beside = true;
    }
    else
    {
        retro_ui_spacing();
    }
    draw_words();
}

static void draw_page_indicator(const MapWindow* window, float bottom);

// A page's buttons, at the bottom of the window, always. `seconds` >= 0: the
// label counts down (a format with %d).
struct MapButton
{
    const char*    id = nullptr;
    const char*    label = nullptr;
    MapWindowPress press = MapWindowPress::none;
    bool           enabled = true;
    const char*    help = nullptr;
    int            seconds = -1;
};
constexpr uint32_t MAP_BUTTONS_MAX = 4;

static MapButton map_button(const char* id, const char* label, MapWindowPress press)
{
    MapButton button;
    button.id = id;
    button.label = label;
    button.press = press;
    return button;
}

static MapButton map_countdown(const char* id, const char* label, MapWindowPress press, int seconds)
{
    MapButton button = map_button(id, label, press);
    button.seconds = seconds;
    return button;
}

static void draw_page_buttons(const MapWindow* window, const MapButton* buttons, uint32_t count, MapWindowAction* action)
{
    if (g_words.beside)
    {
        retro_ui_end_group();
        g_words.beside = false;
    }
    draw_words();   // (a page without a drawing)
    float window_width = 0.0f;
    float window_height = 0.0f;
    retro_ui_window_size(&window_width, &window_height);
    draw_page_indicator(window, window_height - retro_ui_font_size() - retro_ui_modal_buttons_height(count));
    char labels[MAP_BUTTONS_MAX][128] = {};
    RetroUiModalButton shown[MAP_BUTTONS_MAX] = {};
    for (uint32_t i = 0; i < count; i++)
    {
        if (buttons[i].seconds >= 0)
        {
            std::snprintf(labels[i], sizeof(labels[i]), buttons[i].label, buttons[i].seconds);
        }
        else
        {
            std::snprintf(labels[i], sizeof(labels[i]), "%s", buttons[i].label);
        }
        shown[i].id = buttons[i].id;
        shown[i].label = labels[i];
        shown[i].enabled = buttons[i].enabled;
        shown[i].help = buttons[i].help;
    }
    int32_t pressed = retro_ui_modal_buttons(shown, count);
    if (pressed >= 0)
    {
        action->press = buttons[pressed].press;
    }
}

static void draw_buttons(const MapWindow* window, const MapButton* buttons, uint32_t count, MapWindowAction* action)
{
    if (retro_ui_page_mode())
    {
        draw_page_buttons(window, buttons, count, action);
        return;
    }
    retro_ui_down_to(retro_ui_bottom_line_y());
    for (uint32_t i = 0; i < count; i++)
    {
        if (i > 0)
        {
            retro_ui_same_line();
        }
        retro_ui_begin_disabled(!buttons[i].enabled);
        bool hit = buttons[i].seconds >= 0 ? retro_ui_countdown_button(buttons[i].label, buttons[i].seconds, buttons[i].id)
                                             : retro_ui_button(buttons[i].label);
        if (buttons[i].help != nullptr)
        {
            retro_ui_named_item_tooltip(buttons[i].label, buttons[i].help);
        }
        retro_ui_end_disabled();
        if (hit && action->press == MapWindowPress::none)
        {
            action->press = buttons[i].press;
        }
    }
}

// The button or axis just pressed that another position already has.
static void refused(const MapWindow* window, const MapWindowState* state)
{
    const Localization* strings = state->strings;
    const InputSdlMapper* mapper = &window->mapper;
    int32_t taken = input_sdl_mapper_taken_by(mapper);
    if (taken < 0)
    {
        return;
    }
    const char* label = control_label(picked_layout(window, state->layouts), strings, static_cast<InputMapControl>(taken));
    bool axis = false;
    int32_t number = 0;
    char text[200] = {};
    if (input_sdl_mapper_taken_number(mapper, &axis, &number))
    {
        std::snprintf(text, sizeof(text), piccolo_text(strings, axis ? Str::map_taken_axis : Str::map_taken_button),
                      static_cast<int>(number), label);
    }
    else
    {
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_taken_other), label);
    }
    retro_ui_text_wrapped_colored(TAKEN_RED, text);
}

// The prompt under the drawing while a step takes its inputs: what to hold,
// the ring closing, what holding means.
static void prompt(const MapWindow* window, const MapWindowState* state, const char* text, Str hint)
{
    retro_ui_text_wrapped_before_ring(section_color(), text);   // (a role's or a button's name can be long)
    retro_ui_hold_ring(input_sdl_mapper_hold_progress(&window->mapper, state->now_ms));
    wrapped(piccolo_text(state->strings, hint));
    // Every step skips itself after INPUT TIMEOUT: a pad without the button
    // just waits (the SKIP button counts down too).
    int left = static_cast<int>(input_sdl_mapper_seconds_left(&window->mapper, state->now_ms));
    if (left > 0)
    {
        char skipping[160] = {};
        std::snprintf(skipping, sizeof(skipping), piccolo_text(state->strings, Str::map_skip_in), left);
        retro_ui_text_wrapped_colored(retro_ui_palette()->lit, skipping);
    }
    retro_ui_text_wrapped_colored(retro_ui_palette()->highlight, piccolo_text(state->strings, Str::map_other_device));
    refused(window, state);
}

// A step's own buttons while it takes its inputs. The controller being mapped
// can't press them (it's being listened to): another one, the keyboard, the mouse
// and a finger can. BACK (the previous button or axis), RESET (the step's first),
// SKIP (this one; counting down when it skips by itself), CANCEL (nothing kept).
static void step_buttons(const MapWindow* window, const MapWindowState* state, MapWindowAction* action)
{
    const Localization* strings = state->strings;
    int left = static_cast<int>(input_sdl_mapper_seconds_left(&window->mapper, state->now_ms));
    MapButton buttons[4] = {
        map_button("back", piccolo_text(strings, Str::map_back), MapWindowPress::step_back),
        map_button("reset", piccolo_text(strings, Str::map_reset), MapWindowPress::step_reset),
        left > 0 ? map_countdown("skip", piccolo_text(strings, Str::map_skip_n), MapWindowPress::step_skip, left)
                 : map_button("skip", piccolo_text(strings, Str::map_skip), MapWindowPress::step_skip),
        map_button("cancel", piccolo_text(strings, Str::map_cancel), MapWindowPress::cancel),
    };
    buttons[0].enabled = !input_sdl_mapper_at_phase_start(&window->mapper);
    buttons[0].help = buttons[0].enabled ? piccolo_text(strings, Str::map_back_help) : nullptr;   // (a greyed one's help would say why)
    buttons[1].help = piccolo_text(strings, Str::map_reset_help);
    buttons[2].help = piccolo_text(strings, Str::map_skip_help);
    buttons[3].help = piccolo_text(strings, Str::map_cancel_help);
    draw_buttons(window, buttons, 4, action);
}

// --- Drawing: the pages -----------------------------------------------------

static void draw_offer(const MapWindow* window, const MapWindowState* state, MapWindowAction* action)
{
    const Localization* strings = state->strings;
    g_words = PageWords{};
    retro_ui_separator_text(window->name.c_str());
    wrapped(piccolo_text(strings, Str::map_offer_text));
    if (window->needed)
    {
        retro_ui_spacing();
        wrapped(piccolo_text(strings, Str::map_offer_needed));
    }
    retro_ui_spacing();
    wrapped(piccolo_text(strings, Str::map_offer_any_button));
    MapButton buttons[2] = {
        map_button("map", piccolo_text(strings, Str::map_map), MapWindowPress::map),   // any button on the controller too (map_window_apply)
        map_countdown("not_now", piccolo_text(strings, Str::map_not_now), MapWindowPress::not_now,
                      retro_ui_seconds_left(state->now_ms, window->offer_started_ms, OFFER_MS)),
    };
    draw_buttons(window, buttons, 2, action);
}

// STEP 1: the type (LABELS, LAYOUT) and HOTKEY MODE.
static void draw_type(MapWindow* window, const MapWindowState* state, float block, MapWindowAction* action)
{
    const Localization* strings = state->strings;
    header(window, strings, Str::map_step_type, nullptr);
    draw_words();
    // LABELS (the folder), then LAYOUT among that folder's layouts.
    const InputLayout* layout = picked_layout(window, state->layouts);
    std::string maker = layout != nullptr ? layout->maker : std::string();
    std::vector<std::string> makers;
    input_layouts_makers(state->layouts, &makers);
    float label_width = 80.0f * block;
    retro_ui_label(piccolo_text(strings, Str::map_maker));
    retro_ui_same_line_at(label_width);
    // Picking the folder already picked goes back to its first layout too.
    if (retro_ui_begin_choice("maker", maker.c_str()))
    {
        for (size_t m = 0; m < makers.size(); m++)
        {
            if (retro_ui_choice_item_repick(static_cast<uint32_t>(m), makers[m].c_str(), makers[m] == maker))
            {
                // The folder's first layout.
                for (size_t l = 0; l < state->layouts->layouts.size(); l++)
                {
                    if (state->layouts->layouts[l].maker == makers[m] && !state->layouts->layouts[l].touch_only)
                    {
                        window->layout = state->layouts->layouts[l].id;
                        break;
                    }
                }
            }
        }
        retro_ui_end_choice();
    }
    layout = picked_layout(window, state->layouts);
    retro_ui_label(piccolo_text(strings, Str::map_model));
    retro_ui_same_line_at(label_width);
    if (retro_ui_begin_choice("model", layout != nullptr ? layout->name.c_str() : ""))
    {
        for (size_t l = 0; layout != nullptr && l < state->layouts->layouts.size(); l++)
        {
            const InputLayout* candidate = &state->layouts->layouts[l];
            if (candidate->maker != layout->maker || candidate->touch_only)
            {
                continue;
            }
            if (retro_ui_choice_item(static_cast<uint32_t>(l), candidate->name.c_str(), candidate->id == window->layout))
            {
                window->layout = candidate->id;
            }
        }
        retro_ui_end_choice();
    }
    layout = picked_layout(window, state->layouts);
    // HOTKEY MODE: how its HOTKEY ENABLE (asked in STEP 3) turns hotkeys on.
    retro_ui_label(piccolo_text(strings, Str::input_hotkey_mode));
    retro_ui_item_tooltip(piccolo_text(strings, Str::input_hotkey_mode_help));
    retro_ui_same_line_at(label_width);
    if (retro_ui_begin_choice("hotkey_mode", input_window_hotkey_mode_label(strings, window->hotkey_mode)))
    {
        for (uint32_t m = 0; m < INPUT_WINDOW_HOTKEY_MODE_COUNT; m++)
        {
            if (retro_ui_choice_item(m, input_window_hotkey_mode_label(strings, input_window_hotkey_mode_at(m)),
                                     window->hotkey_mode == input_window_hotkey_mode_at(m)))
            {
                window->hotkey_mode = input_window_hotkey_mode_at(m);
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_spacing();
    wrapped(piccolo_text(strings, window->needed ? Str::map_type_goes_on_any : Str::map_type_goes_on));
    if (!retro_ui_page_mode() || retro_ui_page_upright())   // sideways a page has no room for it
    {
        pad_area(layout, PadView::front, InputMapControl::count, false, block);
    }
    // Choosing in a list (or opening one) starts the countdown again; the
    // buttons below don't (their press is a choice, not a touch).
    if (ui_toolkit_has_popup())
    {
        window->page_started_ms = state->now_ms;
    }
    // START by itself (untouched, or any button on one SDL doesn't know):
    // map_window_apply. SKIP: keep its type (only for a controller already mapped).
    MapButton buttons[3] = {
        map_countdown("start", piccolo_text(strings, Str::map_start), MapWindowPress::start,
                      retro_ui_seconds_left(state->now_ms, window->page_started_ms, START_MS)),
        map_button("skip", piccolo_text(strings, Str::map_skip), MapWindowPress::skip),
        map_button("cancel", piccolo_text(strings, Str::map_cancel), MapWindowPress::cancel),
    };
    buttons[1].enabled = state->is_gamepad;
    draw_buttons(window, buttons, 3, action);
}

// STEP 2's first page: START begins its inputs.
static void draw_intro_buttons(const MapWindow* window, const MapWindowState* state, float block,
                               MapWindowAction* action)
{
    const Localization* strings = state->strings;
    header(window, strings, Str::map_step_buttons, piccolo_text(strings, Str::map_step_buttons_text));
    page_text(piccolo_text(strings, Str::map_starts_any));
    pad_area(picked_layout(window, state->layouts), PadView::front, InputMapControl::count, false, block);
    // SKIP: keep SDL's mapping (only one SDL knows: STEP 3 needs its buttons mapped).
    MapButton buttons[4] = {
        map_button("back", piccolo_text(strings, Str::map_back), MapWindowPress::back),
        map_countdown("start", piccolo_text(strings, Str::map_start), MapWindowPress::start,
                      retro_ui_seconds_left(state->now_ms, window->page_started_ms, START_MS)),
        map_button("skip", piccolo_text(strings, Str::map_skip), MapWindowPress::skip),
        map_button("cancel", piccolo_text(strings, Str::map_cancel), MapWindowPress::cancel),
    };
    buttons[2].enabled = state->is_gamepad;
    draw_buttons(window, buttons, 4, action);
}

// STEP 3's first page (the mapper waits on the first role).
static void draw_intro_interface(const MapWindow* window, const MapWindowState* state, float block,
                                 MapWindowAction* action)
{
    const Localization* strings = state->strings;
    header(window, strings, Str::map_step_interface, piccolo_text(strings, Str::map_step_interface_text));
    page_text(piccolo_text(strings, Str::map_starts_any));   // the router is suspended: no controller drives the page
    pad_area(picked_layout(window, state->layouts), PadView::front, InputMapControl::count, false, block);
    // SKIP: keep its interface buttons.
    MapButton buttons[4] = {
        map_button("back", piccolo_text(strings, Str::map_back), MapWindowPress::back),
        map_countdown("start", piccolo_text(strings, Str::map_start), MapWindowPress::start,
                      retro_ui_seconds_left(state->now_ms, window->page_started_ms, START_MS)),
        map_button("skip", piccolo_text(strings, Str::map_skip), MapWindowPress::skip),
        map_button("cancel", piccolo_text(strings, Str::map_cancel), MapWindowPress::cancel),
    };
    draw_buttons(window, buttons, 4, action);
}

// STEP 2's inputs, then STEP 3's.
static void draw_mapping(const MapWindow* window, const MapWindowState* state, float block,
                         MapWindowAction* action)
{
    // (map_window_update has followed the mapper: STEP 3's first page, or
    // done, or gone.)
    const Localization* strings = state->strings;
    int32_t role = input_sdl_mapper_role(&window->mapper);
    const InputLayout* layout = picked_layout(window, state->layouts);
    char text[300] = {};
    header(window, strings, role >= 0 ? Str::map_step_interface : Str::map_step_buttons, nullptr);
    Str hint = Str::map_hold_hint;
    if (role >= 0)
    {
        // The drawing lights the button held now, as STEP 2 mapped it.
        InputSource held = input_sdl_mapper_held_source(&window->mapper);
        pad_area(layout, PadView::front, input_map_control_for_source(held), held.type == InputSourceType::axis_minus, block);
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_press_for), piccolo_text(strings, ROLE_LABELS[role]));
    }
    else
    {
        InputMapControl control = input_sdl_mapper_control(&window->mapper);
        pad_area(layout, PadView::front, control, false, block);   // the button to press, lit
        const char* label = control_label(layout, strings, control);
        if (input_map_control_is_stick(control))
        {
            std::snprintf(text, sizeof(text), "%s", label);
        }
        else
        {
            std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_press), label);
        }
    }
    prompt(window, state, text, hint);
    step_buttons(window, state, action);
}

// A STEP 4 part's first page: its question. YES enters it (its inputs),
// NO (by itself after a while) goes on to the next part.
static void draw_question(const MapWindow* window, const MapWindowState* state, float block, Str question, PadView view,
                          InputMapControl lit, MapWindowAction* action)
{
    const Localization* strings = state->strings;
    header(window, strings, Str::map_step_extras, piccolo_text(strings, question));
    pad_area(picked_layout(window, state->layouts), view, lit, false, block);
    MapButton buttons[4] = {
        map_button("back", piccolo_text(strings, Str::map_back), MapWindowPress::back),
        map_button("yes", piccolo_text(strings, Str::map_yes), MapWindowPress::yes),
        // By itself after a while: map_window_apply.
        map_countdown("no", piccolo_text(strings, Str::map_no), MapWindowPress::no,
                      retro_ui_seconds_left(state->now_ms, window->page_started_ms, QUESTION_MS)),
        map_button("cancel", piccolo_text(strings, Str::map_cancel), MapWindowPress::cancel),
    };
    draw_buttons(window, buttons, 4, action);
}

// Which other button this is, as small squares under the drawing (the
// current one lit), like the page indicator.
static void draw_other_squares(uint32_t current, uint32_t total)
{
    float size = static_cast<float>(static_cast<int>(retro_ui_font_size() * 0.5f));
    float gap = size;
    float width = static_cast<float>(total) * size + static_cast<float>(total - 1) * gap;
    float left = static_cast<float>(static_cast<int>((retro_ui_width_left() - width) * 0.5f));
    float spacing_below = retro_ui_line_step() - retro_ui_line_height();
    // The canvas takes the room at the line's start; the squares are drawn
    // centered on the line.
    retro_ui_canvas(width, size + spacing_below);
    for (uint32_t s = 0; s < total; s++)
    {
        float x = left + static_cast<float>(s) * (size + gap);
        uint32_t color = s == current ? retro_ui_palette()->lit : retro_ui_palette()->text_disabled;
        retro_ui_canvas_rect(x, 0.0f, size, size, color);
    }
}

// A STEP 4 part's inputs.
static void draw_extras_mapping(const MapWindow* window, const MapWindowState* state, float block,
                                MapWindowAction* action)
{
    // (map_window_update has followed the mapper: done, or gone.)
    const Localization* strings = state->strings;
    InputMapControl control = input_sdl_mapper_control(&window->mapper);
    const InputLayout* layout = picked_layout(window, state->layouts);
    char text[300] = {};
    header(window, strings, Str::map_step_extras, nullptr);
    bool others = window->extras_part == MapStage::extras_others;
    if (others)
    {
        // Other buttons aren't on the drawing: the squares say which one.
        pad_area(layout, PadView::front, InputMapControl::count, false, block);
        uint32_t current = 0;
        for (uint32_t c = static_cast<uint32_t>(InputMapControl::misc1); c < static_cast<uint32_t>(control); c++)
        {
            current += window->mapper.wanted[c] ? 1u : 0u;
        }
        draw_other_squares(current, window->others_total);
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_other_n), static_cast<int>(current + 1));
    }
    else
    {
        // A paddle shows the pad from behind, L4 / R4 the extra shoulders.
        bool paddle = control == InputMapControl::left_paddle1 || control == InputMapControl::right_paddle1 ||
                      control == InputMapControl::left_paddle2 || control == InputMapControl::right_paddle2;
        bool shoulder = control == InputMapControl::l4 || control == InputMapControl::r4;
        pad_area(layout, paddle ? PadView::back : (shoulder ? PadView::extra_shoulders : PadView::front), control, false, block);
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_press), control_label(layout, strings, control));
    }
    prompt(window, state, text, others ? Str::map_extras_others_text : Str::map_hold_hint);
    step_buttons(window, state, action);
}

// The last page: what FINISH keeps.
static void draw_summary(const MapWindow* window, const MapWindowState* state, float block,
                         MapWindowAction* action)
{
    const Localization* strings = state->strings;
    header(window, strings, Str::map_summary, nullptr);
    draw_words();
    float label_width = 120.0f * block;
    const char* changed = piccolo_text(strings, Str::map_summary_changed);
    const char* unchanged = piccolo_text(strings, Str::map_summary_unchanged);
    const InputLayout* layout = picked_layout(window, state->layouts);

    retro_ui_text(piccolo_text(strings, Str::map_summary_type));
    retro_ui_same_line_at(label_width);
    wrapped(window->skip_type || layout == nullptr ? unchanged : layout->name.c_str());
    retro_ui_text(piccolo_text(strings, Str::map_summary_buttons));
    retro_ui_same_line_at(label_width);
    wrapped(window->skip_buttons ? unchanged : changed);
    retro_ui_text(piccolo_text(strings, Str::map_summary_interface));
    retro_ui_same_line_at(label_width);
    wrapped(window->roles_done ? changed : unchanged);
    if (!window->offered)
    {
        uint32_t extras = 0;
        for (uint32_t i = 0; i < MAP_EXTRAS_PARTS; i++)
        {
            extras += window->extras_mapped[i];
        }
        char text[64] = {};
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::map_summary_added), static_cast<int>(extras));
        retro_ui_text(piccolo_text(strings, Str::map_summary_extras));
        retro_ui_same_line_at(label_width);
        wrapped(extras > 0 ? text : unchanged);
    }
    retro_ui_spacing();
    wrapped(piccolo_text(strings, Str::map_summary_text));
    MapButton buttons[3] = {
        map_button("restart", piccolo_text(strings, Str::map_restart), MapWindowPress::restart),
        map_button("cancel", piccolo_text(strings, Str::map_cancel), MapWindowPress::cancel),
        map_button("finish", piccolo_text(strings, Str::map_finish), MapWindowPress::finish),
    };
    draw_buttons(window, buttons, 3, action);
}

// Which page of the wizard this is, as a row of small squares above the
// buttons (the current one lit): the steps, then the summary. None on OFFER.
// `bottom`: the y its squares end over (window pixels).
static void draw_page_indicator(const MapWindow* window, float bottom)
{
    int32_t page = -1;
    switch (window->stage)
    {
        case MapStage::type:            page = 0; break;
        case MapStage::intro_buttons:   page = 1; break;
        case MapStage::mapping:         page = input_sdl_mapper_role(&window->mapper) >= 0 ? 2 : 1; break;
        case MapStage::intro_interface: page = 2; break;
        case MapStage::extras_guide:
        case MapStage::extras_paddles:
        case MapStage::extras_shoulders:
        case MapStage::extras_others:
        case MapStage::extras_mapping:  page = 3; break;
        case MapStage::summary:         page = window->offered ? 3 : 4; break;
        default:                        break;
    }
    if (page < 0)
    {
        return;
    }
    const int32_t PAGES = window->offered ? 4 : 5;   // STEP 4 only from SETTINGS
    float size = static_cast<float>(static_cast<int>(retro_ui_font_size() * 0.75f));
    float gap = size;
    float width = static_cast<float>(PAGES) * size + static_cast<float>(PAGES - 1) * gap;
    float window_width = 0.0f;
    float window_height = 0.0f;
    retro_ui_window_size(&window_width, &window_height);
    float x = static_cast<float>(static_cast<int>((window_width - width) * 0.5f));
    // A gap between it and the buttons.
    float spacing_below = retro_ui_line_step() - retro_ui_line_height();
    float y = bottom - spacing_below - size * 2.0f;
    for (int32_t p = 0; p < PAGES; p++)
    {
        float px = x + static_cast<float>(p) * (size + gap);
        uint32_t color = p == page ? retro_ui_palette()->lit : retro_ui_palette()->text_disabled;
        retro_ui_window_rect(px, y, size, size, color);
    }
}

void map_window_draw(MapWindow* window, const MapWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                     MapWindowAction* action)
{
    if (window->stage == MapStage::closed)
    {
        return;
    }
    float block = static_cast<float>(scale);
    retro_ui_push_theme(pixel_font, scale);
    float width = ui_toolkit_window_width(WINDOW_WIDTH, scale);
    float height = ui_toolkit_window_height(WINDOW_HEIGHT, scale);
    // A modal of its own: always in the middle, no X (CANCEL closes it), its
    // pages laid out to fit (it never scrolls).
    RetroUiWindow frame = {};
    frame.id = "map_controller";
    frame.title = piccolo_text(state->strings, window->offered ? Str::map_detected : Str::map_title);
    frame.width = width;
    frame.height = height;
    frame.centered = true;
    frame.closable = false;
    frame.scrolls = false;
    frame.modal = true;
    frame.focus = window->take_focus;   // on top of the others when it opens
    window->take_focus = false;
    if (retro_ui_window_begin(&frame, scale, nullptr))
    {
        action->drawn = true;
        if (window->stage != window->drawn_stage)
        {
            if (window->drawn_stage == MapStage::closed || window->drawn_stage == MapStage::offer)
            {
                window->page_started_ms = state->now_ms;   // the first page's countdown starts on showing it
            }
            window->drawn_stage = window->stage;
        }
        if (!retro_ui_page_mode())
        {
            draw_page_indicator(window, retro_ui_bottom_line_y());   // (a page's: with its buttons)
        }
        switch (window->stage)
        {
        case MapStage::offer:
            draw_offer(window, state, action);
            break;
        case MapStage::type:
            draw_type(window, state, block, action);
            break;
        case MapStage::intro_buttons:
            draw_intro_buttons(window, state, block, action);
            break;
        case MapStage::mapping:
            draw_mapping(window, state, block, action);
            break;
        case MapStage::intro_interface:
            draw_intro_interface(window, state, block, action);
            break;
        case MapStage::extras_guide:
            draw_question(window, state, block, Str::map_extras_guide, PadView::front, InputMapControl::guide, action);
            break;
        case MapStage::extras_paddles:
            draw_question(window, state, block, Str::map_extras_paddles, PadView::back, InputMapControl::count, action);
            break;
        case MapStage::extras_shoulders:
            draw_question(window, state, block, Str::map_extras_shoulders, PadView::extra_shoulders,
                          InputMapControl::count, action);
            break;
        case MapStage::extras_others:
            draw_question(window, state, block, Str::map_extras_others, PadView::front, InputMapControl::count, action);
            break;
        case MapStage::extras_mapping:
            draw_extras_mapping(window, state, block, action);
            break;
        case MapStage::summary:
            draw_summary(window, state, block, action);
            break;
        case MapStage::closed:
            break;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

// --- Apply ------------------------------------------------------------------

void map_window_apply(MapWindow* window, const MapWindowAction* action, InputSystem* input,
                      const Localization* strings, const InputLayouts* layouts, uint64_t now_ms)
{
    if (!action->drawn)
    {
        return;   // its countdowns and presses count only while the page shows
    }
    MapWindowPress press = action->press;
    switch (window->stage)
    {
    case MapStage::closed:
        break;
    case MapStage::offer:
        // Any button on the new controller is MAP, whether SDL knows it or not.
        if (press == MapWindowPress::map || window->pressed)
        {
            go(window, now_ms, MapStage::type);
        }
        else if (press == MapWindowPress::not_now || now_ms - window->offer_started_ms >= OFFER_MS)
        {
            not_now(window, input);
        }
        break;
    case MapStage::type:
        // START: also any button on one SDL doesn't know, or untouched for a while.
        if (press == MapWindowPress::start || window->pressed || page_timed_out(window, now_ms, START_MS))
        {
            window->skip_type = false;
            go(window, now_ms, MapStage::intro_buttons);
        }
        else if (press == MapWindowPress::skip)
        {
            window->skip_type = true;
            window->layout = window->initial_layout;
            window->hotkey_mode = window->initial_hotkey_mode;
            go(window, now_ms, MapStage::intro_buttons);
        }
        else if (press == MapWindowPress::cancel)
        {
            map_window_close(window, input);
        }
        break;
    case MapStage::intro_buttons:
        if (press == MapWindowPress::back)
        {
            go(window, now_ms, MapStage::type);
        }
        else if (press == MapWindowPress::start || window->pressed || page_timed_out(window, now_ms, START_MS))
        {
            window->skip_buttons = false;
            start_mapper(window, input, layouts, now_ms, true);
        }
        else if (press == MapWindowPress::skip)
        {
            window->skip_buttons = true;
            start_mapper(window, input, layouts, now_ms, false);
        }
        else if (press == MapWindowPress::cancel)
        {
            map_window_close(window, input);
        }
        break;
    case MapStage::intro_interface:
        if (press == MapWindowPress::back)
        {
            back_to_buttons(window, input, now_ms);
        }
        else if (press == MapWindowPress::start || window->pressed || page_timed_out(window, now_ms, START_MS))
        {
            window->interface_intro_done = true;
            input_sdl_mapper_restart_step(&window->mapper, now_ms);
            window->stage = MapStage::mapping;
        }
        else if (press == MapWindowPress::skip)
        {
            window->roles_done = false;
            after_interface(window, input, now_ms);
        }
        else if (press == MapWindowPress::cancel)
        {
            map_window_close(window, input);
        }
        break;
    case MapStage::mapping:
    case MapStage::extras_mapping:
        if (press == MapWindowPress::step_back)
        {
            input_sdl_mapper_back(&window->mapper, now_ms);
        }
        else if (press == MapWindowPress::step_reset)
        {
            input_sdl_mapper_restart_phase(&window->mapper, now_ms);
        }
        else if (press == MapWindowPress::step_skip)
        {
            input_sdl_mapper_skip(&window->mapper, now_ms);
        }
        else if (press == MapWindowPress::cancel)
        {
            map_window_close(window, input);   // nothing kept: SDL's mapping as it was
        }
        break;
    case MapStage::extras_guide:
    case MapStage::extras_paddles:
    case MapStage::extras_shoulders:
    case MapStage::extras_others:
    {
        // A STEP 4 part's question.
        MapStage part = window->stage;
        if (press == MapWindowPress::back)
        {
            MapStage back = previous_part(part);
            if (back == MapStage::intro_interface)
            {
                window->roles_done = false;
                window->shoulders_mapped = false;
                start_mapper(window, input, layouts, now_ms, false);   // STEP 3 again, on the mapping it has now
            }
            else
            {
                go(window, now_ms, back);
            }
        }
        else if (press == MapWindowPress::yes)
        {
            start_extras(window, input, now_ms, part);
        }
        else if (press == MapWindowPress::no || page_timed_out(window, now_ms, QUESTION_MS))
        {
            go(window, now_ms, next_part(part));
        }
        else if (press == MapWindowPress::cancel)
        {
            map_window_close(window, input);
        }
        break;
    }
    case MapStage::summary:
        if (press == MapWindowPress::restart)
        {
            restore_mapping(window);
            forget_choices(window);
            go(window, now_ms, MapStage::type);
        }
        else if (press == MapWindowPress::cancel)
        {
            map_window_close(window, input);
        }
        else if (press == MapWindowPress::finish)
        {
            finish(window, input, strings);
        }
        break;
    }
}
