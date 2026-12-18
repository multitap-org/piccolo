#include "web_shell.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "host_log.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"

// The schema has every text in the app's language, the help too.
static const size_t DOCUMENT_SIZES[WEB_SHELL_DOCUMENTS] = {128 * 1024, 64 * 1024, 16 * 1024};
static const char* const DOCUMENT_NAMES[WEB_SHELL_DOCUMENTS] = {"schema", "values", "live"};

// In SETTINGS_SCOPE_LAYERS' order, which is the commands' numbers.
static const char* const SCOPE_IDS[SETTINGS_SCOPES] = {"global", "core", "folder", "game"};

// GENERAL's MEASURE AGAIN, an action row.
static const char* const ACTION_MEASURE_AGAIN = "rewind_measure_again";

// NETWORK's two lines that are only read.
static const char* const INFO_DEVICE_ID = "net_device_id";
static const char* const INFO_BEACON_STATUS = "net_beacon_status";

static WebShell* g_attached = nullptr;   // the exported functions carry no state of their own

void web_shell_attach(WebShell* shell)
{
    g_attached = shell;
}

WebShell* web_shell_attached()
{
    return g_attached;
}

void web_shell_init(WebShell* shell, const SettingsLayoutSystem* system)
{
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        shell->buffers[i].resize(DOCUMENT_SIZES[i] * 2);
        web_document_init(&shell->documents[i], shell->buffers[i].data(), shell->buffers[i].data() + DOCUMENT_SIZES[i],
                          DOCUMENT_SIZES[i]);
    }
    // Page by page (Andrés): the others join as their special rows are written too.
    std::vector<SettingsLayoutRow> all;
    settings_layout(system, &all);
    shell->rows.clear();
    for (size_t i = 0; i < all.size(); i++)
    {
        if (std::strcmp(all[i].page, "general") == 0 || std::strcmp(all[i].page, "network") == 0)
        {
            shell->rows.push_back(all[i]);
        }
    }
}

// The layer a page's rows are at: the app's SCOPE, or GLOBAL on a page where
// nothing can be overridden, whatever the SCOPE (the window's rule too).
static SettingLayer page_layer(const WebShell* shell, const Settings* settings, const char* page, SettingLayer scope)
{
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        const SettingDescriptor* descriptor = settings_find(settings, shell->rows[i].key);
        if (std::strcmp(shell->rows[i].page, page) == 0 && descriptor != nullptr && descriptor->overridable)
        {
            return scope;
        }
    }
    return SettingLayer::global;
}

// --- The schema -------------------------------------------------------------

static const char* type_name(SettingType type)
{
    switch (type)
    {
    case SettingType::boolean:     return "bool";
    case SettingType::enumeration: return "enum";
    case SettingType::integer:     return "int";
    case SettingType::real:        return "real";
    case SettingType::color:       return "color";
    case SettingType::path:
    case SettingType::text:        return "text";
    }
    return "text";
}

static void write_schema_row(WebDocument* document, const Localization* strings, const SettingRowState* row)
{
    const SettingDescriptor* descriptor = row->descriptor;
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", row->key);
    web_document_string(document, "type", type_name(descriptor->type));
    web_document_string(document, "label", row->label);
    web_document_string(document, "help", row->help);
    web_document_bool(document, "overridable", descriptor->overridable);
    switch (descriptor->type)
    {
    case SettingType::integer:
        web_document_int(document, "min", descriptor->min);
        web_document_int(document, "max", descriptor->max);
        web_document_int(document, "step", descriptor->step);
        break;
    case SettingType::real:
        web_document_number(document, "min", descriptor->min_real);
        web_document_number(document, "max", descriptor->max_real);
        web_document_number(document, "step", descriptor->step_real);
        break;
    case SettingType::enumeration:
        web_document_open(document, "options", '[');
        for (uint32_t i = 0; i < descriptor->value_count; i++)
        {
            const SettingEnumValue* option = &descriptor->values[i];
            web_document_open(document, nullptr, '{');
            web_document_string(document, "value", option->key);
            web_document_string(document, "label",
                                option->label == SETTING_NO_TEXT ? option->key : piccolo_text_id(strings, option->label));
            web_document_close(document, '}');
        }
        web_document_close(document, ']');
        break;
    case SettingType::path:
    case SettingType::text:
        web_document_int(document, "max_length", descriptor->max);
        break;
    case SettingType::boolean:
    case SettingType::color:
        break;
    }
    web_document_close(document, '}');
}

static void write_info_row(WebDocument* document, const char* key, const char* label, const char* help)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", key);
    web_document_string(document, "type", "info");
    web_document_string(document, "label", label);
    web_document_string(document, "help", help);
    web_document_close(document, '}');
}

// A section's end, as in the window: MEASURE AGAIN closes GENERAL's SAVE
// STATES, DEVICE ID and STATUS NETWORK's INTERNET.
static void end_section(WebDocument* document, const WebShellView* view, const char* section)
{
    if (std::strcmp(section, "rewind") == 0 && view->rewind_can_measure)
    {
        web_document_open(document, nullptr, '{');
        web_document_string(document, "key", ACTION_MEASURE_AGAIN);
        web_document_string(document, "type", "action");
        web_document_string(document, "label", piccolo_text(view->strings, Str::rewind_measure_again));
        web_document_string(document, "help", piccolo_text(view->strings, Str::rewind_measure_again_help));
        web_document_close(document, '}');
    }
    if (std::strcmp(section, "internet") == 0)
    {
        write_info_row(document, INFO_DEVICE_ID, piccolo_text(view->strings, Str::net_this_device),
                       piccolo_text(view->strings, Str::net_this_device_help));
        write_info_row(document, INFO_BEACON_STATUS, piccolo_text(view->strings, Str::net_beacon_status),
                       piccolo_text(view->strings, Str::net_beacon_status_help));
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void end_page(WebDocument* document)
{
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_schema(const WebShell* shell, WebDocument* document, const WebShellView* view)
{
    web_document_open(document, "pages", '[');
    const SettingsLayoutRow* before = nullptr;
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        const SettingsLayoutRow* row = &shell->rows[i];
        SettingRowState state = {};
        if (!settings_layout_shown(view->settings, row->key) ||
            !settings_view_row(view->settings, view->strings, view->scope->layer, row->key, &state))
        {
            continue;
        }
        bool new_page = before == nullptr || std::strcmp(before->page, row->page) != 0;
        bool new_section = new_page || std::strcmp(before->section, row->section) != 0;
        if (new_section && before != nullptr)
        {
            end_section(document, view, before->section);
        }
        if (new_page)
        {
            if (before != nullptr)
            {
                end_page(document);
            }
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", row->page);
            web_document_string(document, "label", piccolo_text_id(view->strings, row->page_title));
            if (row->group_title != SETTING_NO_TEXT)
            {
                web_document_string(document, "group", piccolo_text_id(view->strings, row->group_title));
            }
            web_document_open(document, "sections", '[');
        }
        if (new_section)
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", row->section);
            web_document_string(document, "label", row->section_title == SETTING_NO_TEXT
                                                       ? "" : piccolo_text_id(view->strings, row->section_title));
            web_document_open(document, "rows", '[');
        }
        write_schema_row(document, view->strings, &state);
        before = row;
    }
    if (before != nullptr)
    {
        end_section(document, view, before->section);
        end_page(document);
    }
    web_document_close(document, ']');
}

// --- The values -------------------------------------------------------------

static Str scope_label(SettingLayer layer)
{
    switch (layer)
    {
    case SettingLayer::core:     return Str::scope_core;
    case SettingLayer::folder:   return Str::scope_folder;
    case SettingLayer::game:     return Str::scope_game;
    case SettingLayer::defaults:
    case SettingLayer::global:   return Str::scope_global;
    }
    return Str::scope_global;
}

static void write_value(WebDocument* document, const WebShellView* view, const SettingRowState* row)
{
    web_document_open(document, row->key, '{');
    web_document_string(document, "value", row->value);
    // The unit, as the window's field shows it ("10 MIN").
    if (row->descriptor->type == SettingType::integer && row->descriptor->integer_format != nullptr)
    {
        char text[64];
        std::snprintf(text, sizeof(text), row->descriptor->integer_format, row->integer);
        web_document_string(document, "text", text);
    }
    const char* note = "";
    if (std::strcmp(row->key, PICCOLO_REWIND) == 0)
    {
        note = view->rewind_note;
    }
    else if (std::strcmp(row->key, PICCOLO_REWIND_MEMORY) == 0)
    {
        note = view->rewind_memory;
    }
    if (note[0] != '\0')
    {
        web_document_string(document, "note", note);
    }
    web_document_bool(document, "enabled", row->enabled);
    web_document_open(document, "set_in", '[');
    for (int i = 0; i < 3; i++)
    {
        if (row->layer_set[i])
        {
            web_document_string(document, nullptr, SCOPE_IDS[i + 1]);   // layer_set has no GLOBAL
        }
    }
    web_document_close(document, ']');
    web_document_bool(document, "can_reset", row->can_reset);
    web_document_close(document, '}');
}

static void write_info(WebDocument* document, const char* key, const char* value)
{
    web_document_open(document, key, '{');
    web_document_string(document, "value", value);
    web_document_bool(document, "enabled", false);   // only read
    web_document_close(document, '}');
}

static void write_values(const WebShell* shell, WebDocument* document, const WebShellView* view)
{
    const char* scope = SCOPE_IDS[0];
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        scope = SETTINGS_SCOPE_LAYERS[i] == view->scope->layer ? SCOPE_IDS[i] : scope;
    }
    web_document_string(document, "scope", scope);
    web_document_open(document, "scopes", '[');
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        if (settings_view_scope_exists_now(view->settings, SETTINGS_SCOPE_LAYERS[i]))
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", SCOPE_IDS[i]);
            web_document_string(document, "label", piccolo_text(view->strings, scope_label(SETTINGS_SCOPE_LAYERS[i])));
            web_document_close(document, '}');
        }
    }
    web_document_close(document, ']');
    web_document_open(document, "values", '{');
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        SettingLayer layer = page_layer(shell, view->settings, shell->rows[i].page, view->scope->layer);
        SettingRowState row = {};
        if (settings_layout_shown(view->settings, shell->rows[i].key) &&
            settings_view_row(view->settings, view->strings, layer, shell->rows[i].key, &row))
        {
            write_value(document, view, &row);
        }
    }
    write_info(document, INFO_DEVICE_ID, view->device_id);
    write_info(document, INFO_BEACON_STATUS, view->beacon_status);
    web_document_close(document, '}');
}

// --- Writing ----------------------------------------------------------------

static void write_whole(const WebShell* shell, WebShellDocument which, WebDocument* document, const WebShellView* view,
                        int32_t revision)
{
    web_document_begin(document);
    web_document_int(document, "rev", revision);
    switch (which)
    {
    case WebShellDocument::schema:
        write_schema(shell, document, view);
        break;
    case WebShellDocument::values:
        write_values(shell, document, view);
        break;
    case WebShellDocument::live:
        web_document_string(document, "core", view->core_name);
        web_document_string(document, "game", view->game_name);
        break;
    }
}

// Written with the revision the page has: the same text means nothing changed,
// and nothing is published. `force`: published anyway.
static void update_document(WebShell* shell, WebShellDocument which, const WebShellView* view, bool force)
{
    int32_t index = static_cast<int32_t>(which);
    WebDocument* document = &shell->documents[index];
    int32_t revision = shell->revisions[index];
    if (revision > 0 && !force)
    {
        write_whole(shell, which, document, view, revision);
        // (The published one also has the brace that closes it.)
        if (!document->overflow && std::strlen(document->published) == document->used + 1 &&
            std::memcmp(document->writing, document->published, document->used) == 0)
        {
            return;
        }
    }
    write_whole(shell, which, document, view, revision + 1);
    if (web_document_end(document))
    {
        shell->revisions[index] = revision + 1;
        shell->overflowed[index] = false;
    }
    else if (!shell->overflowed[index])
    {
        shell->overflowed[index] = true;
        host_log(LogLevel::error, "Web page: the %s doesn't fit in %zu bytes", DOCUMENT_NAMES[index], document->size);
    }
}

void web_shell_write(WebShell* shell, const WebShellView* view, uint64_t now_ms)
{
    if (!shell->asked)
    {
        return;
    }
    if (!shell->answer && shell->settings_revision == view->settings->revision && now_ms < shell->next_ms)
    {
        return;
    }
    update_document(shell, WebShellDocument::schema, view, false);
    update_document(shell, WebShellDocument::values, view, shell->answer);
    update_document(shell, WebShellDocument::live, view, false);
    shell->answer = false;
    shell->settings_revision = view->settings->revision;
    shell->next_ms = now_ms + WEB_SHELL_INTERVAL_MS;
}

// --- The page's side --------------------------------------------------------

int32_t web_shell_revision(WebShell* shell, int32_t document)
{
    if (document < 0 || document >= WEB_SHELL_DOCUMENTS)
    {
        return 0;
    }
    shell->asked = true;
    return shell->revisions[document];
}

const char* web_shell_document(const WebShell* shell, int32_t document)
{
    if (document < 0 || document >= WEB_SHELL_DOCUMENTS || shell->documents[document].published == nullptr)
    {
        return "";
    }
    return shell->documents[document].published;
}

bool web_shell_command(WebShell* shell, int32_t command, int32_t a, int32_t b, const char* key, const char* text)
{
    bool replace = command == static_cast<int32_t>(WebShellCommand::set);   // a slider's: only the last counts
    return web_commands_push(&shell->commands, command, a, b, key, text, replace);
}

// --- The commands -----------------------------------------------------------

// The page's text -> the row's action. False: not a value of its type.
static bool action_from_text(const SettingDescriptor* descriptor, const char* text, SettingRowAction* action)
{
    switch (descriptor->type)
    {
    case SettingType::boolean:
        action->edit = SettingRowEdit::set_bool;
        action->boolean = std::strcmp(text, "true") == 0;
        return action->boolean || std::strcmp(text, "false") == 0;
    case SettingType::enumeration:
        action->edit = SettingRowEdit::set_enum;
        for (uint32_t i = 0; i < descriptor->value_count; i++)
        {
            if (std::strcmp(descriptor->values[i].key, text) == 0)
            {
                action->enum_index = i;
                return true;
            }
        }
        return false;
    case SettingType::integer:
    {
        char* end = nullptr;
        errno = 0;
        long long number = std::strtoll(text, &end, 10);
        action->edit = SettingRowEdit::set_integer;
        if (end == text || *end != '\0' || errno != 0 || number < INT32_MIN || number > INT32_MAX)
        {
            return false;
        }
        action->integer = static_cast<int32_t>(number);
        return true;
    }
    case SettingType::real:
        action->edit = SettingRowEdit::set_real;
        return settings_parse_real(text, &action->real);
    case SettingType::color:
        action->edit = SettingRowEdit::set_color;
        return settings_color_from_text(text, &action->color);
    case SettingType::text:
        action->edit = SettingRowEdit::set_text;
        std::snprintf(action->text, sizeof(action->text), "%s", text);
        return true;
    case SettingType::path:
        return false;   // folders are chosen in piccolo
    }
    return false;
}

// The row of `key` the page has now, or nullptr.
static const SettingsLayoutRow* row_in_schema(const WebShell* shell, const Settings* settings, const char* key)
{
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        if (std::strcmp(shell->rows[i].key, key) == 0)
        {
            return settings_layout_shown(settings, key) ? &shell->rows[i] : nullptr;
        }
    }
    return nullptr;
}

// One row's edit, by the same rules as the window's row: a setting only GLOBAL
// has isn't changed in another scope.
static bool apply_row(Settings* settings, const Localization* strings, SettingLayer layer, const char* key,
                      const SettingRowAction* action)
{
    SettingRowState row = {};
    return settings_view_row(settings, strings, layer, key, &row) && row.enabled &&
           settings_view_apply(settings, layer, key, action);
}

static void run_command(WebShell* shell, const WebCommandEntry* entry, const WebShellView* view, Settings* settings,
                        SettingsScope* scope, WebShellAction* action)
{
    if (entry->command == static_cast<int32_t>(WebShellCommand::run))
    {
        if (std::strcmp(entry->key, ACTION_MEASURE_AGAIN) == 0)
        {
            action->rewind_measure_again = view->rewind_can_measure;
        }
        return;
    }
    if (entry->a < 0 || entry->a >= static_cast<int32_t>(SETTINGS_SCOPES) ||
        !settings_view_scope_exists_now(settings, SETTINGS_SCOPE_LAYERS[entry->a]))
    {
        return;   // a scope that went away with its game
    }
    SettingLayer layer = SETTINGS_SCOPE_LAYERS[entry->a];
    SettingRowAction edit;
    edit.edit = SettingRowEdit::reset;
    switch (static_cast<WebShellCommand>(entry->command))
    {
    case WebShellCommand::set:
    {
        const SettingDescriptor* descriptor = settings_find(settings, entry->key);
        const SettingsLayoutRow* row = row_in_schema(shell, settings, entry->key);
        if (descriptor != nullptr && row != nullptr && action_from_text(descriptor, entry->text, &edit))
        {
            layer = page_layer(shell, settings, row->page, layer);
            action->changed = apply_row(settings, view->strings, layer, entry->key, &edit) || action->changed;
        }
        break;
    }
    case WebShellCommand::reset:
    {
        const SettingsLayoutRow* row = row_in_schema(shell, settings, entry->key);
        if (row != nullptr)
        {
            layer = page_layer(shell, settings, row->page, layer);
            action->changed = apply_row(settings, view->strings, layer, entry->key, &edit) || action->changed;
        }
        break;
    }
    case WebShellCommand::reset_page:
        layer = page_layer(shell, settings, entry->key, layer);
        for (size_t i = 0; i < shell->rows.size(); i++)
        {
            if (std::strcmp(shell->rows[i].page, entry->key) == 0)
            {
                action->changed = apply_row(settings, view->strings, layer, shell->rows[i].key, &edit) || action->changed;
            }
        }
        break;
    case WebShellCommand::set_scope:
        scope->layer = layer;
        break;
    case WebShellCommand::run:
        break;
    }
}

void web_shell_run(WebShell* shell, const WebShellView* view, Settings* settings, SettingsScope* scope,
                   WebShellAction* action)
{
    WebCommandEntry entry;
    while (web_commands_next(&shell->commands, &entry))
    {
        run_command(shell, &entry, view, settings, scope, action);
        shell->answer = true;
    }
}
