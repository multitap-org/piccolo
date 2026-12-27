#pragma once

// SETTINGS and the QUICK MENU in the browser's page (web_shell.h,
// web_quick.h), from the App. Nothing on the
// other platforms.

#include <cstdint>
#include <string>

#include "net_access.h"
#include "web_shell.h"

struct App;
struct UiView;
struct UiActions;

struct AppWeb
{
    WebShell shell;
    NetBeaconStatus beacon = NetBeaconStatus::off;   // NETWORK's STATUS, as last looked at
    WebQuickAction quick;   // what the page's QUICK MENU asked this frame (app_web_press)
    bool pairing = false;   // the page shows the pairing process: PairWindow::panel is its
    int32_t go = 0;         // WebShellView's: the page it should show, and how many times it was asked
    const char* go_page = "";
    WebQuestion question;   // what the windows over everything ask, for the page (app_web_question)
    WebAnswer answer;       // ... and what it answered (app_web_press)
    std::string invite_qr;  // the page's ?invite: its link's QR, as the page draws it ("": none yet)
};

void app_web_start(App* app);
void app_web_update(App* app);   // every frame, after the SCOPE was picked again
void app_web_press(App* app, UiActions* actions);   // with what the windows did, before their applies
// The windows the page has in their place: they close, and the page shows it.
// After the frame's updates, before the windows are laid out.
void app_web_take_windows(App* app);
void app_web_question(App* app, const UiView* view);   // at the end of app_ui_view
// Is one of INPUT's pages up? A SET of theirs needs no window.
bool app_web_input_up(const App* app);
