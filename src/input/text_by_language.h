#pragma once

// A text of one of piccolo's own .cfg files that can say itself in several
// languages: "name = SNES CONTROLLER" and "name.es = MANDO DE SNES" (the
// controllers' drawings, the remapper's presets). No GUI.

#include <string>
#include <vector>

#include "settings_file.h"

struct TextInLanguage
{
    std::string language;   // the code ("es"); case doesn't matter
    std::string text;
};

struct TextByLanguage
{
    std::string                 text;     // "name = ...": every language with none of its own ("" none)
    std::vector<TextInLanguage> others;   // "name.<language code> = ..."
};

// Takes the entry if it is `key` or `key`.<language code>. False: another key's.
bool text_by_language_read(TextByLanguage* text, const char* key, const SettingsFileEntry* entry);

// In `language` (a code; nullptr or "" none), else the plain one; "" if it has neither.
const char* text_by_language(const TextByLanguage* text, const char* language);
