#include "ui_themes.h"

#include <algorithm>
#include <cctype>

#include <SDL3/SDL.h>

#include "host_fs.h"
#include "piccolo_text.h"
#include "retro_ui_theme.h"

// --- The colors as they are set now -----------------------------------------

void ui_themes_current_palette(const Settings* settings, RetroUiPalette* palette)
{
    *palette = *retro_ui_theme_palette(RetroUiTheme::blue);
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        *retro_ui_palette_flag(palette, i) = settings_get_bool(settings, retro_ui_palette_flag_key(i));
    }
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        *retro_ui_palette_color(palette, i) = settings_get_color(settings, retro_ui_palette_color_key(i));
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        int32_t level = settings_get_int(settings, retro_ui_palette_level_key(i));
        *retro_ui_palette_level(palette, i) = static_cast<uint32_t>(level < 0 ? 0 : (level > 100 ? 100 : level));
    }
}

bool ui_themes_palette_is(const Settings* settings, const RetroUiPalette* palette)
{
    RetroUiPalette current = {};
    ui_themes_current_palette(settings, &current);
    return retro_ui_palette_equal(palette, &current);
}

RetroUiTheme ui_themes_current(const Settings* settings)
{
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        if (ui_themes_palette_is(settings, retro_ui_theme_palette(static_cast<RetroUiTheme>(t))))
        {
            return static_cast<RetroUiTheme>(t);
        }
    }
    return RetroUiTheme::count;
}

bool ui_themes_apply_palette(Settings* settings, const RetroUiPalette* palette)
{
    bool ok = true;
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        ok = settings_set_bool(settings, SettingLayer::global, retro_ui_palette_flag_key(i),
                               retro_ui_palette_flag_value(palette, i)) && ok;
    }
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        ok = settings_set_color(settings, SettingLayer::global, retro_ui_palette_color_key(i),
                                retro_ui_palette_color_value(palette, i)) && ok;
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        ok = settings_set_int(settings, SettingLayer::global, retro_ui_palette_level_key(i),
                              static_cast<int32_t>(retro_ui_palette_level_value(palette, i))) && ok;
    }
    return ok;
}

// --- The built-in themes: names and ids -------------------------------------

Str ui_themes_name(RetroUiTheme theme)
{
    switch (theme)
    {
    case RetroUiTheme::blue:
        return Str::theme_blue;
    case RetroUiTheme::purple:
        return Str::theme_purple;
    case RetroUiTheme::zsnes:
        return Str::theme_zsnes;
    case RetroUiTheme::black:
        return Str::theme_black;
    case RetroUiTheme::gray8:
        return Str::theme_gray8;
    case RetroUiTheme::red8:
        return Str::theme_red8;
    case RetroUiTheme::gray16a:
        return Str::theme_gray16a;
    case RetroUiTheme::gray16b:
        return Str::theme_gray16b;
    case RetroUiTheme::xenon_white:
        return Str::theme_xenon_white;
    case RetroUiTheme::acid_black:
        return Str::theme_acid_black;
    case RetroUiTheme::dolphin_white:
        return Str::theme_dolphin_white;
    case RetroUiTheme::dolphin_black:
        return Str::theme_dolphin_black;
    case RetroUiTheme::gray32:
        return Str::theme_gray32;
    case RetroUiTheme::monolith_black:
        return Str::theme_monolith_black;
    case RetroUiTheme::black_hd:
        return Str::theme_black_hd;
    case RetroUiTheme::spice:
        return Str::theme_spice;
    case RetroUiTheme::count:
        break;
    }
    return Str::preset_custom;
}

std::string ui_themes_id(RetroUiTheme theme)
{
    switch (theme)
    {
    case RetroUiTheme::blue:
        return "blue";
    case RetroUiTheme::purple:
        return "purple";
    case RetroUiTheme::zsnes:
        return "zsnes";
    case RetroUiTheme::black:
        return "black";
    case RetroUiTheme::gray8:
        return "gray8";
    case RetroUiTheme::red8:
        return "red8";
    case RetroUiTheme::gray16a:
        return "gray16a";
    case RetroUiTheme::gray16b:
        return "gray16b";
    case RetroUiTheme::xenon_white:
        return "xenon_white";
    case RetroUiTheme::acid_black:
        return "acid_black";
    case RetroUiTheme::dolphin_white:
        return "dolphin_white";
    case RetroUiTheme::dolphin_black:
        return "dolphin_black";
    case RetroUiTheme::gray32:
        return "gray32";
    case RetroUiTheme::monolith_black:
        return "monolith_black";
    case RetroUiTheme::black_hd:
        return "black_hd";
    case RetroUiTheme::spice:
        return "spice";
    case RetroUiTheme::count:
        break;
    }
    return "blue";
}

std::string ui_themes_file_id(const UiThemeFile* theme)
{
    return "file:" + theme->file;
}

// --- Theme files ------------------------------------------------------------

static bool theme_name_before(const UiThemeFile& a, const UiThemeFile& b)
{
    return a.name < b.name;
}

// Adds `theme` to the list, or replaces the one of its kind with its name.
static void add_theme(std::vector<UiThemeFile>* themes, const UiThemeFile* theme)
{
    for (size_t t = 0; t < themes->size(); t++)
    {
        if ((*themes)[t].name == theme->name && (*themes)[t].custom == theme->custom)
        {
            (*themes)[t] = *theme;
            return;
        }
    }
    themes->push_back(*theme);
}

void ui_themes_load_directory(std::vector<UiThemeFile>* themes, const char* directory)
{
    int count = 0;
    char** files = SDL_GlobDirectory(directory, "*.cfg", 0, &count);
    for (int f = 0; files != nullptr && f < count; f++)
    {
        std::string file_name = files[f];
        std::string path = std::string(directory) + "/" + file_name;
        SettingsFile file = {};
        if (!settings_file_load(&file, path.c_str()) || file.sections.empty())
        {
            continue;
        }

        UiThemeFile theme = {};
        theme.path = path;
        theme.file = file_name;
        theme.custom = file_name.size() > 11 && file_name.compare(file_name.size() - 11, 11, "-custom.cfg") == 0;
        theme.palette = *retro_ui_theme_palette(RetroUiTheme::blue);
        const char* name = settings_file_get(&file, "", "name");
        if (name != nullptr && name[0] != '\0')
        {
            theme.name = name;
        }
        else
        {
            theme.name = file_name.substr(0, file_name.size() - 4);   // without ".cfg"
            for (size_t i = 0; i < theme.name.size(); i++)
            {
                theme.name[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(theme.name[i])));
            }
        }
        retro_ui_palette_read(&theme.palette, &file, path.c_str());

        add_theme(themes, &theme);
        SDL_Log("Theme %s from %s", theme.name.c_str(), path.c_str());
    }
    SDL_free(files);
    std::sort(themes->begin(), themes->end(), theme_name_before);
}

bool ui_themes_save(const Settings* settings, const char* name, const char* directory,
                    std::vector<UiThemeFile>* themes)
{
    UiThemeFile theme = {};
    theme.name = name;
    theme.custom = true;
    ui_themes_current_palette(settings, &theme.palette);

    // The file: the one a theme with this name came from, if it is in `directory`...
    std::string folder = std::string(directory) + "/";
    for (size_t t = 0; t < themes->size(); t++)
    {
        const std::string* path = &(*themes)[t].path;
        if ((*themes)[t].custom && (*themes)[t].name == theme.name && path->compare(0, folder.size(), folder) == 0)
        {
            theme.path = *path;
        }
    }
    // ...else <name>-custom.cfg: lower case letters and digits, "-" between
    // words, a number after the name if that file is taken.
    if (theme.path.empty())
    {
        std::string stem;
        for (size_t i = 0; i < theme.name.size(); i++)
        {
            unsigned char c = static_cast<unsigned char>(theme.name[i]);
            if (std::isalnum(c))
            {
                stem.push_back(static_cast<char>(std::tolower(c)));
            }
            else if (!stem.empty() && stem.back() != '-')
            {
                stem.push_back('-');
            }
        }
        while (!stem.empty() && stem.back() == '-')
        {
            stem.pop_back();
        }
        if (stem.empty())
        {
            stem = "theme";
        }
        theme.path = folder + stem + "-custom.cfg";
        for (int n = 2; host_fs_exists(theme.path.c_str()); n++)
        {
            theme.path = folder + stem + "-" + std::to_string(n) + "-custom.cfg";
        }
    }

    SettingsFile file = {};
    bool ok = settings_file_set(&file, "", "name", theme.name.c_str());
    ok = retro_ui_palette_write(&theme.palette, &file) && ok;
    if (!ok || !host_fs_make_directories(directory) ||
        !settings_file_save(&file, theme.path.c_str(), "piccolo interface theme, saved from SETTINGS > INTERFACE.\n"
                                                         "The keys are explained in themes/example.cfg next to piccolo."))
    {
        SDL_Log("Couldn't save the theme %s to %s", theme.name.c_str(), theme.path.c_str());
        return false;
    }
    size_t slash = theme.path.find_last_of('/');
    theme.file = slash == std::string::npos ? theme.path : theme.path.substr(slash + 1);
    SDL_Log("Theme %s saved to %s", theme.name.c_str(), theme.path.c_str());
    add_theme(themes, &theme);
    std::sort(themes->begin(), themes->end(), theme_name_before);
    return true;
}

// --- THEME's and CUSTOM THEME's lists ----------------------------------------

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
        if (!ui_themes_palette_is(settings, (*choices)[i].palette))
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

void ui_themes_list(const Settings* settings, const Localization* strings, const std::vector<UiThemeFile>* files,
                    const UiThemePick* pick, UiThemeLists* lists)
{
    lists->shipped.clear();
    lists->custom.clear();
    for (uint32_t i = 0; i < static_cast<uint32_t>(RetroUiTheme::count); i++)
    {
        UiThemeChoice choice = {};
        choice.name = piccolo_text(strings, ui_themes_name(static_cast<RetroUiTheme>(i)));
        choice.id = ui_themes_id(static_cast<RetroUiTheme>(i));
        choice.palette = retro_ui_theme_palette(static_cast<RetroUiTheme>(i));
        choice.shown = shown_name(choice.name.c_str(), choice.palette, strings);
        lists->shipped.push_back(choice);
    }
    for (size_t i = 0; files != nullptr && i < files->size(); i++)
    {
        UiThemeChoice choice = {};
        choice.name = (*files)[i].name;
        choice.id = ui_themes_file_id(&(*files)[i]);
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
    bool changed = ui_themes_apply_palette(settings, palette);
    if (id[0] != '\0')
    {
        changed = settings_set(settings, SettingLayer::global, PICCOLO_UI_THEME, id) || changed;
    }
    return changed;
}

RetroUiTheme ui_themes_next(Settings* settings)
{
    std::string current = settings_get_text(settings, PICCOLO_UI_THEME);
    uint32_t count = static_cast<uint32_t>(RetroUiTheme::count);
    uint32_t next = 0;
    for (uint32_t t = 0; t < count; t++)
    {
        next = ui_themes_id(static_cast<RetroUiTheme>(t)) == current ? (t + 1) % count : next;
    }
    RetroUiTheme theme = static_cast<RetroUiTheme>(next);
    ui_themes_apply_palette(settings, retro_ui_theme_palette(theme));
    settings_set(settings, SettingLayer::global, PICCOLO_UI_THEME, ui_themes_id(theme).c_str());
    return theme;
}

// --- The theme at start -----------------------------------------------------

// When the global settings set some interface colors but not others (a
// piccolo.cfg from before those were added), the missing ones come from the
// theme the saved ones match best, so a new theme color doesn't fall back to
// BLUE's inside another theme. Does nothing when no interface setting is
// saved. True if it set anything.
static bool complete_theme(Settings* settings)
{
    // How many saved values each theme agrees with.
    uint32_t saved = 0;
    uint32_t best_score = 0;
    RetroUiTheme best = RetroUiTheme::blue;
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        const RetroUiPalette* theme = retro_ui_theme_palette(static_cast<RetroUiTheme>(t));
        uint32_t score = 0;
        saved = 0;
        for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
        {
            const char* value = settings_get_layer(settings, SettingLayer::global, retro_ui_palette_color_key(i));
            uint32_t color = 0;
            if (value != nullptr && settings_color_from_text(value, &color))
            {
                saved++;
                score += (color | 0xFF000000u) == (retro_ui_palette_color_value(theme, i) | 0xFF000000u) ? 1u : 0u;
            }
        }
        for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
        {
            const char* key = retro_ui_palette_flag_key(i);
            if (settings_get_layer(settings, SettingLayer::global, key) != nullptr)
            {
                saved++;
                score += settings_get_bool(settings, key) == retro_ui_palette_flag_value(theme, i) ? 1u : 0u;
            }
        }
        if (score > best_score)
        {
            best_score = score;
            best = static_cast<RetroUiTheme>(t);
        }
    }
    if (saved == 0)
    {
        return false;
    }
    const RetroUiPalette* palette = retro_ui_theme_palette(best);
    bool changed = false;
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        const char* key = retro_ui_palette_color_key(i);
        if (settings_get_layer(settings, SettingLayer::global, key) == nullptr)
        {
            changed = settings_set_color(settings, SettingLayer::global, key, retro_ui_palette_color_value(palette, i)) ||
                      changed;
        }
    }
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        const char* key = retro_ui_palette_flag_key(i);
        if (settings_get_layer(settings, SettingLayer::global, key) == nullptr)
        {
            changed = settings_set_bool(settings, SettingLayer::global, key, retro_ui_palette_flag_value(palette, i)) || changed;
        }
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        const char* key = retro_ui_palette_level_key(i);
        if (settings_get_layer(settings, SettingLayer::global, key) == nullptr)
        {
            changed = settings_set_int(settings, SettingLayer::global, key,
                                       static_cast<int32_t>(retro_ui_palette_level_value(palette, i))) || changed;
        }
    }
    return changed;
}

// The palette of theme `id` (ui_theme's value). False, and BLUE, when no
// such theme is there (a file deleted since).
static bool theme_palette(const char* id, const std::vector<UiThemeFile>* themes, RetroUiPalette* palette)
{
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        if (ui_themes_id(static_cast<RetroUiTheme>(t)) == id)
        {
            *palette = *retro_ui_theme_palette(static_cast<RetroUiTheme>(t));
            return true;
        }
    }
    for (size_t i = 0; themes != nullptr && i < themes->size(); i++)
    {
        if (ui_themes_file_id(&(*themes)[i]) == id)
        {
            *palette = (*themes)[i].palette;
            return true;
        }
    }
    *palette = *retro_ui_theme_palette(RetroUiTheme::blue);
    return false;
}

// Whether piccolo.cfg itself sets any of the interface's colors, switches or levels.
static bool ui_keys_saved(const Settings* settings)
{
    std::vector<const char*> keys;
    piccolo_settings_ui_keys(&keys);
    for (size_t i = 0; i < keys.size(); i++)
    {
        if (settings_get_layer(settings, SettingLayer::global, keys[i]) != nullptr)
        {
            return true;
        }
    }
    return false;
}

// The theme the colors piccolo.cfg kept (before ui_theme) are: a built-in
// one (BLUE and PURPLE also as they were before buttons got a face of
// their own: today's), a theme file's, or "" for none.
static std::string kept_colors_theme(const Settings* settings, const std::vector<UiThemeFile>* themes)
{
    for (uint32_t t = 0; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        RetroUiTheme theme = static_cast<RetroUiTheme>(t);
        RetroUiPalette before = *retro_ui_theme_palette(theme);
        before.button_face = before.background;
        before.button_bottom = before.background;
        before.button_light = before.background;
        before.button_dark = before.background;
        bool old = (theme == RetroUiTheme::blue || theme == RetroUiTheme::purple) &&
                   ui_themes_palette_is(settings, &before);
        if (old || ui_themes_palette_is(settings, retro_ui_theme_palette(theme)))
        {
            return ui_themes_id(theme);
        }
    }
    for (size_t i = 0; i < themes->size(); i++)
    {
        if (ui_themes_palette_is(settings, &(*themes)[i].palette))
        {
            return ui_themes_file_id(&(*themes)[i]);
        }
    }
    return std::string();
}

void ui_themes_start(Settings* settings, std::vector<UiThemeFile>* themes, const char* themes_directory)
{
    if (settings_get_layer(settings, SettingLayer::global, PICCOLO_UI_THEME) == nullptr && ui_keys_saved(settings))
    {
        complete_theme(settings);
        std::string id = kept_colors_theme(settings, themes);
        const char* saved_name = "SAVED THEME";
        if (id.empty() && themes_directory != nullptr && themes_directory[0] != '\0' &&
            ui_themes_save(settings, saved_name, themes_directory, themes))
        {
            for (size_t i = 0; i < themes->size(); i++)
            {
                if ((*themes)[i].custom && (*themes)[i].name == saved_name)
                {
                    id = ui_themes_file_id(&(*themes)[i]);
                }
            }
        }
        if (!id.empty())
        {
            settings_set(settings, SettingLayer::global, PICCOLO_UI_THEME, id.c_str());
            SDL_Log("Interface: piccolo.cfg's colors are the theme %s from now on", id.c_str());
        }
    }
    const char* id = settings_get_text(settings, PICCOLO_UI_THEME);
    RetroUiPalette palette = {};
    if (!theme_palette(id, themes, &palette))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Interface: no theme %s, using BLUE", id);
    }
    ui_themes_apply_palette(settings, &palette);
}
