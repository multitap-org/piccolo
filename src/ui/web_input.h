#pragma once

// INPUT's pages in the sidebar: INTERFACE and HOTKEYS (a controller's bindings)
// and DEVICES. The same rows, rules and presses as the window's tabs
// (input_window.h). No GUI here.

#include <vector>

#include "bind_capture.h"
#include "input_window.h"
#include "web_page.h"

// The pages' ids: filled only while they are up.
constexpr const char* WEB_PAGE_INPUT_INTERFACE = "input_interface";
constexpr const char* WEB_PAGE_INPUT_HOTKEYS = "input_hotkeys";
constexpr const char* WEB_PAGE_INPUT_DEVICES = "input_devices";

struct WebInputView
{
    const char*             page = "";        // the one that is up
    const InputWindowState* state = nullptr;
    InputWindow*            window = nullptr; // MAPPING's pick is the window's own
    const BindCapture*      capture = nullptr;
};

void web_input_pages(const WebInputView* view, std::vector<WebPage>* pages);

// What the page sent about them. False: it is about something else.
bool web_input_set(const WebInputView* view, const std::vector<WebPage>* pages, const char* key, const char* text,
                   InputWindowAction* action);
bool web_input_run(const WebInputView* view, const std::vector<WebPage>* pages, const char* key, int32_t argument,
                   const char* text, InputWindowAction* action);
