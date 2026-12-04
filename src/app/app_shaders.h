#pragma once

// Shader presets: loading the stages, the question when a preset is too
// slow (shader_check.h), and the preset picker.
// (app_shaders.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>
#include <vector>

#include "shader_param.h"

#include "file_picker.h"
#include "libretro.h"
#include "piccolo_settings.h"
#include "settings.h"
#include "vk_shader_chain.h"
#include "shader_check.h"
#include "shader_check_view.h"
#include "viewport.h"

struct App;

constexpr uint32_t SHADER_LAYER_COUNT = 4;   // global, core, folder, game (SHADER_LAYERS)

// Shader presets: what app_shaders.cpp keeps between frames (app->shaders).
struct AppShaders
{
    ShaderLibrary library = {};   // librashader, when it's there
    // piccolo's own presets (shaders/): pass 0, and the final scale per
    // filter (nearest, bilinear, sharp bilinear) when no preset is chosen.
    std::string   pass0_path;
    std::string   presets_folder;   // the curated presets (shaders/presets/): where CHOOSE opens
    std::vector<std::string> preset_folders;   // the user's, then the curated ones (shader_presets.h)
    std::string   scale_paths[3];
    std::vector<std::string> failed;   // presets that failed: not retried until the setting changes
    std::string   preset_seen;         // the preset setting those failures are for
    std::string   preset_file;      // the file it's read from (shader_presets_resolve)
    // A preset just applied that's too slow asks KEEP / REVERT
    // (shader_check.h). REVERT puts the preset setting of every layer
    // (global, core, game) back as it was before the change.
    ShaderCheck   check = {};
    uint64_t      check_asked_ms = 0;
    uint32_t      layers_start = UINT32_MAX;   // game_starts the layers below are from
    bool          layer_set[SHADER_LAYER_COUNT] = {};           // the preset setting in each layer now
    std::string   layer_value[SHADER_LAYER_COUNT];
    bool          revert_set[SHADER_LAYER_COUNT] = {};          // ... and before the change being checked
    std::string   revert_value[SHADER_LAYER_COUNT];
    bool          reverted = false;            // the next change is REVERT's: not checked
    float         pass0_applied[PICCOLO_PASS0_CONTROL_COUNT] = {};   // what pass 0's parameters hold
    float         profile_applied[PICCOLO_PROFILE_PARAM_COUNT] = {};  // the same for the color profile's
    std::vector<float> params_applied;        // what the preset's own parameters hold
    uint32_t      params_revision = 0;        // the settings they were read from
    bool          params_defaults = false;    // ...or the preset's own values (PARAMETERS compared)
    bool          params_stale = true;        // set them all (the preset was just loaded)
    std::string   params_shader;              // whose they are ("" : no preset, or none)
    bool          pass0_stale = true;         // set them all (pass 0 was just loaded)
    FilePicker  picker = {};   // CORE CONFIGURATION > SHADER > CHOOSE
    SettingLayer picker_scope = SettingLayer::global;   // where its pick goes
};

// The stages
void update_shader_stages(App* app, ViewportFilter filter, bool original, bool defaults);

// The slow preset question
bool shader_check_asking(const App* app);
void shader_check_answer(App* app, ShaderCheckChoice choice);
void shader_check_end(App* app);
void measure_shader_check(App* app);

// The preset picker
const char* shader_extension(const App* app);
const std::vector<ShaderParam>* shader_preset_params(const App* app);
void open_shader_picker(App* app, SettingLayer scope);
void shader_picker_apply(App* app, const FilePickerAction* action);
