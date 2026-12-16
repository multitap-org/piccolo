#include "shader_params.h"

#include <cmath>
#include <cstdio>

std::string shader_params_shader(const char* preset_path)
{
    std::string path = preset_path;
    for (size_t i = 0; i < path.size(); i++)
    {
        path[i] = path[i] == '\\' ? '/' : path[i];
    }
    size_t slash = path.find_last_of('/');
    size_t folder = slash == std::string::npos || slash == 0 ? std::string::npos : path.find_last_of('/', slash - 1);
    std::string name = folder == std::string::npos ? path : path.substr(folder + 1);
    size_t dot = name.find_last_of('.');
    name = dot == std::string::npos ? name : name.substr(0, dot);
    for (size_t i = 0; i < name.size(); i++)
    {
        // What the settings file reads as its own.
        name[i] = name[i] == '=' || name[i] == '#' || name[i] == ';' || name[i] == '[' || name[i] == ']' ? '_' : name[i];
    }
    return name;
}

static std::string key_of(const std::string& shader, const ShaderParam* param)
{
    return "shader:" + shader + ":" + param->name;
}

// The layer's section in the file, nullptr: it isn't there (no core, no game).
static const char* section_of(const Settings* settings, SettingLayer layer)
{
    switch (layer)
    {
    case SettingLayer::global:
        return "";
    case SettingLayer::core:
        return settings->core_section.empty() ? nullptr : settings->core_section.c_str();
    case SettingLayer::folder:
        return settings->folder_section.empty() ? nullptr : settings->folder_section.c_str();
    case SettingLayer::game:
        return settings->game_section.empty() ? nullptr : settings->game_section.c_str();
    case SettingLayer::defaults:
        break;
    }
    return nullptr;
}

static bool read_layer(const Settings* settings, SettingLayer layer, const std::string& key, float* value)
{
    const char* section = section_of(settings, layer);
    const char* text = section != nullptr ? settings_file_get(&settings->file, section, key.c_str()) : nullptr;
    double number = 0.0;
    if (text == nullptr || !settings_parse_real(text, &number))
    {
        return false;
    }
    *value = static_cast<float>(number);
    return true;
}

float shader_params_value(const Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param)
{
    const SettingLayer layers[4] = {SettingLayer::game, SettingLayer::folder, SettingLayer::core, SettingLayer::global};
    uint32_t first = scope == SettingLayer::game ? 0 : scope == SettingLayer::folder ? 1 : scope == SettingLayer::core ? 2 : 3;
    std::string key = key_of(shader, param);
    for (uint32_t i = first; i < 4; i++)
    {
        float value = 0.0f;
        if (read_layer(settings, layers[i], key, &value))
        {
            return value < param->minimum ? param->minimum : value > param->maximum ? param->maximum : value;
        }
    }
    return param->initial;
}

bool shader_params_set_here(const Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param)
{
    float value = 0.0f;
    return read_layer(settings, scope, key_of(shader, param), &value);
}

void shader_params_set(Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param, float value)
{
    const char* section = section_of(settings, scope);
    if (section == nullptr)
    {
        return;
    }
    char text[48];
    shader_params_text(param, shader_params_round(param, value), text, sizeof(text));
    settings_file_set(&settings->file, section, key_of(shader, param).c_str(), text);
    settings->dirty = true;
    settings->revision++;
}

void shader_params_reset(Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param)
{
    const char* section = section_of(settings, scope);
    if (section != nullptr && settings_file_remove(&settings->file, section, key_of(shader, param).c_str()))
    {
        settings->dirty = true;
        settings->revision++;
    }
}

void shader_params_reset_every_scope(Settings* settings, const std::string& shader, const ShaderParam* param)
{
    const SettingLayer layers[] = {SettingLayer::global, SettingLayer::core, SettingLayer::folder, SettingLayer::game};
    for (size_t i = 0; i < sizeof(layers) / sizeof(layers[0]); i++)
    {
        shader_params_reset(settings, layers[i], shader, param);
    }
}

float shader_params_round(const ShaderParam* param, float value)
{
    if (param->step > 0.0f)
    {
        value = param->minimum + std::round((value - param->minimum) / param->step) * param->step;
    }
    return value < param->minimum ? param->minimum : value > param->maximum ? param->maximum : value;
}

bool shader_params_usable(const ShaderParam* param)
{
    return param->maximum > param->minimum && param->step > 0.0f;
}

void shader_params_text(const ShaderParam* param, float value, char* out, size_t size)
{
    // The decimals its steps need (from the minimum on), four at most.
    int decimals = 0;
    float step = param->step;
    float base = param->minimum;
    while (decimals < 4 && (std::fabs(step - std::round(step)) > 0.001f || std::fabs(base - std::round(base)) > 0.001f))
    {
        step *= 10.0f;
        base *= 10.0f;
        decimals++;
    }
    std::snprintf(out, size, "%.*f", decimals, static_cast<double>(value));
}
