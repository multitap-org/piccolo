// Every HUD card with an action (hud_action.h), in every language: the title
// line says what happened, the second line the action ("o [START] ACCEPT",
// on touch "TAP AND HOLD HERE TO ACCEPT o"), and both fit the card's width
// unclipped with the longest keys a keyboard names (RETURN). Also the line's
// parts: the ring and the press id on every one.

#include <cstdio>
#include <cstring>
#include <string>

#include "hud_action.h"
#include "hud_view.h"
#include "localization.h"
#include "piccolo_text.h"
#include "pixel_font.h"

static int g_failures = 0;

static void check(bool ok, const char* what, const char* language)
{
    if (!ok)
    {
        std::printf("FAIL [%s] %s\n", language, what);
        g_failures++;
    }
}

static const char* const KEYS[] = {"START", "RETURN", "ENTER", "SPACE"};

static void check_card(HudCard card, const Localization* strings, HudAction action, const char* what, const char* language)
{
    for (uint32_t t = 0; t < 2; t++)
    {
        bool touch = t == 1;
        for (size_t k = 0; k < sizeof(KEYS) / sizeof(KEYS[0]); k++)
        {
            const char* key = KEYS[k];
            hud_action_line(&card, strings, action, key, touch, 0.0f, 1);
            char line[256] = {};
            std::snprintf(line, sizeof(line), "%s: \"%s %s\" / \"%s[%s]o %s\"", what, card.chip, card.title, card.before,
                          card.key, card.after);
            check(hud_view_card_fits(&card), line, language);
        }
    }
}

static void check_language(const Localization* strings, const char* language)
{
    // The link cable's card: [GBA 1] REQUESTING LINK CABLE  10.
    HudCard link = {};
    std::snprintf(link.chip, sizeof(link.chip), "%s", "GBA 1");
    std::snprintf(link.title, sizeof(link.title), "%s", piccolo_text(strings, Str::link_card_title));
    std::snprintf(link.corner, sizeof(link.corner), "%s", "10");
    check_card(link, strings, HudAction::accept, "link", language);

    // HOLD START TO REMAP's: [PORT 4] NEW: SN30 PRO  5 (a short pad name; long ones wrap, below).
    HudCard remap = {};
    std::snprintf(remap.chip, sizeof(remap.chip), piccolo_text(strings, Str::remap_card_port), 4u);
    std::snprintf(remap.title, sizeof(remap.title), piccolo_text(strings, Str::remap_card_title), "SN30 PRO");
    std::snprintf(remap.corner, sizeof(remap.corner), "%s", "5");
    check_card(remap, strings, HudAction::remap, "remap", language);

    // A long pad name wraps onto a second title line; the action below it.
    HudCard remap_long = remap;
    std::snprintf(remap_long.title, sizeof(remap_long.title), piccolo_text(strings, Str::remap_card_title),
                  "8BITDO ULTIMATE WIRELESS CONTROLLER");
    check_card(remap_long, strings, HudAction::remap, "remap, long name", language);
    char first[sizeof(HudCard::title)] = {};
    char second[sizeof(HudCard::title) + 4] = {};
    check(hud_view_card_title_lines(&remap_long, first, sizeof(first), second, sizeof(second)) == 2,
          "remap, long name: the title on two lines", language);

    // A pairing request's: <DEVICE> WANTS TO PAIR.
    HudCard pair = {};
    std::snprintf(pair.title, sizeof(pair.title), "%s %s", "PIXEL 8", piccolo_text(strings, Str::pair_wants));
    check_card(pair, strings, HudAction::accept, "pair", language);
}

int main(int argc, char** argv)
{
    if (argc < 2 || !pixel_font_init())
    {
        std::printf("FAIL usage: hud_action_test <lang folder>\n");
        return 1;
    }
    Localization strings = {};
    if (!localization_init(&strings, piccolo_strings_table(), static_cast<uint32_t>(Str::count)))
    {
        return 1;
    }

    // The line's parts: buttons, then touch.
    HudCard card = {};
    hud_action_line(&card, &strings, HudAction::accept, "START", false, 0.5f, HUD_PRESS_LINK);
    check(std::strcmp(card.key, "START") == 0 && std::strcmp(card.after, "ACCEPT") == 0 && card.before[0] == '\0',
          "buttons: o [START] ACCEPT", "en");
    check(card.hold && card.key_fill == 0.5f && card.press_id == HUD_PRESS_LINK, "buttons: the ring, its fill, the press id", "en");
    hud_action_line(&card, &strings, HudAction::remap, "START", true, 2.0f, HUD_PRESS_REMAP);
    check(std::strcmp(card.before, "TAP AND HOLD HERE TO REMAP") == 0 && card.key[0] == '\0' && card.after[0] == '\0',
          "touch: the finger's words, no key", "en");
    check(card.hold && card.key_fill == 1.0f && card.press_id == HUD_PRESS_REMAP, "touch: the ring, full at most", "en");

    check_language(&strings, "en");
    std::string path = std::string(argv[1]) + "/es.po";
    if (!localization_load_po(&strings, path.c_str(), "es"))
    {
        std::printf("FAIL could not read %s\n", path.c_str());
        return 1;
    }
    check_language(&strings, "es");

    if (g_failures == 0)
    {
        std::printf("hud action: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
