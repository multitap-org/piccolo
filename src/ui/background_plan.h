#pragma once

// Android: what piccolo does while it is behind the other apps (no GUI, no
// Android: only the rule; app_background.cpp follows it). A notification holds
// the process, so Android is less likely to end it, and brings piccolo back
// when it is tapped (Andrés, 2027-01-01). Everywhere else piccolo is never in
// the background and nothing here happens.
//
// A game runs on only while it is played elsewhere (HEADLESS MODE, or a
// netplay guest, whom its host's pause decides for). Any other game waits
// paused. With a device connected, or able to come for the game, the loop goes
// on for the network; with nobody, it sleeps until piccolo is back.

struct BackgroundFacts
{
    bool background = false;   // piccolo is behind the other apps
    bool game = false;         // a game is open...
    bool paused = false;       // ...and paused, for any cause
    bool away = false;         // HEADLESS MODE: it is played on other devices only
    bool connected = false;    // a device is connected
    bool listening = false;    // NETWORK is on: a device may connect
};

// What the notification says; none: there is no notification.
enum class BackgroundNotice
{
    none,
    away,        // the game is played on another device
    running,     // the game runs, nobody took it
    paused,
    connected,   // no game, but a device is connected
};

struct BackgroundPlan
{
    BackgroundNotice notice = BackgroundNotice::none;
    bool runs = false;     // the game goes on, at its own pace and with nothing drawn
    bool sleeps = false;   // the loop waits for piccolo to come back
};

BackgroundPlan background_plan(const BackgroundFacts* facts);
