#pragma once

// Where shader presets come from, and the list made of them (no GUI;
// tests/shader_presets_test.cpp).
//
//   the user's    <piccolo's folder>/shaders, created empty and never written
//                 to; also its presets/ (and gl/, gl/presets/ with OpenGL ES)
//   the shipped   shaders/presets (OpenGL ES: shaders/gl/presets) among the
//                 files that come with piccolo: an update replaces them
//
// One list shows both. A preset of the user's with a shipped one's name
// ("crt/x.slangp") takes its place (Andrés, 2026-12-03).

#include <cstddef>
#include <string>
#include <vector>

struct ShaderPresetFile
{
    std::string name;   // under its folder: "crt/crt-geom.slangp"
    std::string path;
};

// The folders to look in, the first ones winning. `root`: piccolo's folder
// ("" : none); `shipped`: the shipped files' folder, ending with a separator.
void shader_presets_folders(const char* root, const char* shipped, bool gl, std::vector<std::string>* folders);

// Every preset ending in `extension` (any case) in those folders and one
// folder down, by name, at most `max`.
void shader_presets_list(const std::vector<std::string>* folders, const char* extension, size_t max,
                         std::vector<ShaderPresetFile>* presets);

// The file a chosen preset is read from: the user's with the same name when
// `path` is a shipped one that has it, else `path`.
std::string shader_presets_resolve(const std::vector<std::string>* folders, const char* path);
