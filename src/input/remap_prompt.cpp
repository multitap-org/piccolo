#include "remap_prompt.h"

#include <cstdio>
#include <string>

#include "button_names.h"

constexpr size_t   MAX_CARDS = INPUT_PORT_COUNT * 4;
constexpr uint64_t MAX_STEP_MS = 100;   // a long frame (a load) doesn't eat the countdown

void remap_prompt_create(RemapPrompt* prompt)
{
    prompt->cards.reserve(MAX_CARDS);
    prompt->answered.reserve(32);
}

void remap_prompt_game_started(RemapPrompt* prompt)
{
    prompt->cards.clear();
    prompt->answered.clear();
    prompt->scan = true;
}

void remap_prompt_rescan(RemapPrompt* prompt)
{
    prompt->scan = true;
}

// Who plays where (and each port's device): a number that changes when they do.
static uint64_t ports_summary(const InputSystem* input)
{
    uint64_t hash = 14695981039346656037ull;   // FNV-1a (only compared in memory: nothing stored)
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        hash = (hash ^ (static_cast<uint64_t>(input->port_devices[p]) + 0x100u)) * 1099511628211ull;
        for (size_t m = 0; m < input->ports[p].size(); m++)
        {
            uint32_t controller = input->ports[p][m];
            uint64_t device = controller < input->controllers.size() ? input->controllers[controller].device_id : 0;
            hash = (hash ^ (static_cast<uint64_t>(controller) << 32 | device)) * 1099511628211ull;
        }
    }
    return hash;
}

static uint64_t answer_key(uint32_t controller, uint32_t port)
{
    return static_cast<uint64_t>(controller) * INPUT_PORT_COUNT + port;
}

static bool was_answered(const RemapPrompt* prompt, uint32_t controller, uint32_t port)
{
    uint64_t key = answer_key(controller, port);
    for (size_t i = 0; i < prompt->answered.size(); i++)
    {
        if (prompt->answered[i] == key)
        {
            return true;
        }
    }
    return false;
}

// REMAP is bound on this controller (nothing to ask it to hold otherwise).
static bool remap_bound(const InputSystem* input, uint32_t controller)
{
    InputSource source = {};
    return controller < input->controllers.size() &&
           button_names_first_source(&input->controllers[controller].bindings, InputAction::hotkey_remap, &source);
}

// A controller this prompt asks about: local, connected, not a mouse.
static bool askable(const InputSystem* input, uint32_t controller)
{
    if (controller >= input->controllers.size())
    {
        return false;
    }
    const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    return device != nullptr && device->connected && !device->game_only && !device->retropad &&
           device->kind != InputDeviceKind::mouse;
}

static int32_t find_card(const RemapPrompt* prompt, uint32_t controller, uint32_t port)
{
    for (size_t i = 0; i < prompt->cards.size(); i++)
    {
        if (prompt->cards[i].controller == controller && prompt->cards[i].port == port)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

// The cards again: the undecided controllers on ports keep theirs (and its
// countdown), new ones get one, the rest go.
static void scan_ports(RemapPrompt* prompt, const InputSystem* input, uint64_t now_ms)
{
    bool keep[MAX_CARDS] = {};
    size_t old_count = prompt->cards.size();
    for (uint32_t port = 0; port < INPUT_PORT_COUNT; port++)
    {
        for (size_t m = 0; m < input->ports[port].size(); m++)
        {
            uint32_t controller = input->ports[port][m];
            if (!askable(input, controller) || was_answered(prompt, controller, port))
            {
                continue;
            }
            const InputCoreProfile* profile = input_active_core_profile(input, controller, port);
            if (profile != nullptr && profile->decided)
            {
                continue;
            }
            int32_t found = find_card(prompt, controller, port);
            if (found >= 0)
            {
                if (static_cast<size_t>(found) < old_count)
                {
                    keep[found] = true;
                }
                continue;
            }
            RemapCard card = {};
            if (!remap_bound(input, controller) || prompt->cards.size() >= MAX_CARDS)
            {
                continue;   // REMAP unbound on it: nothing to ask it to hold
            }
            std::snprintf(card.label, sizeof(card.label), "%s", input_controller_label(input, controller).c_str());
            card.controller = controller;
            card.port = port;
            card.since_ms = now_ms;
            prompt->cards.push_back(card);
        }
    }
    // Drop the old cards nobody kept (from the back: the indexes before stay valid).
    for (size_t i = old_count; i > 0; i--)
    {
        if (!keep[i - 1] && !prompt->cards[i - 1].debug)
        {
            prompt->cards.erase(prompt->cards.begin() + static_cast<long>(i - 1));
        }
    }
}

// 5 s without REMAP: the RetroPad as it is, remembered (the game's remap if
// it has one, else the core's), as the old prompt did.
static void keep_retropad(InputSystem* input, const RemapCard* card)
{
    std::string id = input_controller_profile_id(input, card->controller);
    uint32_t device = input->port_devices[card->port];
    bool game_has = input_core_profile(input, input->core_name.c_str(), input->game_name.c_str(), device, id) != nullptr;
    InputCoreProfile* profile =
        input_core_profile_for(input, input->core_name.c_str(), game_has ? input->game_name.c_str() : "", device, id);
    profile->decided = true;
}

RemapPromptResult remap_prompt_update(RemapPrompt* prompt, InputSystem* input, bool game_running, bool in_game,
                                      bool headless, uint64_t now_ms)
{
    RemapPromptResult result = {};
    uint64_t step = prompt->last_ms != 0 && now_ms > prompt->last_ms ? now_ms - prompt->last_ms : 0;
    step = step > MAX_STEP_MS ? MAX_STEP_MS : step;
    prompt->last_ms = now_ms;
    if (!game_running || headless || input->core_name.empty())
    {
        // No game: no card asks. Only the debug window's previews stay (not
        // while headless), counting down at once: there is no GAME to wait for.
        for (size_t i = prompt->cards.size(); i > 0; i--)
        {
            RemapCard* card = &prompt->cards[i - 1];
            card->counted_ms += card->debug ? step : 0;
            if (!card->debug || headless || card->counted_ms >= REMAP_PROMPT_ASK_MS)
            {
                prompt->cards.erase(prompt->cards.begin() + static_cast<long>(i - 1));
            }
        }
        prompt->scan = true;
        return result;
    }
    uint64_t summary = ports_summary(input);
    if (prompt->scan || summary != prompt->summary)
    {
        prompt->scan = false;
        prompt->summary = summary;
        scan_ports(prompt, input, now_ms);
    }
    for (size_t i = prompt->cards.size(); i > 0; i--)
    {
        RemapCard* card = &prompt->cards[i - 1];
        // REMAP's button, or a finger (the mouse) on the card: the same hold.
        bool finger = prompt->finger_card == static_cast<int32_t>(i - 1);
        bool held = in_game && (finger || input_controller_action_held(input, card->controller, InputAction::hotkey_remap));
        if (input_hold_update(&card->hold, held, now_ms, REMAP_PROMPT_HOLD_MS) && !result.open_remap)
        {
            result.open_remap = true;
            result.port = card->port;
            result.controller = card->controller;
            if (!card->debug)
            {
                prompt->answered.push_back(answer_key(card->controller, card->port));
            }
            prompt->cards.erase(prompt->cards.begin() + static_cast<long>(i - 1));
            continue;
        }
        if (in_game && !held)
        {
            card->counted_ms += step;
        }
        if (card->counted_ms >= REMAP_PROMPT_ASK_MS && card->debug)
        {
            prompt->cards.erase(prompt->cards.begin() + static_cast<long>(i - 1));
            continue;
        }
        if (card->counted_ms >= REMAP_PROMPT_ASK_MS)
        {
            keep_retropad(input, card);
            result.save = true;
            prompt->answered.push_back(answer_key(card->controller, card->port));
            prompt->cards.erase(prompt->cards.begin() + static_cast<long>(i - 1));
        }
    }
    return result;
}

bool remap_prompt_debug_card(RemapPrompt* prompt, const InputSystem* input, const char* label, uint64_t now_ms)
{
    if (input->ports[0].empty() || prompt->cards.size() >= MAX_CARDS)
    {
        return false;
    }
    RemapCard card = {};
    card.controller = input->ports[0][0];
    card.port = 0;
    card.since_ms = now_ms;
    card.debug = true;
    if (label != nullptr)
    {
        std::snprintf(card.label, sizeof(card.label), "%s", label);
    }
    else
    {
        std::snprintf(card.label, sizeof(card.label), "%s", input_controller_label(input, card.controller).c_str());
    }
    prompt->cards.push_back(card);
    return true;
}
