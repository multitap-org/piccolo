// Checks UI SIZE's choices (ui_size_labels.h, piccolo_settings.h) with no
// window: the order -1, AUTO, +1, +2; the labels from the scales each gives
// ("2X", "AUTO (3X)"), the ZOOM card's short ones, a step the touch UI's clamp
// stops at the size before it; UI HELP SIZE's default; and that the values
// saved before the reordering ("auto", "-1", "+1", "+2") read the same.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "piccolo_settings.h"
#include "retro_ui.h"
#include "settings.h"
#include "ui_size_labels.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void make(int32_t automatic, const int32_t* clamped, UiSizeLabels* labels)
{
    int32_t scales[UI_SIZE_STEPS] = {};
    for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
    {
        scales[i] = clamped != nullptr ? clamped[i]
                                       : retro_ui_scale_with_offset(automatic, UI_SIZE_FIRST_OFFSET + static_cast<int32_t>(i));
    }
    ui_size_labels_make(scales, "AUTO (%dX)", "%dX", "AUTO", labels);
}

static void test_labels()
{
    check(ui_size_index(-1) == 0 && ui_size_index(0) == 1 && ui_size_index(2) == 3, "index: -1, AUTO, +1, +2 in order");
    check(ui_size_index(-5) == 0 && ui_size_index(9) == 3, "index: clamped");
    UiSizeLabels labels;
    make(3, nullptr, &labels);
    check(std::strcmp(labels.text[0], "2X") == 0 && std::strcmp(labels.text[1], "AUTO (3X)") == 0 &&
              std::strcmp(labels.text[2], "4X") == 0 && std::strcmp(labels.text[3], "5X") == 0,
          "labels: 2X, AUTO (3X), 4X, 5X at 3x");
    check(std::strcmp(labels.box[1], "AUTO") == 0 && std::strcmp(labels.box[3], "5X") == 0, "labels: the ZOOM card's boxes");
    make(1, nullptr, &labels);
    check(std::strcmp(labels.text[0], "1X") == 0 && std::strcmp(labels.text[1], "AUTO (1X)") == 0,
          "labels: never below 1x (-1 at 1x is 1x)");
    // The touch UI's clamp: the bigger steps stop at the size before them.
    const int32_t clamped[UI_SIZE_STEPS] = {2, 3, 4, 4};
    make(3, clamped, &labels);
    check(std::strcmp(labels.text[2], "4X") == 0 && std::strcmp(labels.text[3], "4X") == 0,
          "labels: a clamped step shows the same size");
    const int32_t zero[UI_SIZE_STEPS] = {0, 1, 2, 3};
    make(1, zero, &labels);
    check(labels.scales[0] == 1 && std::strcmp(labels.text[0], "1X") == 0, "labels: a scale under 1 is 1x");
}

static void test_saved_values()
{
    Settings settings;
    check(settings_init(&settings, piccolo_settings_table(), piccolo_settings_count()), "settings: the table is valid");
    check(piccolo_settings_ui_size_offset(&settings) == 0, "saved: AUTO by default");
    check(settings_get_enum(&settings, PICCOLO_INTERFACE_SIZE) == 1, "saved: AUTO is the second choice (the middle)");
    const char* keys[4] = {"-1", "auto", "+1", "+2"};
    const int32_t offsets[4] = {-1, 0, 1, 2};
    for (uint32_t i = 0; i < 4; i++)
    {
        settings_set(&settings, SettingLayer::global, PICCOLO_INTERFACE_SIZE, keys[i]);   // as a file from before has it
        check(piccolo_settings_ui_size_offset(&settings) == offsets[i], "saved: each old value reads the same");
    }
    piccolo_settings_set_ui_size_offset(&settings, 2);
    check(std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "+2") == 0, "saved: +2 is written as +2");
    piccolo_settings_set_ui_size_offset(&settings, 0);
    check(std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "auto") == 0, "saved: AUTO as auto");
    check(piccolo_settings_help_text_smaller(&settings), "help size: SMALL by default (as before)");
    settings_set(&settings, SettingLayer::global, PICCOLO_HELP_TEXT_SIZE, "normal");
    check(!piccolo_settings_help_text_smaller(&settings), "help size: NORMAL");
}

int main()
{
    test_labels();
    test_saved_values();
    if (g_failures != 0)
    {
        std::printf("ui size labels: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("ui size labels: all checks passed\n");
    return 0;
}
