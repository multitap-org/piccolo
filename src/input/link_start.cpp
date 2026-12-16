#include "link_start.h"

// RETRO_DEVICE_ID_JOYPAD_START (libretro.h), as a bit.
constexpr uint16_t LINK_START_BIT = 1u << 3;

int32_t link_start_update(LinkStart* state, uint16_t* pad_buttons, uint32_t port_count, const bool* offers,
                          int32_t joined_port, bool may_open)
{
    int32_t opened = -1;
    uint32_t count = port_count < LINK_START_MAX_PORTS ? port_count : LINK_START_MAX_PORTS;
    for (uint32_t port = 0; port < count; port++)
    {
        bool down = (pad_buttons[port] & LINK_START_BIT) != 0;
        bool went_down = down && !state->start_down[port];
        state->start_down[port] = down;
        if (!offers[port])
        {
            continue;
        }
        pad_buttons[port] = static_cast<uint16_t>(pad_buttons[port] & ~LINK_START_BIT);
        bool joined_now = joined_port >= 0 && static_cast<uint32_t>(joined_port) == port;
        if (went_down && !joined_now && may_open && opened < 0)
        {
            opened = static_cast<int32_t>(port);
        }
    }
    return opened;
}
