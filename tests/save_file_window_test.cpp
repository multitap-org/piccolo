// SAVE FILE's sheet (save_file_window.h) drawn and driven by keys (as a
// gamepad's are), with ImGui and no window or GPU: the picked card takes the
// focus, every button can be reached, a greyed one does nothing, one that
// writes over a save is held, and the list scrolls to its BACK.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <string>

#include "headless_imgui.h"
#include "imgui.h"
#include "save_file_window.h"
#include "test_check.h"

struct Shown
{
    SaveFileWindowState  state;
    BottomSheet          sheet;
    SaveFileWindowAction action;    // the last frame's
    bool                 pressed = false;   // ... or an earlier one's press since press()
    uint32_t             card = 0;
    uint32_t             button = 0;
    bool                 back = false;
};

static void frame(Shown* shown, bool opening)
{
    ImGui::GetIO().DeltaTime = 0.016f;
    shown->state.now_ms += 16;
    ImGui::NewFrame();
    save_file_window_draw(&shown->state, &shown->sheet, ImGui::GetFont(), 1, opening, &shown->action);
    ImGui::Render();
    if (shown->action.pressed)
    {
        shown->pressed = true;
        shown->card = shown->action.card;
        shown->button = shown->action.button;
    }
    shown->back = shown->back || shown->action.back;
}

static void settle(Shown* shown)
{
    for (uint32_t i = 0; i < 30; i++)
    {
        frame(shown, false);
    }
}

static void press(Shown* shown, ImGuiKey key, uint32_t frames)
{
    shown->pressed = false;
    shown->back = false;
    ImGui::GetIO().AddKeyEvent(key, true);
    for (uint32_t i = 0; i < frames; i++)
    {
        frame(shown, false);
    }
    ImGui::GetIO().AddKeyEvent(key, false);
    settle(shown);
}

static void add_card(SaveFileWindowState* state, const char* name, const char* first, bool usable, bool hold, const char* second)
{
    SaveFileCard card;
    card.name = name;
    card.when = "TODAY 18:20";
    card.from = "STARTED HERE";
    card.buttons[0].label = first;
    card.buttons[0].usable = usable;
    card.buttons[0].hold = hold;
    card.button_count = 1;
    if (second[0] != '\0')
    {
        card.buttons[1].label = second;
        card.button_count = 2;
    }
    state->cards.push_back(card);
}

static void open_sheet(Shown* shown, uint32_t picked)
{
    shown->state.picked = picked;
    bottom_sheet_open(&shown->sheet);
    bool taken = false;
    for (uint32_t i = 0; i < 30 && !taken; i++)
    {
        frame(shown, true);
        taken = shown->action.focused && shown->action.card == picked;
    }
    settle(shown);
}

static void test_saves(float width, float height, ImGuiKey next)
{
    ImGui::GetIO().DisplaySize = ImVec2(width, height);
    Shown shown;
    shown.state.title = "SAVE FILE";
    add_card(&shown.state, "SAVE 1", "PLAYING", false, false, "");
    add_card(&shown.state, "SAVE 2", "PLAY", true, false, "");
    add_card(&shown.state, "SAVE 3", "NEW", true, false, "COPY");
    add_card(&shown.state, "SAVE 4", "NEW", true, false, "COPY");
    open_sheet(&shown, 0);
    check(shown.action.focused && shown.action.card == 0, "the save in use has the focus");
    press(&shown, ImGuiKey_Enter, 2);
    check(!shown.pressed, "PLAYING does nothing");
    press(&shown, next, 2);
    check(shown.action.focused && shown.action.card == 1, "the next card");
    press(&shown, ImGuiKey_Enter, 2);
    check(shown.pressed && shown.card == 1 && shown.button == 0, "PLAY");
    press(&shown, next, 2);
    bool stacked = next == ImGuiKey_RightArrow;
    press(&shown, stacked ? ImGuiKey_DownArrow : ImGuiKey_RightArrow, 2);
    press(&shown, ImGuiKey_Enter, 2);
    check(shown.pressed && shown.card == 2 && shown.button == 1, "COPY, the second button of save 3");
}

static void test_list()
{
    ImGui::GetIO().DisplaySize = ImVec2(640.0f, 360.0f);
    Shown shown;
    shown.state.title = "COPY INTO SAVE 3";
    shown.state.list = true;
    shown.state.back = "BACK";
    for (uint32_t i = 0; i < 12; i++)
    {
        add_card(&shown.state, "SAVE 1", "COPY", true, false, "");
    }
    open_sheet(&shown, 0);
    for (uint32_t i = 0; i < 11; i++)
    {
        press(&shown, ImGuiKey_DownArrow, 2);
    }
    check(shown.action.focused && shown.action.card == 11, "the list scrolls to its last save");
    press(&shown, ImGuiKey_Enter, 2);
    check(shown.pressed && shown.card == 11, "... and it is the one copied");
    press(&shown, ImGuiKey_DownArrow, 2);
    press(&shown, ImGuiKey_Enter, 2);
    check(shown.back && !shown.pressed, "BACK is under it");
}

static void test_replace()
{
    ImGui::GetIO().DisplaySize = ImVec2(640.0f, 360.0f);
    Shown shown;
    shown.state.title = "WHICH SAVE DOES IT REPLACE?";
    for (uint32_t i = 0; i < SAVE_FILE_BUTTONS_MAX * 2; i++)
    {
        add_card(&shown.state, "SAVE", "REPLACE", true, true, "");
    }
    open_sheet(&shown, 1);
    press(&shown, ImGuiKey_Enter, 2);
    check(!shown.pressed, "a tap of REPLACE replaces nothing");
    press(&shown, ImGuiKey_Enter, 90);
    check(shown.pressed && shown.card == 1, "held, it does");
}

int main()
{
    headless_imgui_begin(640.0f, 360.0f);
    test_saves(640.0f, 360.0f, ImGuiKey_RightArrow);   // one card beside the other
    test_saves(360.0f, 720.0f, ImGuiKey_DownArrow);    // an upright screen: rows
    test_list();
    test_replace();
    ImGui::DestroyContext();
    return test_result("save file window");
}
