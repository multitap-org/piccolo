// EDIT LAYOUT's SCOPE (touch_scopes.h): each layer's layout in one file, and
// which one plays.

#include "test_check.h"
#include "touch_scopes.h"

static bool holds(const SettingsFile* file, const char* section, const char* key, const char* value)
{
    const char* text = settings_file_get(file, section, key);
    return text != nullptr && std::string(text) == value;
}

int main()
{
    TouchScopes scopes;
    scopes.core = "snes9x";
    scopes.folder = "Hacks";
    scopes.game = "Pang [b]";
    SettingsFile store;
    settings_file_set(&store, "remote_below", "dpad.x", "1.0");   // a file from before there were scopes
    check(touch_scope_in_force(&store, &scopes, SettingLayer::game) == SettingLayer::global, "none of its own: GLOBAL's");

    settings_file_set(&store, TOUCH_ELEMENTS_SECTION, "1.shape", "ring");
    SettingsFile layout;
    touch_scope_read(&store, &scopes, SettingLayer::global, &layout);
    check(layout.sections.size() == 1 && holds(&layout, "remote_below", "dpad.x", "1.0"), "GLOBAL: the plain sections");
    settings_file_set(&layout, "remote_below", "dpad.x", "2.0");
    touch_scope_write(&store, &scopes, SettingLayer::game, &layout);
    settings_file_set(&layout, "remote_below", "dpad.x", "3.0");
    touch_scope_write(&store, &scopes, SettingLayer::core, &layout);
    check(holds(&store, "remote_below", "dpad.x", "1.0"), "a scope's layout leaves GLOBAL's alone");
    check(touch_scope_in_force(&store, &scopes, SettingLayer::game) == SettingLayer::game, "the game's plays");
    check(touch_scope_in_force(&store, &scopes, SettingLayer::folder) == SettingLayer::core, "up to the folder: the core's");

    // Through the file's text, brackets in the name and all.
    std::string text;
    settings_file_to_text(&store, nullptr, &text);
    SettingsFile again;
    settings_file_parse(&again, text.c_str(), text.size(), "test");
    touch_scope_read(&again, &scopes, SettingLayer::game, &layout);
    check(layout.sections.size() == 1 && holds(&layout, "remote_below", "dpad.x", "2.0"), "the game's comes back");

    touch_scope_drop(&again, &scopes, SettingLayer::global);
    check(holds(&again, TOUCH_ELEMENTS_SECTION, "1.shape", "ring"), "the global elements are in no scope");

    TouchScopes other = scopes;
    other.game = "Pang";
    check(touch_scope_in_force(&again, &other, SettingLayer::game) == SettingLayer::core, "another game of the core: the core's");
    other.core = "nestopia";
    check(touch_scope_in_force(&again, &other, SettingLayer::game) == SettingLayer::global, "another core: GLOBAL's");

    touch_scope_drop(&again, &scopes, SettingLayer::game);
    check(!touch_scope_has(&again, &scopes, SettingLayer::game) && touch_scope_has(&again, &scopes, SettingLayer::core),
          "RESET: only that scope's goes");
    return test_result("touch scopes");
}
