// strings_check: piccolo's UI text against its translations and its font
// (CTest). Catches drift: a key added to strings.txt but not translated, a
// translation for a key that no longer exists, a stale translation (its msgid
// is not the English text of strings.txt any more: the English changed and
// the translation still says the old thing), printf conversions that differ
// from the English (the loader refuses those), or a character the pixel font
// can't draw (it would show as a box).
//
// Usage: piccolo_strings_check <lang directory> <code>...
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "localization.h"
#include "piccolo_strings.h"
#include "host_utf8.h"
#include "pixel_font.h"

static int g_failures = 0;

// Every character of `text` has a glyph (line breaks aside).
static void check_glyphs(const char* text, const char* key, const char* language)
{
    const char* cursor = text;
    uint32_t codepoint = host_utf8_next(&cursor);
    while (codepoint != 0)
    {
        uint8_t rows[PIXEL_FONT_CELL_HEIGHT] = {};
        if (codepoint != '\n' && !pixel_font_glyph_rows(codepoint, rows))
        {
            std::printf("FAIL %s %s: U+%04X has no glyph in the pixel font\n", language, key, codepoint);
            g_failures++;
        }
        codepoint = host_utf8_next(&cursor);
    }
}

// One entry of a .po file as written: its key (msgctxt) and msgid.
struct PoKeyId
{
    std::string key;
    std::string id;
    uint32_t    line = 0;
};

// Appends the quoted string at `text`'s start ("..." with its backslash
// escapes, read as the loader reads them) to `out`.
static void append_quoted(const std::string* text, size_t start, std::string* out)
{
    size_t open = text->find('"', start);
    if (open == std::string::npos)
    {
        return;
    }
    for (size_t i = open + 1; i < text->size(); i++)
    {
        char c = (*text)[i];
        if (c == '"')
        {
            return;
        }
        if (c == '\\' && i + 1 < text->size())
        {
            i++;
            char escaped = (*text)[i];
            out->push_back(escaped == 'n' ? '\n' : escaped == 't' ? '\t' : escaped == 'r' ? '\r' : escaped);
            continue;
        }
        out->push_back(c);
    }
}

// Every msgctxt / msgid pair of the file (continuation lines appended to the
// field before them). False if it can't be read.
static bool read_po_ids(const char* path, std::vector<PoKeyId>* entries)
{
    FILE* file = std::fopen(path, "rb");
    if (file == nullptr)
    {
        return false;
    }
    std::string line;
    std::string* field = nullptr;   // the field a continuation line adds to
    PoKeyId entry;
    bool has_key = false;
    uint32_t number = 0;
    int c = 0;
    while (c != EOF)
    {
        line.clear();
        c = std::fgetc(file);
        while (c != EOF && c != '\n')
        {
            line.push_back(static_cast<char>(c));
            c = std::fgetc(file);
        }
        number++;
        if (line.compare(0, 8, "msgctxt ") == 0)
        {
            if (has_key)
            {
                entries->push_back(entry);
            }
            entry = PoKeyId{};
            entry.line = number;
            has_key = true;
            field = &entry.key;
            append_quoted(&line, 8, field);
        }
        else if (line.compare(0, 6, "msgid ") == 0)
        {
            field = has_key ? &entry.id : nullptr;
            if (field != nullptr)
            {
                append_quoted(&line, 6, field);
            }
        }
        else if (!line.empty() && line[0] == '"')
        {
            if (field != nullptr)
            {
                append_quoted(&line, 0, field);
            }
        }
        else
        {
            field = nullptr;   // msgstr, comments, blank lines
        }
    }
    if (has_key)
    {
        entries->push_back(entry);
    }
    std::fclose(file);
    return true;
}

// The .po's msgids against strings.txt's English: a key strings.txt no longer
// has, or a msgid that is not its English text any more (stale).
static void check_msgids(const char* path, const char* language, const LocalizedString* table, uint32_t count)
{
    std::vector<PoKeyId> entries;
    if (!read_po_ids(path, &entries))
    {
        std::printf("FAIL could not read %s\n", path);
        g_failures++;
        return;
    }
    for (size_t i = 0; i < entries.size(); i++)
    {
        const PoKeyId* entry = &entries[i];
        uint32_t id = count;
        for (uint32_t k = 0; k < count && id == count; k++)
        {
            id = entry->key == table[k].key ? k : count;
        }
        if (id == count)
        {
            std::printf("FAIL %s:%u: %s is not a key of strings.txt (a translation of a key that no longer exists)\n",
                        language, entry->line, entry->key.c_str());
            g_failures++;
        }
        else if (entry->id != table[id].english)
        {
            std::printf("FAIL %s:%u: %s is stale: msgid \"%s\", strings.txt says \"%s\"\n", language, entry->line,
                        entry->key.c_str(), entry->id.c_str(), table[id].english);
            g_failures++;
        }
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <lang directory> <code>...\n", argv[0]);
        return 2;
    }
    if (!pixel_font_init())
    {
        return 1;
    }

    const LocalizedString* table = piccolo_strings_table();
    uint32_t count = static_cast<uint32_t>(Str::count);
    Localization strings = {};
    if (!localization_init(&strings, table, count))
    {
        return 1;
    }
    for (uint32_t i = 0; i < count; i++)
    {
        check_glyphs(table[i].english, table[i].key, "en");
    }

    for (int i = 2; i < argc; i++)
    {
        const char* code = argv[i];
        std::string path = std::string(argv[1]) + "/" + code + ".po";
        if (!localization_load_po(&strings, path.c_str(), code))
        {
            std::printf("FAIL could not read %s\n", path.c_str());
            g_failures++;
            continue;
        }
        check_msgids(path.c_str(), code, table, count);
        // The loader keeps English for a translation whose printf conversions
        // differ from the English text's (it would be undefined behaviour in
        // snprintf): fail here so it is fixed, not silently shown in English.
        // The loader logs which entries; the log is in the test output.
        if (strings.refused > 0)
        {
            std::printf("FAIL %s: %u translation(s) refused, their printf conversions differ from English (see the log)\n",
                        code, strings.refused);
            g_failures++;
        }
        // Language names are shown in their own language: not translated.
        for (uint32_t id = 0; id < count; id++)
        {
            bool language_name = std::strncmp(table[id].key, "value_language_", 15) == 0 &&
                                 std::strcmp(table[id].key, "value_language_auto") != 0;
            if (strings.translations[id].empty() && !language_name)
            {
                std::printf("FAIL %s: %s is not translated\n", code, table[id].key);
                g_failures++;
            }
            check_glyphs(localization_get(&strings, id), table[id].key, code);
        }
    }

    if (g_failures == 0)
    {
        std::printf("strings: all checks passed (%u strings)\n", count);
        return 0;
    }
    std::printf("strings: %d check(s) failed\n", g_failures);
    return 1;
}
