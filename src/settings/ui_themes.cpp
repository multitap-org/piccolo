#include "ui_themes.h"

#include <algorithm>

#include "piccolo_text.h"

// An HD theme (its palette has the HD font) says so in every list of themes
// (Andrés, 2026-12-15): "DOLPHIN WHITE (HD)".
static std::string shown_name(const char* name, const RetroUiPalette* palette, const Localization* strings)
{
    if (palette == nullptr || !palette->hd_font)
    {
        return name;
    }
    return std::string(name) + " " + piccolo_text(strings, Str::ui_theme_hd_suffix);
}

static bool choice_before(const UiThemeChoice& a, const UiThemeChoice& b)
{
    return a.name < b.name;
}

// The theme in `choices` the colors match: `preferred` (the one last picked
// or saved) when it does, since two themes may have the same colors, else
// the first. -1 if none.
static int32_t matching_theme(const Settings* settings, const std::vector<UiThemeChoice>* choices, const std::string* preferred)
{
    int32_t found = -1;
    for (size_t i = 0; i < choices->size(); i++)
    {
        if (!piccolo_settings_ui_palette_is(settings, (*choices)[i].palette))
        {
            continue;
        }
        if ((*choices)[i].name == *preferred)
        {
            return static_cast<int32_t>(i);
        }
        if (found < 0)
        {
            found = static_cast<int32_t>(i);
        }
    }
    return found;
}

void ui_themes_list(const Settings* settings, const Localization* strings, const std::vector<PiccoloThemeFile>* files,
                    const UiThemePick* pick, UiThemeLists* lists)
{
    lists->shipped.clear();
    lists->custom.clear();
    for (uint32_t i = 0; i < static_cast<uint32_t>(RetroUiTheme::count); i++)
    {
        UiThemeChoice choice = {};
        choice.name = piccolo_text(strings, piccolo_settings_ui_theme_name(static_cast<RetroUiTheme>(i)));
        choice.id = piccolo_ui_theme_id(static_cast<RetroUiTheme>(i));
        choice.palette = retro_ui_theme_palette(static_cast<RetroUiTheme>(i));
        choice.shown = shown_name(choice.name.c_str(), choice.palette, strings);
        lists->shipped.push_back(choice);
    }
    for (size_t i = 0; files != nullptr && i < files->size(); i++)
    {
        UiThemeChoice choice = {};
        choice.name = (*files)[i].name;
        choice.id = piccolo_ui_theme_file_id(&(*files)[i]);
        choice.palette = &(*files)[i].palette;
        choice.shown = shown_name(choice.name.c_str(), choice.palette, strings);
        if ((*files)[i].custom)
        {
            lists->custom.push_back(choice);
        }
        else
        {
            lists->shipped.push_back(choice);
        }
    }
    std::stable_sort(lists->shipped.begin(), lists->shipped.end(), choice_before);
    std::stable_sort(lists->custom.begin(), lists->custom.end(), choice_before);

    lists->shipped_current = matching_theme(settings, &lists->shipped, &pick->name);
    lists->custom_current = matching_theme(settings, &lists->custom, &pick->name);
    lists->on_custom = pick->custom || lists->shipped_current < 0;
    lists->theme_shown = lists->on_custom ? piccolo_text(strings, Str::preset_custom)
                                          : lists->shipped[static_cast<size_t>(lists->shipped_current)].shown.c_str();
    lists->custom_shown = "-";
    if (lists->on_custom)
    {
        lists->custom_shown = lists->custom_current >= 0
                                  ? lists->custom[static_cast<size_t>(lists->custom_current)].shown.c_str()
                              : lists->custom.empty() ? piccolo_text(strings, Str::ui_custom_theme_none)
                                                      : piccolo_text(strings, Str::ui_custom_theme_unsaved);
    }
}

bool ui_themes_apply(Settings* settings, const RetroUiPalette* palette, const char* id)
{
    bool changed = piccolo_settings_apply_ui_palette(settings, palette);
    if (id[0] != '\0')
    {
        changed = settings_set(settings, SettingLayer::global, PICCOLO_UI_THEME, id) || changed;
    }
    return changed;
}
