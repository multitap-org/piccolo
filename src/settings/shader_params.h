#pragma once

// The chosen shader's own parameters: what the player set, kept per shader and
// by SCOPE in piccolo.cfg (settings.h's layers, each in its own section):
//
//   shader:crt/crt-easymode:GAMMA_INPUT = 2.4
//
// The shader is named by its file and the folder it is in, so a value follows
// it when the folders move. No GUI (tests/shader_params_test.cpp).

#include <string>

#include "settings.h"
#include "shader_param.h"

// "crt/crt-easymode" for ".../presets/crt/crt-easymode.slangp".
std::string shader_params_shader(const char* preset_path);

// The value at `scope`: the most specific layer up to it that has one, else
// the preset's. Within the parameter's limits.
float shader_params_value(const Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param);
bool  shader_params_set_here(const Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param);

// Sets it at `scope` (to the parameter's step and limits), or drops it there:
// the value below applies again.
void shader_params_set(Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param, float value);
void shader_params_reset(Settings* settings, SettingLayer scope, const std::string& shader, const ShaderParam* param);
// RESET held: dropped at every scope (GLOBAL and this game's), the preset's value applies again.
void shader_params_reset_every_scope(Settings* settings, const std::string& shader, const ShaderParam* param);

float shader_params_round(const ShaderParam* param, float value);   // the nearest step within the limits
bool  shader_params_usable(const ShaderParam* param);               // a range to move in (else it's only a title)
void  shader_params_text(const ShaderParam* param, float value, char* out, size_t size);   // decimals as its step has
