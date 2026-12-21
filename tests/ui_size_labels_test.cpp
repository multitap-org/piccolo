// Checks UI SIZE's choices (ui_size_labels.h, piccolo_settings.h) with no
// window: the order -5 .. -1, AUTO, +1, +2; the labels from the scales each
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
    check(ui_size_index(-5) == 0 && ui_size_index(-1) == 4 && ui_size_index(0) == 5 && ui_size_index(2) == 7,
          "index: -5 .. -1, AUTO, +1, +2 in order");
    check(ui_size_index(-9) == 0 && ui_size_index(9) == 7, "index: clamped");
    UiSizeLabels labels;
    // A 4K screen at AUTO 11X (Andrés, 2026-12-05).
    make(11, nullptr, &labels);
    check(std::strcmp(labels.text[0], "6X") == 0 && std::strcmp(labels.text[1], "7X") == 0 && std::strcmp(labels.text[4], "10X") == 0 &&
              std::strcmp(labels.text[5], "AUTO (11X)") == 0 && std::strcmp(labels.text[6], "12X") == 0 &&
              std::strcmp(labels.text[7], "13X") == 0,
          "labels: 6X .. 10X, AUTO (11X), 12X, 13X at 11x");
    check(std::strcmp(labels.box[0], "6") == 0 && std::strcmp(labels.box[5], "11") == 0, "labels: the ZOOM card's eight boxes, the number alone");
    make(3, nullptr, &labels);
    check(std::strcmp(labels.text[0], "1X") == 0 && std::strcmp(labels.text[3], "1X") == 0 && std::strcmp(labels.text[4], "2X") == 0 &&
              std::strcmp(labels.text[5], "AUTO (3X)") == 0,
          "labels: never below 1x (-5 .. -2 at 3x are all 1x)");
    // The touch UI's clamp: the bigger steps stop at the size before them.
    const int32_t clamped[UI_SIZE_STEPS] = {1, 1, 1, 1, 2, 3, 4, 4};
    make(3, clamped, &labels);
    check(std::strcmp(labels.text[6], "4X") == 0 && std::strcmp(labels.text[7], "4X") == 0,
          "labels: a clamped step shows the same size");
    const int32_t below[UI_SIZE_STEPS] = {-3, -2, -1, 0, 1, 2, 3, 4};
    make(2, below, &labels);
    check(labels.scales[0] == 1 && labels.scales[3] == 1 && std::strcmp(labels.text[0], "1X") == 0, "labels: a scale under 1 is 1x");
}

// The clamp's repeats are listed once, and ZOOM skips them (Andrés, 2026-12-05).
static void test_repeats()
{
    UiSizeLabels labels;
    make(3, nullptr, &labels);   // -5 .. -2 all 1X, -1 2X, AUTO 3X, +1 4X, +2 5X
    check(!ui_size_listed(&labels, 0) && !ui_size_listed(&labels, 1) && !ui_size_listed(&labels, 2) && ui_size_listed(&labels, 3) &&
              ui_size_listed(&labels, 4) && ui_size_listed(&labels, 5),
          "repeats: 1X listed once, as -2 (the one nearest AUTO)");
    check(labels.as[0] == 3 && labels.as[2] == 3, "repeats: a saved -5 shows as the 1X entry");
    check(ui_size_step(&labels, 0, -1) == -1 && ui_size_step(&labels, -1, -1) == -2, "zoom out: AUTO, -1, then 1X");
    check(ui_size_step(&labels, -2, -1) == -2, "zoom out: 1X is the end (the repeats skipped)");
    check(ui_size_step(&labels, -5, 1) == -1, "zoom in from a saved -5: as 1X, so the next is 2X (-1)");
    const int32_t clamped[UI_SIZE_STEPS] = {1, 1, 1, 1, 2, 3, 4, 4};
    make(3, clamped, &labels);   // the touch clamp: +2 repeats +1
    check(ui_size_listed(&labels, 6) && !ui_size_listed(&labels, 7) && labels.as[7] == 6, "repeats: the top end too (+2 as +1)");
    check(ui_size_step(&labels, 1, 1) == 1, "zoom in: +1 is the end");
    make(11, nullptr, &labels);
    bool all = true;
    for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
    {
        all = all && ui_size_listed(&labels, i);
    }
    check(all && ui_size_step(&labels, -5, -1) == -5 && ui_size_step(&labels, 2, 1) == 2, "repeats: none at 11x; the ends stay");
}

static void test_saved_values()
{
    Settings settings;
    check(settings_init(&settings, piccolo_settings_table(), piccolo_settings_count()), "settings: the table is valid");
    check(piccolo_settings_ui_size_offset(&settings) == 0, "saved: AUTO by default");
    check(settings_get_enum(&settings, PICCOLO_INTERFACE_SIZE) == 5, "saved: AUTO is the sixth choice");
    const char* keys[8] = {"-5", "-4", "-3", "-2", "-1", "auto", "+1", "+2"};
    const int32_t offsets[8] = {-5, -4, -3, -2, -1, 0, 1, 2};
    for (uint32_t i = 0; i < 8; i++)
    {
        settings_set(&settings, SettingLayer::global, PICCOLO_INTERFACE_SIZE, keys[i]);   // as a file from before has it
        check(piccolo_settings_ui_size_offset(&settings) == offsets[i], "saved: each value reads its offset (the old ones the same)");
    }
    piccolo_settings_set_ui_size_offset(&settings, 2);
    check(std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "+2") == 0, "saved: +2 is written as +2");
    piccolo_settings_set_ui_size_offset(&settings, -9);
    check(piccolo_settings_ui_size_offset(&settings) == -5 && std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "-5") == 0,
          "saved: kept to -5 at the least, written as -5");
    piccolo_settings_set_ui_size_offset(&settings, 0);
    check(std::strcmp(settings_get(&settings, PICCOLO_INTERFACE_SIZE, nullptr), "auto") == 0, "saved: AUTO as auto");
    check(piccolo_settings_help_size_offset(&settings, 3) == -1, "help size: one step under UI SIZE by default (the old SMALL)");
    check(piccolo_settings_help_size_offset(&settings, 2) == 0, "help size: the default never under 2x (UI SIZE 2x: 2x)");
    check(piccolo_settings_help_size_offset(&settings, 1) == 0, "help size: the default at UI SIZE 1x: 1x, no bigger");
    settings_set(&settings, SettingLayer::global, PICCOLO_HELP_TEXT_SIZE, "small");
    check(piccolo_settings_help_size_offset(&settings, 2) == -1, "help size: one step under, picked, stays (2x: 1x)");
    settings_set(&settings, SettingLayer::global, PICCOLO_HELP_TEXT_SIZE, "normal");
    check(piccolo_settings_help_size_offset(&settings, 3) == 0, "help size: the old NORMAL is UI SIZE's");
    settings_set(&settings, SettingLayer::global, PICCOLO_HELP_TEXT_SIZE, "+2");
    check(piccolo_settings_help_size_offset(&settings, 3) == 2, "help size: two steps bigger");
}

static void test_size_steps()
{
    SizeStepLabels labels;
    // UI HELP SIZE's default at UI SIZE 2x, kept at 2x: its step reads 2X and is listed as NORMAL's.
    size_step_labels_make(2, "%dX", &labels);
    size_step_labels_set(&labels, 1, 2, "%dX");
    check(std::strcmp(labels.text[1], "2X") == 0 && labels.as[1] == 2 && labels.as[0] == 0,
          "size steps: the default kept at 2x reads 2X, listed once with the other 2X; 1X still listed");
    size_step_labels_make(3, "%dX", &labels);
    check(std::strcmp(labels.text[0], "1X") == 0 && std::strcmp(labels.text[2], "3X") == 0 && std::strcmp(labels.text[4], "5X") == 0,
          "size steps: named by the scale each gives");
    size_step_labels_make(2, "%dX", &labels);
    check(labels.scales[0] == 1 && labels.as[0] == 1 && labels.as[1] == 1, "size steps: never under 1x, the repeat listed once");
}

int main()
{
    test_labels();
    test_repeats();
    test_size_steps();
    test_saved_values();
    if (g_failures != 0)
    {
        std::printf("ui size labels: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("ui size labels: all checks passed\n");
    return 0;
}
