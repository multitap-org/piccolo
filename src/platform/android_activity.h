#pragma once

#include <cstdint>

// What piccolo asks of Android's own activity (PiccoloActivity, through JNI:
// SDL has no call for these): going behind the other apps, whether a real
// keyboard is there, the share sheet, who gets a gamepad's BACK and the size
// piccolo draws at (FULLSCREEN TYPE), its notification while it is behind
// them. Every platform can call them; elsewhere
// they answer as each one says. On the main thread, after SDL_Init.

// Android's back button at the root: the app goes behind the others, as
// Android's own apps do (the activity's moveTaskToBack). False where there is
// no such thing (the desktop: back at the root does nothing there) or the
// call failed.
bool android_activity_to_background();

// A real keyboard is connected (Android: one with letters that isn't virtual
// nor the device's power / volume keys; PiccoloActivity.hasKeyboard).
// Elsewhere SDL says.
bool android_activity_has_keyboard();

// Some app takes a shared text (PiccoloActivity.canShareText; Android TV
// usually has none). Asked once, then remembered. False elsewhere.
bool android_activity_can_share();

// The share sheet with `text` (PiccoloActivity.shareText). False elsewhere,
// if nothing takes it, or if it couldn't be asked for: copy it instead.
bool android_activity_share_text(const char* text);

// While `menus`, BACK on a gamepad reaches the app as the system's back
// (SDL_SCANCODE_AC_BACK), not as the gamepad's button. Called every frame; the
// activity is told only when it changes. Nothing elsewhere.
void android_activity_gamepad_back(bool menus);

// FULLSCREEN TYPE's NATIVE PANEL: the activity sizes the surface and logs both
// sizes. True when it was told. False elsewhere.
bool android_activity_set_native_panel(bool native);

// piccolo's notification (app_background.h): tapped, it brings piccolo back,
// as its first button does.
struct AndroidNotice
{
    const char* title = "";
    const char* text = "";
    const char* show = "";    // the buttons' labels
    const char* pause = "";   // "": no such button
    const char* quit = "";
    bool        resumes = false;   // `pause` asks to go on
    bool        awake = false;     // the processor and the Wi-Fi stay on with the screen off
    bool        at_once = false;   // with piccolo on the screen too; false: only once it isn't
};

// Shows it, or changes it; its service keeps Android from ending the process
// so soon. False elsewhere, or if it couldn't be asked for.
bool android_activity_keep_alive(const AndroidNotice* notice);

// Its `pause` button was pressed since the last call, and what it asked for.
// None elsewhere.
enum class AndroidPauseAsked
{
    none,
    pause,
    resume,
};
AndroidPauseAsked android_activity_pause_asked();

// The notification and its service go. Nothing elsewhere.
void android_activity_let_go();

// Android paused the activity and has nothing new to say: SDL's events bring
// nothing, and asking for them waits. False elsewhere.
bool android_activity_asleep();

// The small window of Android TV (picture-in-picture). `shape`: leaving piccolo
// from now on leaves one with the game's picture, this wide in thousandths of
// its height; 0: it doesn't. Told only when it changes. Nothing elsewhere, nor
// on a device without one.
void android_activity_small_window_wanted(uint32_t shape);
// piccolo is in it now. False elsewhere.
bool android_activity_small_window_shown();

// piccolo in front of the other apps. Android 10 and later allow it only when
// the user asks (the notification), and then nothing happens. Nothing elsewhere.
void android_activity_to_front();

// Android lays out at another size than the panel's
// (PiccoloActivity.panelDiffers). False elsewhere.
bool android_activity_panel_differs();
