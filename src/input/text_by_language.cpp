#include "text_by_language.h"

#include <cstring>

#include <SDL3/SDL_stdinc.h>

bool text_by_language_read(TextByLanguage* text, const char* key, const SettingsFileEntry* entry)
{
    size_t length = std::strlen(key);
    if (entry->key == key)
    {
        text->text = entry->value;
        return true;
    }
    if (entry->key.compare(0, length, key) != 0 || entry->key.size() <= length + 1 || entry->key[length] != '.')
    {
        return false;
    }
    TextInLanguage other;
    other.language = entry->key.substr(length + 1);
    other.text = entry->value;
    text->others.push_back(other);
    return true;
}

const char* text_by_language(const TextByLanguage* text, const char* language)
{
    for (size_t i = 0; language != nullptr && language[0] != '\0' && i < text->others.size(); i++)
    {
        if (SDL_strcasecmp(text->others[i].language.c_str(), language) == 0)
        {
            return text->others[i].text.c_str();
        }
    }
    return text->text.c_str();
}
