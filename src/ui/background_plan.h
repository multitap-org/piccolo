#pragma once

// Android: piccolo's notification, and what piccolo does while it is behind the
// other apps (no GUI, no Android: only the rule; app_background.cpp follows
// it). The notification holds the process, so Android is less likely to end
// it, and brings piccolo back when it is tapped. It is there as long as a game
// is open, on the screen too (Andrés, 2027-01-01: "siempre que estemos
// jugando"). The other platforms have neither.
//
// A game runs on only while somebody plays it from another device (Andrés,
// 2027-01-01) or in HEADLESS MODE: ui_mode.h's pause causes say so. Any other
// game waits paused. With a device connected, or able to come for the game, the
// loop goes on for the network; with nobody, it sleeps until piccolo is back.

struct BackgroundFacts
{
    bool background = false;   // piccolo is behind the other apps
    bool game = false;         // a game is open...
    bool paused = false;       // ...and paused, for any cause
    bool held = false;         // ...for one that isn't the player's PAUSE: RESUME can't lift it
    bool not_ours = false;     // ...PAUSE is the netplay host's, and this is a guest
    bool played = false;       // somebody plays it from another device
    bool connected = false;    // a device is connected
    bool listening = false;    // NETWORK is on: a device may connect
};

// What the notification says; none: there is no notification.
enum class BackgroundNotice
{
    none,
    away,        // the game is played on another device
    running,     // the game runs, and nobody plays it now
    paused,
    connected,   // no game, but a device is connected
};

// The notification's PAUSE button: the same pause as the PAUSE hotkey's.
enum class BackgroundPause
{
    none,     // pressing it would change nothing
    pause,
    resume,
};

struct BackgroundPlan
{
    BackgroundNotice notice = BackgroundNotice::none;
    BackgroundPause  button = BackgroundPause::none;
    bool runs = false;     // the game goes on, at its own pace and with nothing drawn
    bool awake = false;    // the processor and the network stay on with the screen off: others play, or wait for RESUME
    bool sleeps = false;   // the loop waits for piccolo to come back
};

BackgroundPlan background_plan(const BackgroundFacts* facts);
