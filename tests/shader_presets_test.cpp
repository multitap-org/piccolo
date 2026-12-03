// Checks the shader presets' folders and list (shader_presets.h): the user's
// and the shipped ones together, the user's winning by name, the same file
// listed once, piccolo's own presets left out, each GPU path's folders.
//
// Usage: piccolo_shader_presets_test <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <string>
#include <vector>

#include "host_fs.h"
#include "shader_presets.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void write(const std::string& path)
{
    host_fs_make_directories(path.substr(0, path.rfind('/')).c_str());
    check(host_fs_write_file(path.c_str(), "x", 1), "test file written");
}

static std::string path_of(const std::vector<ShaderPresetFile>* presets, const char* name)
{
    std::string path;
    for (size_t i = 0; i < presets->size(); i++)
    {
        if ((*presets)[i].name == name)
        {
            path = (*presets)[i].path;
        }
    }
    return path;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_shader_presets_test <scratch folder>\n");
        return 1;
    }
    std::string root = std::string(argv[1]) + "/piccolo";
    std::string shipped = std::string(argv[1]) + "/shipped/";
    if (host_fs_exists((root + "/shaders/crt/lottes.slangp").c_str()))
    {
        host_fs_remove_file((root + "/shaders/crt/lottes.slangp").c_str());   // an earlier run's
    }
    write(shipped + "shaders/pass0.slangp");
    write(shipped + "shaders/presets/crt/geom.slangp");
    write(shipped + "shaders/presets/crt/lottes.slangp");
    write(shipped + "shaders/presets/stock.slangp");
    write(shipped + "shaders/gl/presets/lcd3x.glpreset");

    std::vector<std::string> folders;
    std::vector<ShaderPresetFile> presets;
    shader_presets_folders((root + "-none").c_str(), shipped.c_str(), false, &folders);
    shader_presets_list(&folders, ".slangp", 64, &presets);
    check(presets.size() == 3 && presets[0].name == "crt/geom.slangp" && presets[2].name == "stock.slangp",
          "no user folder: the shipped ones, by name");
    shader_presets_folders("", shipped.c_str(), false, &folders);
    check(folders.size() == 1, "no piccolo folder: the shipped one only");

    write(root + "/shaders/pass0.slangp");
    write(root + "/shaders/mine.slangp");
    write(root + "/shaders/crt/GEOM.slangp");
    write(root + "/shaders/presets/handheld/dot.slangp");
    write(root + "/shaders/presets/top.slangp");
    write(root + "/shaders/mine.glpreset");
    shader_presets_folders(root.c_str(), shipped.c_str(), false, &folders);
    shader_presets_list(&folders, ".slangp", 64, &presets);
    check(presets.size() == 6, "both together, each once");
    check(path_of(&presets, "mine.slangp") == root + "/shaders/mine.slangp", "the user's is there");
    check(path_of(&presets, "top.slangp") == root + "/shaders/presets/top.slangp" && path_of(&presets, "presets/top.slangp").empty(),
          "shaders/presets isn't listed twice");
    check(path_of(&presets, "handheld/dot.slangp") == root + "/shaders/presets/handheld/dot.slangp", "a folder down in shaders/presets");
    check(path_of(&presets, "crt/GEOM.slangp") == root + "/shaders/crt/GEOM.slangp" && path_of(&presets, "crt/geom.slangp").empty(),
          "the same name: the user's wins");
    check(path_of(&presets, "pass0.slangp").empty(), "piccolo's own presets aren't a choice");
    check(path_of(&presets, "crt/lottes.slangp") == shipped + "shaders/presets/crt/lottes.slangp", "the other shipped ones stay");
    shader_presets_list(&folders, ".slangp", 2, &presets);
    check(presets.size() == 2, "at most what fits");

    // A chosen shipped one, replaced by the user's later.
    write(root + "/shaders/crt/lottes.slangp");
    check(shader_presets_resolve(&folders, (shipped + "shaders/presets/crt/lottes.slangp").c_str()) ==
              root + "/shaders/crt/lottes.slangp",
          "chosen: read from the user's");
    std::string stock = shipped + "shaders/presets/stock.slangp";
    check(shader_presets_resolve(&folders, stock.c_str()) == stock, "chosen: else the shipped one");
    check(shader_presets_resolve(&folders, "/elsewhere/x.slangp") == "/elsewhere/x.slangp", "chosen: any other file as it is");

    shader_presets_folders(root.c_str(), shipped.c_str(), true, &folders);
    shader_presets_list(&folders, ".glpreset", 64, &presets);
    check(presets.size() == 2 && path_of(&presets, "mine.glpreset") == root + "/shaders/mine.glpreset", "OpenGL ES: its own");
    if (g_failures == 0)
    {
        std::printf("shader presets: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
