#include "session_switch.h"

void session_switch_turn_on(SessionSwitch* sw, bool setting)
{
    sw->on = true;
    sw->setting_seen = setting;
}

bool session_switch_follow(SessionSwitch* sw, bool setting)
{
    if (sw->on && setting != sw->setting_seen)
    {
        sw->on = false;   // the user changed the setting: it decides from now on
    }
    sw->setting_seen = setting;
    return setting || sw->on;
}

bool session_switch_effective(const SessionSwitch* sw, bool setting)
{
    return setting || sw->on;
}
