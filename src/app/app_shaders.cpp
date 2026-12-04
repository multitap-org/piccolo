// Shader presets: loading the stages, the question when a preset is too
// slow (shader_check.h), and the preset picker.

#include "app_shaders.h"

#include "app.h"

#include <cstddef>
#include <cstring>

#include <SDL3/SDL.h>

#include "app_shell.h"
#include "core_session.h"
#include "frame_timing.h"
#include "host_fs.h"
#include "shader_params.h"
#include "shader_presets.h"
#include "video_output.h"

#include "app_files.h"

// --- The stages -------------------------------------------------------------

constexpr SettingLayer SHADER_LAYERS[SHADER_LAYER_COUNT] = {SettingLayer::global, SettingLayer::core, SettingLayer::folder,
                                                           SettingLayer::game};

// The preset setting as each layer holds it now (absent or a value).
static void shader_layers_read(const App* app, bool set[SHADER_LAYER_COUNT], std::string value[SHADER_LAYER_COUNT])
{
    for (uint32_t i = 0; i < SHADER_LAYER_COUNT; i++)
    {
        const char* text = settings_get_layer(&app->settings, SHADER_LAYERS[i], PICCOLO_VIDEO_SHADER_PRESET);
        set[i] = text != nullptr;
        value[i] = text != nullptr ? text : "";
    }
}

static bool shader_failed_before(const App* app, const std::string& path)
{
    for (size_t i = 0; i < app->shaders.failed.size(); i++)
    {
        if (app->shaders.failed[i] == path)
        {
            return true;
        }
    }
    return false;
}

// The presets this GPU path takes: librashader's .slangp on Vulkan, our own
// .glpreset on OpenGL ES (frontends-common's gl_shader_chain.h).
const char* shader_extension(const App* app)
{
    return app->shell.api == GpuApi::gl ? ".glpreset" : ".slangp";
}

// A preset chosen on the other path (the setting is shared) is left unused.
static bool shader_fits(const App* app, const std::string& path)
{
    const char* extension = shader_extension(app);
    size_t length = std::strlen(extension);
    return path.size() > length && SDL_strcasecmp(path.c_str() + path.size() - length, extension) == 0;
}

static void load_shader_stage(App* app, uint32_t stage, const std::string& path)
{
    if (video_output_stage_preset(&app->picture.video, stage) == path || shader_failed_before(app, path))
    {
        return;
    }
    if (!video_output_load_stage(&app->picture.video, &app->shaders.library, &app->shell, stage, path.c_str()))
    {
        app->shaders.failed.push_back(path);
    }
    if (stage == 0)
    {
        app->shaders.pass0_stale = true;
    }
    else
    {
        app->shaders.params_stale = true;
    }
}

// The chosen preset's own parameters, nullptr: none (no preset, the final
// scale in its place, or OpenGL ES's).
const std::vector<ShaderParam>* shader_preset_params(const App* app)
{
    if (app->shaders.preset_file.empty() || video_output_stage_preset(&app->picture.video, 1) != app->shaders.preset_file)
    {
        return nullptr;
    }
    return video_output_stage_params(&app->picture.video, 1);
}

// Gives the preset the values set for it (shader_params.h), only the ones that
// changed, and only after a change in the settings.
// `defaults`: PARAMETERS compared (ALTERNATE held): the preset's own values, not the settings'.
static void update_shader_params(App* app, bool defaults)
{
    const std::vector<ShaderParam>* params = shader_preset_params(app);
    if (params == nullptr)
    {
        app->shaders.params_shader.clear();
        return;
    }
    if (app->shaders.params_stale)
    {
        app->shaders.params_shader = shader_params_shader(app->shaders.preset_file.c_str());
        app->shaders.params_applied.clear();
        for (size_t i = 0; i < params->size(); i++)
        {
            app->shaders.params_applied.push_back((*params)[i].initial);   // as loaded
        }
    }
    else if (app->shaders.params_revision == app->settings.revision && app->shaders.params_defaults == defaults)
    {
        return;
    }
    app->shaders.params_defaults = defaults;
    app->shaders.params_stale = false;
    app->shaders.params_revision = app->settings.revision;
    for (size_t i = 0; i < params->size() && i < app->shaders.params_applied.size(); i++)
    {
        const ShaderParam* param = &(*params)[i];
        float value = defaults ? param->initial : shader_params_value(&app->settings, SettingLayer::game, app->shaders.params_shader, param);
        if (value != app->shaders.params_applied[i])
        {
            video_output_set_param(&app->picture.video, &app->shaders.library, &app->shell, 1, param->name.c_str(), value);
            app->shaders.params_applied[i] = value;
        }
    }
}

// Loads what each shader stage should hold when it changes: stage 0 = pass 0,
// stage 1 = the preset setting, or piccolo's final scale for `filter` when
// there's none (or it failed). Then pass 0's parameters from the settings,
// only the ones that changed (`original`: as with COLOR off; `defaults`: the
// preset's parameters at their own values). A preset that fails isn't retried every frame.
void update_shader_stages(App* app, ViewportFilter filter, bool original, bool defaults)
{
    // Vulkan's presets need librashader; OpenGL ES's are ours.
    if (app->shell.api == GpuApi::vulkan && !app->shaders.library.loaded)
    {
        return;
    }
    const char* preset = settings_get_text(&app->settings, PICCOLO_VIDEO_SHADER_PRESET);
    // A preset applied while this game runs is checked for speed; the one a
    // game starts with (its core / game layers) isn't: that's not a change
    // made now, and there's nothing to revert to.
    bool new_game = app->shaders.layers_start != app->files.game_starts;
    if (new_game || app->shaders.preset_seen != preset)
    {
        if (!new_game && preset[0] != '\0' && !app->shaders.reverted)
        {
            // Changed again while a check runs: REVERT still goes back to
            // before the first change (the last preset that was fine).
            if (app->shaders.check.state == ShaderCheckState::idle)
            {
                for (uint32_t i = 0; i < SHADER_LAYER_COUNT; i++)
                {
                    app->shaders.revert_set[i] = app->shaders.layer_set[i];
                    app->shaders.revert_value[i] = app->shaders.layer_value[i];
                }
            }
            shader_check_start(&app->shaders.check);
        }
        else
        {
            shader_check_stop(&app->shaders.check);
        }
        shader_layers_read(app, app->shaders.layer_set, app->shaders.layer_value);
        app->shaders.layers_start = app->files.game_starts;
        app->shaders.reverted = false;
    }
    if (app->shaders.preset_seen != preset)
    {
        app->shaders.preset_seen = preset;   // a new choice: everything may be tried again
        app->shaders.preset_file = shader_presets_resolve(&app->shaders.preset_folders, preset);   // the user's of that name wins
        app->shaders.failed.clear();
    }
    load_shader_stage(app, 0, app->shaders.pass0_path);
    const std::string* scale = &app->shaders.scale_paths[static_cast<uint32_t>(filter)];
    if (preset[0] != '\0' && shader_fits(app, app->shaders.preset_seen) &&
        !shader_failed_before(app, app->shaders.preset_file))
    {
        load_shader_stage(app, 1, app->shaders.preset_file);
    }
    else
    {
        load_shader_stage(app, 1, *scale);
    }
    update_shader_params(app, defaults);

    if (!video_output_stage_loaded(&app->picture.video, 0))
    {
        return;
    }
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        float value = piccolo_pass0_value(&app->settings, i, original);
        if (app->shaders.pass0_stale || value != app->shaders.pass0_applied[i])
        {
            video_output_set_param(&app->picture.video, &app->shaders.library, &app->shell, 0, PICCOLO_PASS0_CONTROLS[i].param, value);
            app->shaders.pass0_applied[i] = value;
        }
    }
    float profile[PICCOLO_PROFILE_PARAM_COUNT] = {};
    piccolo_color_profile_params(&app->settings, original, profile);
    for (uint32_t i = 0; i < PICCOLO_PROFILE_PARAM_COUNT; i++)
    {
        if (app->shaders.pass0_stale || profile[i] != app->shaders.profile_applied[i])
        {
            video_output_set_param(&app->picture.video, &app->shaders.library, &app->shell, 0, PICCOLO_PROFILE_PARAM_NAMES[i], profile[i]);
            app->shaders.profile_applied[i] = profile[i];
        }
    }
    app->shaders.pass0_stale = false;
}

// --- The slow preset question -----------------------------------------------

// The slow shader question is up (shader_check.h).
bool shader_check_asking(const App* app)
{
    return app->shaders.check.state == ShaderCheckState::asking;
}

// KEEP: nothing changes. REVERT: every layer's preset setting as before the
// change, saved. Either way the check is over until the next change.
void shader_check_answer(App* app, ShaderCheckChoice choice)
{
    shader_check_stop(&app->shaders.check);
    if (choice != ShaderCheckChoice::revert)
    {
        return;
    }
    for (uint32_t i = 0; i < SHADER_LAYER_COUNT; i++)
    {
        if (app->shaders.revert_set[i])
        {
            settings_set(&app->settings, SHADER_LAYERS[i], PICCOLO_VIDEO_SHADER_PRESET, app->shaders.revert_value[i].c_str());
        }
        else
        {
            settings_reset(&app->settings, SHADER_LAYERS[i], PICCOLO_VIDEO_SHADER_PRESET);
        }
    }
    app->shaders.reverted = true;
    save_settings(app);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Shader preset too slow: reverted");
}

// The running game ends or is replaced: the question can't outlive it. This
// must come BEFORE update_settings_context switches the core and game layers,
// or the revert would write the old preset into the new game's settings
// (widget_left's own revert then finds the check stopped and does nothing).
void shader_check_end(App* app)
{
    if (shader_check_asking(app))
    {
        shader_check_answer(app, ShaderCheckChoice::revert);
    }
}

// Once per loop that ran core frames: times the loop for the check. The
// target is a display refresh in Vsync timing (each loop presents one), a
// core frame in Exact. Fast forward is fast on purpose: not a sample.
void measure_shader_check(App* app)
{
    const FrameTiming* timing = &app->session.timing;
    double hz = timing->effective == TimingMode::vsync ? timing->display_hz : timing->core_fps;
    if (hz <= 0.0)
    {
        return;
    }
    bool sample = !core_session_fast_forwarding(&app->session);
    if (shader_check_loop(&app->shaders.check, sample, SDL_GetTicksNS(), 1e9 / hz))
    {
        app->shaders.check_asked_ms = SDL_GetTicks();
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Shader preset too slow: %.1f fps, target %.1f",
                    1e9 / app->shaders.check.measured_ns, hz);
    }
}

// --- The preset picker ------------------------------------------------------

// CORE CONFIGURATION > SHADER > CHOOSE: the picker opens in the
// chosen preset's folder, else in the curated presets. What's picked goes to
// `scope`, the scope the QUICK MENU's SHADER tab edits.
void open_shader_picker(App* app, SettingLayer scope)
{
    std::string folder = settings_get_at(&app->settings, scope, PICCOLO_VIDEO_SHADER_PRESET, nullptr);
    size_t slash = folder.find_last_of("/\\");
    folder = slash == std::string::npos || !shader_fits(app, folder) ? app->shaders.presets_folder
                                                                      : folder.substr(0, slash);
    if (!host_fs_exists(folder.c_str()))
    {
        folder = app->shaders.presets_folder;
    }
    app->shaders.picker_scope = scope;
    file_picker_open_shader(&app->shaders.picker, folder.c_str(), shader_extension(app));
    // FOLDER also offers the user's shaders and the curated ones.
    if (!app->paths.root.empty())
    {
        app->shaders.picker.game_folders.push_back(app->paths.root + "/shaders");
    }
    app->shaders.picker.game_folders.push_back(app->shaders.presets_folder);
}

// CORE CONFIGURATION > SHADER > CHOOSE's picker (drawn over that window):
// the pick goes to the scope it was opened for, and is saved (App's).
void shader_picker_apply(App* app, const FilePickerAction* action)
{
    FilePickerChoice choice = {};
    if (!file_picker_apply(&app->shaders.picker, action, &app->game.catalog, &choice))
    {
        return;
    }
    // NONE: no preset at this scope. Globally that's the default; a core or
    // game says it explicitly, so a global preset doesn't apply there.
    SettingLayer scope = app->shaders.picker_scope;
    if (choice.content_path[0] != '\0' || scope != SettingLayer::global)
    {
        settings_set(&app->settings, scope, PICCOLO_VIDEO_SHADER_PRESET, choice.content_path);
    }
    else
    {
        settings_reset(&app->settings, scope, PICCOLO_VIDEO_SHADER_PRESET);
    }
    save_settings(app);
}
