#pragma once

// A setting turned on for this run only, by a button in a network window
// (ENABLE NETWORK, ENABLE INTERNET DISCOVERY; Andrés, 2026-12-01: "botón no
// setting, y no se guarda a menos que el usuario cambie el setting
// discreto"). The setting itself is never written: piccolo.cfg keeps what
// the user chose. Once the user changes that setting in SETTINGS, the
// setting rules again and the switch is forgotten.
//
// No GUI, no App: tests/session_switch_test.cpp.

struct SessionSwitch
{
    bool on = false;             // turned on by the button, for this run
    bool setting_seen = false;   // the setting as it was when last followed
};

// The button: on until the run ends or the setting changes (`setting`: its value now).
void session_switch_turn_on(SessionSwitch* sw, bool setting);
// Every frame, with the setting's value now: whether the thing is on (the
// setting, or the switch). A change of the setting since the last call ends
// the switch.
bool session_switch_follow(SessionSwitch* sw, bool setting);
// The same answer, without following (for drawing between two follows).
bool session_switch_effective(const SessionSwitch* sw, bool setting);
