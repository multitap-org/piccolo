// SAVE FILE in the app (app_save_file.h).

#include "app_save_file.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app.h"
#include "content_archive.h"
#include "continue_card.h"   // TODAY, YESTERDAY
#include "core_session.h"
#include "libretro_host.h"
#include "link_saves.h"
#include "piccolo_text.h"
#include "save_file_window.h"
#include "ui.h"
#include "ui_mode.h"

#include "app_devices.h"
#include "app_game.h"
#include "app_headless.h"
#include "app_link_ui.h"
#include "app_rollback.h"
#include "app_second.h"
#include "app_ui_modes.h"

static const char* text(const App* app, Str id)
{
    return piccolo_text(&app->strings, id);
}

static std::string record_path(const App* app)
{
    return app->paths.settings + "/" + SAVE_FILES_RECORD;
}

// --- Which game ----------------------------------------------------------------

// The saves of `content_path` with `core_path` ("": the core alone, named
// after it, as the host does). `own`: the folder of its own it has, if any.
// False: saves aren't kept.
static bool find_game(const App* app, SavesScope scope, const char* core_path, const char* content_path, const char* own, SaveGame* game)
{
    char core[256] = {};
    char name[LIBRETRO_PATH_MAX] = {};
    if (app->session.saves_directory[0] == '\0' || app->paths.settings.empty() ||
        !libretro_core_short_name(core_path, core, sizeof(core)))
    {
        return false;
    }
    if (content_path[0] != '\0' && (!content_archive_game_name(content_path, name, sizeof(name)) || name[0] == '\0'))
    {
        return false;
    }
    *game = {};
    game->directory = app->session.saves_directory;
    game->core = core;
    game->name = name[0] != '\0' ? name : core;
    game->folder = core_session_saves_folder(scope, core, name);
    game->states = app->session.states_directory;
    if (own[0] != '\0')
    {
        game->alone = true;
        game->folder += std::string("/") + own;
        game->states += game->states.empty() ? std::string() : std::string("/") + own;
    }
    game->states += game->states.empty() ? std::string() : std::string("/") + core;
    return true;
}

static bool find_start(const App* app, const FilePickerChoice* choice, SaveGame* game)
{
    return find_game(app, saves_scope(app), choice->core_path, choice->content_path, app_devices_own_folder(app, choice->content_path),
                     game);
}

// A link console's game: with the running game's core and SCOPED SAVES.
static bool find_console_game(const App* app, const char* content_path, SaveGame* game)
{
    bool same = std::strcmp(content_path, app->session.host->content_path) == 0;
    bool found = find_game(app, app->session.saves_scope, app->session.host->core_path, content_path, same ? app->session.own_folder : "",
                           game);
    game->states.clear();   // (a console's savestates are its own, whatever its save)
    return found;
}

// --- Reading ---------------------------------------------------------------------

static void read_files(App* app)
{
    AppSaveFile* state = &app->save_file;
    std::string record = record_path(app);
    const SaveGame* game = &state->game;
    for (uint32_t number = 2; number <= SAVE_FILES_COUNT && !game->alone; number++)
    {
        // What console N had in the folder from before (link_saves.h) is save N.
        std::string folder = save_files_folder(game, number);
        link_saves_bring(game->directory.c_str(), number, game->core.c_str(), &folder, game->name.c_str());
    }
    save_files_read(record.c_str(), game, state->files);
    for (uint32_t i = 0; i < SAVE_FILES_COUNT; i++)
    {
        std::string folder = save_files_folder(game, i + 1);
        std::string name = link_saves_name(&folder, game->name.c_str());
        state->users[i] = app_second_save_user(app, &name);
    }
}

static void show_page(AppSaveFile* state, SaveFilePage page, uint32_t picked)
{
    state->page = page;
    state->picked = picked;
    state->opening = true;
}

// --- The sheet ---------------------------------------------------------------------

// app_open_widget's: a game runs. False: it has no saves to choose from.
bool app_save_file_open(App* app)
{
    AppSaveFile* state = &app->save_file;
    FilePickerChoice running;
    std::snprintf(running.core_path, sizeof(running.core_path), "%s", app->files.marker_core_path.c_str());
    std::snprintf(running.content_path, sizeof(running.content_path), "%s", app->files.marker_content_path.c_str());
    if (!find_start(app, &running, &state->game))
    {
        set_status(app, text(app, Str::save_file_not_kept));
        return false;
    }
    libretro_host_save_memory(app->session.host);   // what was played so far, with its date (the game stands between frames)
    state->console = 0;
    state->open = true;
    read_files(app);
    uint32_t picked = 0;
    for (uint32_t i = 0; i < SAVE_FILES_COUNT; i++)
    {
        picked = state->users[i] == 1 ? i : picked;
    }
    bottom_sheet_open(&state->sheet);
    show_page(state, SaveFilePage::saves, picked);
    return true;
}

// The save console `console` starts `content_path` with. False: no saves are kept, there is nothing to choose.
bool app_save_file_open_console(App* app, uint32_t console, const char* content_path)
{
    AppSaveFile* state = &app->save_file;
    if (!find_console_game(app, content_path, &state->game))
    {
        return false;
    }
    libretro_host_save_memory(app->session.host);
    state->console = console;
    state->console_game = content_path;
    state->open = true;
    read_files(app);
    // Its own (save N), else the first nobody plays with.
    uint32_t picked = console - 1;
    for (uint32_t i = 0; i < SAVE_FILES_COUNT && state->users[picked] != 0; i++)
    {
        picked = state->users[i] == 0 ? i : picked;
    }
    bottom_sheet_open(&state->sheet);
    show_page(state, SaveFilePage::saves, picked);
    return true;
}

// Its layer closed. For a link console without an answer: none starts.
void app_save_file_close(App* app)
{
    AppSaveFile* state = &app->save_file;
    state->open = false;
    if (state->console != 0)
    {
        state->console = 0;
        app_link_ui_save_cancelled(app);
    }
}

bool app_save_file_has_page(const App* app)
{
    return app->save_file.page == SaveFilePage::copy || app->save_file.page == SaveFilePage::replace;
}

void app_save_file_page_up(App* app)
{
    AppSaveFile* state = &app->save_file;
    if (state->page == SaveFilePage::copy)
    {
        show_page(state, SaveFilePage::saves, state->into - 1);
    }
    else if (state->page == SaveFilePage::replace)
    {
        show_page(state, SaveFilePage::newer, 1);
    }
}

// --- A game starts -------------------------------------------------------------------

// Nobody is there to answer, or the start is a room's or a page's own.
static bool may_not_ask(const App* app)
{
    return app->net.load_waiting || app->game.android_background || headless_game_away(app) ||
           app->join.join.step == LinkJoinStep::starting || !app->web.shell.join_link.empty();
}

// Before its core loads: is there a newer save of it elsewhere? True: the
// start waits for the answer.
bool app_save_file_ask(App* app, const FilePickerChoice* choice)
{
    AppSaveFile* state = &app->save_file;
    bool again = game_running(app) && app->files.marker_core_path == choice->core_path &&
                 app->files.marker_content_path == choice->content_path;   // RELOAD, and SAVE FILE's PLAY
    SaveGame game;
    SaveSource newer;
    std::string record = record_path(app);
    if (state->confirmed || again || may_not_ask(app) || !find_start(app, choice, &game) ||
        !save_files_newer(record.c_str(), &game, &newer))
    {
        return false;
    }
    if (state->open)
    {
        app_close(app, UiLayer::save_file);
    }
    state->game = game;
    state->console = 0;
    state->newer = newer;
    state->pending = *choice;
    read_files(app);
    state->last = save_files_last(record.c_str(), &game);
    state->place = save_files_place_for(record.c_str(), &game, &newer, &state->updates);
    state->asking = true;
    bottom_sheet_open(&state->sheet);
    show_page(state, SaveFilePage::newer, 1);
    SDL_Log("Save file: %s has a newer save in %s/%s", game.name.c_str(), game.directory.c_str(), newer.folder.c_str());
    return true;
}

// No answer: the game doesn't start, and what was said for that start goes.
void app_save_file_stop_asking(App* app)
{
    app->save_file.asking = false;
    if (!app->save_file.confirmed)
    {
        app->files.safe_start_confirmed = false;
        app->session.skip_stored_options_once = false;
        app->savestates.resume_skip = false;
    }
}

// A start waits for the player: SAFE START, or the newer save.
bool app_start_asks(const App* app)
{
    return app->files.safe_start_open || app->save_file.asking;
}

// The save this start plays with.
void app_save_file_before_start(App* app, const FilePickerChoice* choice)
{
    app->save_file.confirmed = false;
    SaveGame game;
    std::string folder;
    if (find_start(app, choice, &game))
    {
        folder = save_files_own_folder(save_files_last(record_path(app).c_str(), &game));
    }
    std::snprintf(app->session.save_folder, sizeof(app->session.save_folder), "%s", folder.c_str());
}

// It started. False: its AUTO state is of what the save was before (save_files_start).
bool app_save_file_started(App* app, const FilePickerChoice* choice)
{
    SaveGame game;
    if (!find_start(app, choice, &game))
    {
        return true;
    }
    std::string record = record_path(app);
    return save_files_start(record.c_str(), &game, save_files_last(record.c_str(), &game));
}

// Its save came with it from the device `device_name`: it is save 1 (device_saves.h).
void app_save_file_from_device(App* app, const FilePickerChoice* choice, const char* device_name)
{
    SaveGame game;
    if (find_start(app, choice, &game))
    {
        save_files_from_device(record_path(app).c_str(), &game, 1, device_name);
    }
}

// The save file `choice`'s start reads (and writes): the host's name for it
// (libretro_host_set_memory_files). "" when saves aren't kept. The browser's
// join panel puts the save it was given there before the start.
std::string app_save_file_path(const App* app, const FilePickerChoice* choice)
{
    SaveGame game;
    if (choice->content_path[0] == '\0' || !find_start(app, choice, &game))
    {
        return "";
    }
    uint32_t number = save_files_last(record_path(app).c_str(), &game);
    return game.directory + "/" + save_files_folder(&game, number) + "/" + game.name + ".srm";
}

// Link console `console` starts `content_path` with save `number`: said in
// SAVE FILE when it was empty.
void app_save_file_console_starts(App* app, const char* content_path, uint32_t number, uint32_t console)
{
    SaveGame game;
    if (find_console_game(app, content_path, &game))
    {
        save_files_start_console(record_path(app).c_str(), &game, number, console);
    }
}

// --- What it shows ----------------------------------------------------------------------

// A core's name for one of SAVES' folders: "mGBA Link" for "mgba_link", else the folder as it is.
static std::string core_label(const App* app, const std::string* owner)
{
    const CoreCatalog* catalog = &app->game.catalog;
    for (int32_t i = 0; i < catalog->count; i++)
    {
        const CoreCatalogEntry* entry = &catalog->entries[i];
        char core[256] = {};
        if (entry->info.name[0] != '\0' && libretro_core_short_name(entry->file_name, core, sizeof(core)) && *owner == core)
        {
            return entry->info.name;
        }
    }
    return *owner;
}

static std::string save_name(const App* app, uint32_t number)
{
    char name[48] = {};
    std::snprintf(name, sizeof(name), text(app, Str::save_file_name), number);
    return name;
}

static std::string with_name(const App* app, Str format, const char* name)
{
    char line[256] = {};
    std::snprintf(line, sizeof(line), text(app, format), name);
    return line;
}

static std::string console_name(const App* app, uint32_t console)
{
    char name[64] = {};
    app_link_ui_console_name(app, console, false, name, sizeof(name));
    return name;
}

static ContinueDate date_of(SDL_Time time)
{
    SDL_DateTime date = {};
    SDL_TimeToDateTime(time, &date, true);
    ContinueDate result = {};
    result.year = date.year;
    result.month = date.month;
    result.day = date.day;
    result.weekday = date.day_of_week;
    result.hour = date.hour;
    result.minute = date.minute;
    return result;
}

// "TODAY 18:20", "YESTERDAY 09:05", "2026-12-28 21:07".
static std::string when_text(const App* app, uint64_t seconds)
{
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    ContinueDate today = date_of(now);
    ContinueDate saved = date_of(static_cast<SDL_Time>(seconds) * SDL_NS_PER_SECOND);
    ContinueWhen when = continue_card_when(&saved, &today);
    char line[64] = {};
    if (when == ContinueWhen::today || when == ContinueWhen::yesterday)
    {
        Str day = when == ContinueWhen::today ? Str::continue_short_today : Str::continue_short_yesterday;
        std::snprintf(line, sizeof(line), "%s %02d:%02d", text(app, day), saved.hour, saved.minute);
    }
    else
    {
        std::snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d", saved.year, saved.month, saved.day, saved.hour, saved.minute);
    }
    return line;
}

// "SAVES/mgba", as the folder is on the disk.
static std::string folder_text(const SaveGame* game, const std::string* folder)
{
    std::string root = game->directory.substr(game->directory.find_last_of("/\\") + 1);
    return folder->empty() ? root : root + "/" + *folder;
}

// Where save `i` came from: STARTED HERE, STARTED BY GBA 2, COPIED FROM MGBA.
static std::string origin_text(const App* app, uint32_t i)
{
    const AppSaveFile* state = &app->save_file;
    const SaveFile* file = &state->files[i];
    switch (file->origin)
    {
    case SaveOrigin::here:
        return text(app, Str::save_file_from_here);
    case SaveOrigin::console:
        return with_name(app, Str::save_file_from_console, console_name(app, file->console).c_str());
    case SaveOrigin::device:
        return with_name(app, Str::save_file_from_copy, file->from.c_str());
    case SaveOrigin::copy:
        break;
    }
    for (uint32_t number = 1; number <= SAVE_FILES_COUNT; number++)
    {
        if (file->from == save_files_folder(&state->game, number))
        {
            return with_name(app, Str::save_file_from_copy, save_name(app, number).c_str());
        }
    }
    std::string owner = file->from.substr(0, file->from.find('/'));
    std::string name = owner.empty() ? folder_text(&state->game, &owner) : core_label(app, &owner);
    return with_name(app, Str::save_file_from_copy, name.c_str());
}

static void add_button(SaveFileCard* card, const char* label, std::string help, bool usable, bool hold)
{
    SaveFileButton* button = &card->buttons[card->button_count];
    button->label = label;
    button->help = help;
    button->usable = usable;
    button->hold = hold;
    card->button_count++;
}

// Save `i`'s three lines.
static SaveFileCard file_card(const App* app, uint32_t i)
{
    const SaveFile* file = &app->save_file.files[i];
    SaveFileCard card;
    card.name = save_name(app, i + 1);
    bool something = file->used || file->resumes;
    card.when = something ? when_text(app, file->modified) : std::string(text(app, Str::quick_menu_empty));
    card.from = something ? origin_text(app, i) : std::string();
    return card;
}

static void fill_saves(const App* app, SaveFileWindowState* window)
{
    const AppSaveFile* state = &app->save_file;
    std::string who = state->console != 0 ? console_name(app, state->console) : std::string();
    window->title = std::string(text(app, Str::save_file_title)) + " · " + (who.empty() ? "" : who + " · ") + state->game.name;
    for (uint32_t i = 0; i < SAVE_FILES_COUNT; i++)
    {
        const SaveFile* file = &state->files[i];
        uint32_t user = state->users[i];
        bool something = file->used || file->resumes;
        SaveFileCard card = file_card(app, i);
        if (user != 0)
        {
            bool mine = user == 1 && state->console == 0;
            std::string player = console_name(app, user);
            card.badge = mine ? std::string(text(app, Str::save_file_in_use)) : player;
            add_button(&card, text(app, Str::save_file_playing),
                       mine ? std::string(text(app, Str::save_file_playing_help)) : with_name(app, Str::save_file_taken_help, player.c_str()),
                       false, false);
        }
        else if (state->console != 0)
        {
            Str help = something ? Str::save_file_play_console_help : Str::save_file_new_console_help;
            add_button(&card, text(app, something ? Str::save_file_play : Str::save_file_new), with_name(app, help, who.c_str()), true, false);
        }
        else
        {
            add_button(&card, text(app, something ? Str::save_file_play : Str::save_file_new),
                       text(app, something ? Str::save_file_play_help : Str::save_file_new_help), true, false);
        }
        if (!something && user == 0)
        {
            add_button(&card, text(app, Str::save_file_copy), text(app, Str::save_file_copy_help), true, false);
        }
        window->cards.push_back(card);
    }
}

static void fill_sources(const App* app, SaveFileWindowState* window)
{
    const AppSaveFile* state = &app->save_file;
    char title[128] = {};
    std::snprintf(title, sizeof(title), text(app, Str::save_file_copy_title), state->into);
    window->title = title;
    window->list = true;
    window->back = text(app, Str::save_file_back);
    for (size_t i = 0; i < state->sources.size(); i++)
    {
        const SaveSource* source = &state->sources[i];
        SaveFileCard card;
        card.name = save_name(app, source->number);
        card.name += source->owner.empty() ? std::string() : " · " + core_label(app, &source->owner);
        card.when = when_text(app, source->modified);
        card.from = folder_text(&state->game, &source->folder);
        add_button(&card, text(app, Str::save_file_copy), text(app, Str::save_file_copy_from_help), true, false);
        window->cards.push_back(card);
    }
}

// SAVE 1 OF MGBA LINK.
static std::string owned_name(const App* app, uint32_t number, const std::string* owner)
{
    char name[256] = {};
    std::snprintf(name, sizeof(name), text(app, Str::save_file_name_of), number, core_label(app, owner).c_str());
    return owner->empty() ? save_name(app, number) : std::string(name);
}

static void fill_newer(const App* app, SaveFileWindowState* window)
{
    const AppSaveFile* state = &app->save_file;
    const SaveFile* own = &state->files[state->last - 1];
    bool something = own->used || own->resumes;
    Str title = something ? Str::save_file_newer_title : Str::save_file_other_title;
    window->title = app->phone_ui ? text(app, title) : state->game.name + " · " + text(app, title);

    SaveFileCard mine = file_card(app, state->last - 1);
    mine.name = owned_name(app, state->last, &state->game.core);
    std::string folder = save_files_folder(&state->game, state->last);
    mine.from = folder_text(&state->game, &folder);
    add_button(&mine, text(app, something ? Str::save_file_keep : Str::save_file_keep_new),
               text(app, something ? Str::save_file_keep_help : Str::save_file_keep_new_help), true, false);
    window->cards.push_back(mine);

    SaveFileCard other;
    other.name = owned_name(app, state->newer.number, &state->newer.owner);
    other.badge = something ? text(app, Str::save_file_newer) : "";
    other.when = when_text(app, state->newer.modified);
    other.from = folder_text(&state->game, &state->newer.folder);
    Str help = state->place == 0  ? Str::save_file_take_full_help
               : state->updates   ? Str::save_file_take_update_help
                                  : Str::save_file_take_help;
    add_button(&other, text(app, Str::save_file_take), with_name(app, help, save_name(app, state->place).c_str()), true, false);
    window->cards.push_back(other);
}

static void fill_replace(const App* app, SaveFileWindowState* window)
{
    window->title = text(app, Str::save_file_replace_title);
    for (uint32_t i = 0; i < SAVE_FILES_COUNT; i++)
    {
        SaveFileCard card = file_card(app, i);
        add_button(&card, text(app, Str::save_file_replace), text(app, Str::save_file_replace_help), true, true);
        window->cards.push_back(card);
    }
}

void app_save_file_view(App* app, UiView* view)
{
    AppSaveFile* state = &app->save_file;
    UiLayer top = ui_top(&app->ui);
    view->save_file_shown = (state->open && top == UiLayer::save_file) || (state->asking && top == UiLayer::newer_save);
    view->save_file_opening = view->save_file_shown && state->opening;
    if (!view->save_file_shown)
    {
        return;
    }
    SaveFileWindowState* window = &view->save_file;
    *window = {};
    switch (state->page)
    {
    case SaveFilePage::saves:
        fill_saves(app, window);
        break;
    case SaveFilePage::copy:
        fill_sources(app, window);
        break;
    case SaveFilePage::newer:
        fill_newer(app, window);
        break;
    case SaveFilePage::replace:
        fill_replace(app, window);
        break;
    }
    window->picked = state->picked;
    window->touch = app->phone_ui;
    window->now_ms = SDL_GetTicks();
}

// --- What was pressed ----------------------------------------------------------------

static void say_save(App* app, Str format, uint32_t number)
{
    char line[128] = {};
    std::snprintf(line, sizeof(line), text(app, format), number);
    set_status(app, line);
}

// PLAY or NEW on save `number`.
static void play(App* app, uint32_t number)
{
    AppSaveFile* state = &app->save_file;
    std::string record = record_path(app);
    bool fresh = !state->files[number - 1].used && !state->files[number - 1].resumes;
    if (state->console != 0)
    {
        uint32_t console = state->console;
        state->console = 0;   // (answered: closing it ends nothing)
        app_close(app, UiLayer::save_file);
        app_link_ui_save_chosen(app, console, state->console_game.c_str(), number);
        return;
    }
    if (app->game.has_pending_start || app_rollback_host_decides(app, true))
    {
        return;   // (a ROLLBACK guest: the host's game can't start again here)
    }
    if (fresh)
    {
        save_files_new(record.c_str(), &state->game, number);
    }
    save_files_use(record.c_str(), &state->game, number);
    app_close(app, UiLayer::save_file);
    // Loaded again at the top of the next loop: what is played now is written first (app_game_ending, the host's stop).
    request_start(app, app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str());
    say_save(app, Str::save_file_now_playing, number);
}

// COPY: where from.
static void open_sources(App* app, uint32_t into)
{
    AppSaveFile* state = &app->save_file;
    save_files_sources(&state->game, &state->sources);
    if (state->sources.empty())
    {
        set_status(app, text(app, Str::save_file_no_sources));
        return;
    }
    state->into = into;
    show_page(state, SaveFilePage::copy, 0);
}

static bool copy(App* app, const SaveSource* source, uint32_t into)
{
    AppSaveFile* state = &app->save_file;
    if (!save_files_copy(record_path(app).c_str(), &state->game, source, into))
    {
        set_status(app, text(app, Str::save_file_copy_failed));
        return false;
    }
    return true;
}

// Answered: the start goes on from the next loop, with save `number`.
static void go_on(App* app, uint32_t number)
{
    AppSaveFile* state = &app->save_file;
    save_files_use(record_path(app).c_str(), &state->game, number);
    state->confirmed = true;
    app->game.pending_start = state->pending;
    app->game.has_pending_start = true;
    app_close(app, UiLayer::newer_save);
}

static void press_newer(App* app, uint32_t card)
{
    AppSaveFile* state = &app->save_file;
    if (card == 0)
    {
        save_files_decline(record_path(app).c_str(), &state->game, &state->newer);
        go_on(app, state->last);
    }
    else if (state->place == 0)
    {
        show_page(state, SaveFilePage::replace, state->last - 1);
    }
    else if (copy(app, &state->newer, state->place))
    {
        go_on(app, state->place);
    }
}

static void press(App* app, uint32_t card, uint32_t button)
{
    AppSaveFile* state = &app->save_file;
    switch (state->page)
    {
    case SaveFilePage::saves:
        if (button == 0)
        {
            play(app, card + 1);
        }
        else
        {
            open_sources(app, card + 1);
        }
        break;
    case SaveFilePage::copy:
        if (card < state->sources.size() && copy(app, &state->sources[card], state->into))
        {
            read_files(app);
            say_save(app, Str::save_file_copied, state->into);
            show_page(state, SaveFilePage::saves, state->into - 1);
        }
        break;
    case SaveFilePage::newer:
        press_newer(app, card);
        break;
    case SaveFilePage::replace:
        if (copy(app, &state->newer, card + 1))
        {
            go_on(app, card + 1);
        }
        break;
    }
}

void app_save_file_apply(App* app, const UiActions* actions)
{
    AppSaveFile* state = &app->save_file;
    if (!state->open && !state->asking)
    {
        return;
    }
    const SaveFileWindowAction* action = &actions->save_file;
    if (action->focused && !state->opening)
    {
        state->picked = action->card;
    }
    else if (action->focused && action->card == state->picked)
    {
        state->opening = false;   // it took the focus (not at once: the sheet starts below the screen)
    }
    if (action->pressed)
    {
        press(app, action->card, action->button);
    }
    else if (action->back)
    {
        app_save_file_page_up(app);
    }
    else if (action->close)
    {
        app_close(app, state->asking ? UiLayer::newer_save : UiLayer::save_file);
    }
}
