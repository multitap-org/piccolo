// Checks the shaders' own parameters: the values the player set, by shader and
// by SCOPE (shader_params.h), and the order they are listed in
// (frontends-common's shader_param.h).
//
// Usage: piccolo_shader_params_test <scratch directory>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "host_fs.h"
#include "piccolo_settings.h"
#include "shader_params.h"
#include "test_check.h"

static bool near(float a, float b)
{
    return std::fabs(a - b) < 0.0001f;
}

static ShaderParam make(const char* name, float initial, float minimum, float maximum, float step)
{
    ShaderParam param;
    param.name = name;
    param.initial = initial;
    param.minimum = minimum;
    param.maximum = maximum;
    param.step = step;
    return param;
}

static void test_values(const std::string& folder)
{
    std::string shader_a = shader_params_shader("/x/presets/crt/crt-easymode.slangp");
    std::string shader_b = shader_params_shader("C:\\y\\handheld\\crt-easymode.slangp");
    const char* a = shader_a.c_str();
    const char* b = shader_b.c_str();
    check(shader_a == "crt/crt-easymode" && shader_b == "handheld/crt-easymode", "the shader's name: its folder and file");
    check(shader_params_shader("/x/a=b/c[1].slangp") == "a_b/c_1_", "nothing the file would read as its own");

    Settings settings;
    settings_init(&settings, piccolo_settings_table(), piccolo_settings_count());
    settings_set_context(&settings, "mgba", "A GAME");
    ShaderParam param = make("GAMMA", 2.0f, 0.5f, 5.0f, 0.1f);
    const SettingLayer global = SettingLayer::global;
    const SettingLayer core = SettingLayer::core;
    const SettingLayer game = SettingLayer::game;
    check(near(shader_params_value(&settings, game, a, &param), 2.0f), "nothing set: the shader's own");
    uint32_t revision = settings.revision;
    shader_params_set(&settings, global, a, &param, 3.14f);
    check(near(shader_params_value(&settings, game, a, &param), 3.1f), "global: to its step, everywhere");
    check(settings.dirty && settings.revision != revision, "a change counts");
    shader_params_set(&settings, game, a, &param, 99.0f);
    check(near(shader_params_value(&settings, game, a, &param), 5.0f), "game: within its limits");
    check(near(shader_params_value(&settings, core, a, &param), 3.1f), "the core's isn't touched");
    check(shader_params_set_here(&settings, game, a, &param) && !shader_params_set_here(&settings, core, a, &param), "set here");
    check(near(shader_params_value(&settings, game, b, &param), 2.0f), "another shader has its own");

    // Saved and read again.
    std::string path = folder + "/piccolo.cfg";
    check(piccolo_settings_save(&settings, path.c_str()), "saved");
    Settings again;
    settings_init(&again, piccolo_settings_table(), piccolo_settings_count());
    settings_load(&again, path.c_str());
    settings_set_context(&again, "mgba", "A GAME");
    check(near(shader_params_value(&again, game, a, &param), 5.0f) && near(shader_params_value(&again, global, a, &param), 3.1f),
          "read again");
    settings_set_context(&again, "mgba", "OTHER");
    check(near(shader_params_value(&again, game, a, &param), 3.1f), "another game: the global one");

    shader_params_reset(&settings, game, a, &param);
    check(near(shader_params_value(&settings, game, a, &param), 3.1f), "reset: the one below");
    shader_params_reset(&settings, global, a, &param);
    check(near(shader_params_value(&settings, game, a, &param), 2.0f), "reset: the shader's own");

    // The folder's, between the core's and the game's.
    const SettingLayer dir = SettingLayer::folder;
    settings_set_context(&settings, "mgba", "A GAME", "GBA");
    shader_params_set(&settings, core, a, &param, 1.0f);
    shader_params_set(&settings, dir, a, &param, 3.0f);
    check(near(shader_params_value(&settings, game, a, &param), 3.0f) && near(shader_params_value(&settings, core, a, &param), 1.0f),
          "the folder's wins over the core's");
    shader_params_set(&settings, game, a, &param, 4.0f);
    check(near(shader_params_value(&settings, game, a, &param), 4.0f) && near(shader_params_value(&settings, dir, a, &param), 3.0f),
          "the game's over both");
    shader_params_reset(&settings, core, a, &param);
    // RESET ALL: only the scope being edited (Andrés, 2026-12-17).
    shader_params_reset(&settings, game, a, &param);
    check(near(shader_params_value(&settings, game, a, &param), 3.0f) && shader_params_set_here(&settings, dir, a, &param),
          "reset: off GAME only, the folder's applies");

    settings_set_context(&settings, "", "");
    shader_params_set(&settings, game, a, &param, 1.0f);
    check(near(shader_params_value(&settings, game, a, &param), 2.0f), "no game: nothing set");
}

static void test_text()
{
    char text[48];
    ShaderParam param = make("A", 0.0f, 0.0f, 1.0f, 0.05f);
    shader_params_text(&param, 0.3f, text, sizeof(text));
    check(std::strcmp(text, "0.30") == 0, "two decimals");
    param = make("A", 0.0f, 0.0f, 10.0f, 1.0f);
    shader_params_text(&param, 7.0f, text, sizeof(text));
    check(std::strcmp(text, "7") == 0, "whole");
    param = make("A", 0.0f, 0.25f, 10.0f, 1.0f);
    shader_params_text(&param, 1.25f, text, sizeof(text));
    check(std::strcmp(text, "1.25") == 0, "the minimum's decimals too");
    check(!shader_params_usable(&param) == false, "a range");
    param = make("TITLE", 0.0f, 0.0f, 0.0f, 0.0f);
    check(!shader_params_usable(&param), "no range: a title");
}

static void write(const std::string& path, const char* text)
{
    std::FILE* file = std::fopen(path.c_str(), "wb");
    check(file != nullptr, "test file");
    if (file != nullptr)
    {
        std::fputs(text, file);
        std::fclose(file);
    }
}

static void test_order(const std::string& folder)
{
    write(folder + "/one.slang", "#version 450\n#pragma parameter ZED \"Zed\" 1 0 2 0.1\n#include \"shared.inc\"\n");
    write(folder + "/shared.inc", "  #pragma parameter MID \"Mid\" 1 0 2 0.1\n");
    write(folder + "/two.slang", "#pragma parameter ALPHA \"A\" 1 0 2 0.1\n#pragma parameter ZED \"Zed\" 1 0 2 0.1\n");
    write(folder + "/base.slangp", "shaders = 2\nshader0 = \"one.slang\"\nshader0_x = no\nshader1 = two.slang\n");
    write(folder + "/top.slangp", "#reference \"base.slangp\"\nZED = 2\n");
    std::vector<ShaderParam> params;
    const char* names[] = {"NOWHERE", "ALPHA", "MID", "ZED"};
    for (uint32_t i = 0; i < 4; i++)
    {
        params.push_back(make(names[i], 0.0f, 0.0f, 1.0f, 0.1f));
    }
    shader_params_sort(&params, (folder + "/top.slangp").c_str());
    check(params.size() == 4 && params[0].name == "ZED" && params[1].name == "MID" && params[2].name == "ALPHA" &&
              params[3].name == "NOWHERE",
          "the order the passes declare them");
    // A preset in another folder that names the same one by its absolute path.
    std::string elsewhere = folder + "/elsewhere";
    check(host_fs_make_directories(elsewhere.c_str()), "another folder");
    char absolute[1024] = {};
    check(host_fs_canonical(folder.c_str(), absolute, sizeof(absolute)), "the folder's absolute path");
    write(elsewhere + "/top.slangp", (std::string("#reference \"") + absolute + "/base.slangp\"\n").c_str());
    shader_params_sort(&params, (elsewhere + "/top.slangp").c_str());
    check(params.size() == 4 && params[0].name == "ZED" && params[1].name == "MID" && params[2].name == "ALPHA" &&
              params[3].name == "NOWHERE",
          "an absolute #reference is followed too");
    write(folder + "/loop.slangp", "#reference \"loop.slangp\"\n");
    shader_params_sort(&params, (folder + "/loop.slangp").c_str());
    check(params.size() == 4, "a preset that names itself ends");
}

int main(int argc, char** argv)
{
    if (argc < 2 || !host_fs_make_directories(argv[1]))
    {
        std::printf("usage: %s <scratch directory>\n", argv[0]);
        return 2;
    }
    std::string folder = argv[1];
    test_values(folder);
    test_text();
    test_order(folder);
    return test_result("shader params");
}
