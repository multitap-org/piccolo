// Checks UI SIZE's choices (ui_size_labels.h, piccolo_settings.h) with no
// window: the order -3, -2, -1, AUTO, +1, +2; the labels from the scales each
// gives ("8X", "AUTO (11X)"; never under 1x), the ZOOM card's short ones, a
// step the touch UI's clamp stops at the size before it; UI HELP SIZE's
// default; and that the values saved before ("auto", "-1", "+1", "+2") read
// the same.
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
    ui_size_labels_make(scales, "AUTO (%dX)", "%dX", labels);
}

static void test_labels()
{
    check(ui_size_index(-3) == 0 && ui_size_index(-1) == 2 && ui_size_index(0) == 3 && ui_size_index(2) == 5,
          "index: -3, -2, -1, AUTO, +1, +2 in order");
    check(ui_size_index(-9) == 0 && ui_size_index(9) == 5, "index: clamped");
    UiSizeLabels labels;
    // A 4K screen at AUTO 11X (Andrés, 2026-12-05).
    make(11, nullptr, &labels);
    check(std::strcmp(labels.text[0], "8X") == 0 && std::strcmp(labels.text[1], "9X") == 0 && std::strcmp(labels.text[2], "10X") == 0 &&
              std::strcmp(labels.text[3], "AUTO (11X)") == 0 && std::strcmp(labels.text[4], "12X") == 0 &&
              std::strcmp(labels.text[5], "13X") == 0,
          "labels: 8X, 9X, 10X, AUTO (11X), 12X, 13X at 11x");
    check(std::strcmp(labels.box[0], "8") == 0 && std::strcmp(labels.box[3], "11") == 0, "labels: the ZOOM card's six boxes, the number alone");
    make(3, nullptr, &labels);
    check(std::strcmp(labels.text[0], "1X") == 0 && std::strcmp(labels.text[1], "1X") == 0 && std::strcmp(labels.text[2], "2X") == 0 &&
              std::strcmp(labels.text[3], "AUTO (3X)") == 0,
          "labels: never below 1x (-3 and -2 at 3x are both 1x)");
    make(1, nullptr, &labels);
    check(std::strcmp(labels.text[0], "1X") == 0 && std::strcmp(labels.text[3], "AUTO (1X)") == 0, "labels: at 1x every smaller step is 1x");
    // The touch UI's clamp: the bigger steps stop at the size before them.
    const int32_t clamped[UI_SIZE_STEPS] = {1, 1, 2, 3, 4, 4};
    make(3, clamped, &labels);
    check(std::strcmp(labels.text[4], "4X") == 0 && std::strcmp(labels.text[5], "4X") == 0,
          "labels: a clamped step shows the same size");
    const int32_t zero[UI_SIZE_STEPS] = {-1, 0, 1, 2, 3, 4};
    make(2, zero, &labels);
    check(labels.scales[0] == 1 && labels.scales[1] == 1 && std::strcmp(labels.text[0], "1X") == 0, "labels: a scale under 1 is 1x");
}

static void test_saved_values()
{
    Settings settings;
    check(settings_init(&settings, piccolo_settings_table(), piccolo_settings_count()), "settings: the table is valid");
    check(piccolo_settings_ui_size_offset(&settings) == 0, "saved: AUTO by default");
    check(settings_get_enum(&settings, PICCOLO_INTERFACE_SIZE) == 3, "saved: AUTO is the fourth choice");
    const char* keys[6] = {"-3", "-2", "-1", "auto", "+1", "+2"};
    const int32_t offsets[6] = {-3, -2, -1, 0, 1, 2};
    for (uint32_t i = 0; i < 6; i++)
    {
        settings_set(&settings, SettingLayer::global, PICCOLO_INTERFACE_SIZE, keys[i]);   // as a file from before has it
        check(piccolo_settings_ui_size_offset(&settings) == offsets[i], "saved: each value reads its offset (the old ones the same)");
    }
    piccolo_settings_set_ui_size_offset(&settings, 2);
    check(std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "+2") == 0, "saved: +2 is written as +2");
    piccolo_settings_set_ui_size_offset(&settings, -9);
    check(piccolo_settings_ui_size_offset(&settings) == -3 && std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "-3") == 0,
          "saved: kept to -3 at the least, written as -3");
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
