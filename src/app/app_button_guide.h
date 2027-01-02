#pragma once

// The button guide (button_guide.h) in the app: who drives the menus, the
// controls' names on what drives them, and the line's state each frame.
// (app_button_guide.cpp; each function's comment is at its definition.)

#include <cstddef>
#include <cstdint>

#include "input_bindings.h"
#include "remapper_widget.h"   // RemapperDriver

struct App;
struct ButtonGuide;
struct ButtonGuideBarState;
struct HudStack;

void button_guide_update(App* app, const InputFrame* frame);
void button_guide_fill(const App* app, ButtonGuideBarState* state);
int32_t guide_gamepad(const App* app);
bool button_guide_has_buttons(const ButtonGuide* guide);
// The game is in front and nobody is on a port.
bool app_controller_plays(const App* app, uint32_t controller);
bool app_nobody_plays(const App* app);
// PRESS START TO PLAY, a card over the game for a few seconds when nobody is on a port.
void app_press_start_add_hud(App* app, HudStack* stack, uint64_t now_ms);
RemapperDriver app_remapper_driver(const App* app, uint32_t* controller);

// Names (`out` in app_input_action_name: BUTTON_GUIDE_NAME_MAX)
void app_input_action_name(const App* app, uint32_t controller, InputAction action, bool keyboard, char* out);
void app_input_keyboard_key_name(const App* app, InputAction action, char* out, size_t out_size);
void app_input_driver_key_name(const App* app, InputAction action, char* out, size_t out_size);
void app_input_keyboard_keys(const App* app, InputAction action, bool marks, char* out, size_t out_size);
void app_input_gamepad_key_name(const App* app, InputAction action, char* out, size_t out_size);
void app_input_driver_keys(const App* app, InputAction action, bool marks, char* out, size_t out_size);

bool app_filter_on_top(const App* app);
