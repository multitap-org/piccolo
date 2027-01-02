#include "device_game_window.h"

#include <cstdio>

#include "bytes_text.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// ---------------------------------------------------------------------------
// State

static std::string bytes_of(uint64_t bytes)
{
    char text[32] = {};
    bytes_text(bytes, text, sizeof(text));
    return text;
}

// A text with one or two names in it.
static std::string text_with(const Localization* strings, Str id, const std::string& first, const std::string& second)
{
    char text[1024] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, id), first.c_str(), second.c_str());
    return text;
}

// "5.0 MB OF 8.0 MB", with "FILE 4 OF 7" before it when there are several.
static std::string copied_text(const DeviceGameStatus* status, const Localization* strings)
{
    std::string copied = text_with(strings, Str::device_copied_of, bytes_of(status->copied), bytes_of(status->total));
    if (status->file_count <= 1)
    {
        return copied;
    }
    char file[128] = {};
    std::snprintf(file, sizeof(file), piccolo_text(strings, Str::device_file_of), static_cast<unsigned>(status->file_number),
                  static_cast<unsigned>(status->file_count));
    return std::string(file) + " · " + copied;
}

static void state_failed(DeviceGameWindowState* state, const DeviceGameWindowFacts* facts)
{
    const Localization* strings = state->strings;
    const DeviceGameStatus* status = facts->status;
    const std::string* game = &facts->game;
    const std::string* device = &facts->device;
    switch (status->failure)
    {
        case DeviceGameFailure::none:
        case DeviceGameFailure::cancelled:
            break;
        case DeviceGameFailure::away:
            state->lines.push_back(facts->link_busy ? std::string(piccolo_text(strings, Str::device_link_busy))
                                                    : text_with(strings, Str::device_away, *device, *game));
            state->again = true;
            break;
        case DeviceGameFailure::not_allowed:
            state->lines.push_back(text_with(strings, Str::device_not_allowed, *device, ""));
            state->again = true;
            break;
        case DeviceGameFailure::not_found:
            state->lines.push_back(text_with(strings, Str::device_not_found, *game, *device));
            state->only_ok = true;
            break;
        case DeviceGameFailure::files_missing:
            state->lines.push_back(text_with(strings, Str::device_files_missing, *game, *device));
            state->files = status->names;
            state->only_ok = true;
            break;
        case DeviceGameFailure::files_outside:
            state->lines.push_back(text_with(strings, Str::device_files_outside, *game, ""));
            state->files = status->names;
            state->only_ok = true;
            break;
        case DeviceGameFailure::no_space:
        {
            char text[1024] = {};
            std::snprintf(text, sizeof(text), piccolo_text(strings, Str::device_no_space), game->c_str(),
                          bytes_of(status->total).c_str(), bytes_of(facts->free_bytes).c_str());
            state->lines.push_back(text);
            state->only_ok = true;
            break;
        }
        case DeviceGameFailure::copy_failed:
            state->lines.push_back(text_with(strings, Str::device_copy_failed, *game, *device));
            state->again = true;
            break;
        case DeviceGameFailure::cache_failed:
            state->lines.push_back(piccolo_text(strings, Str::device_cache_failed));
            state->only_ok = true;
            break;
        case DeviceGameFailure::save_failed:
            state->lines.push_back(text_with(strings, Str::device_save_failed, *game, *device));
            state->lines.push_back(text_with(strings, Str::device_save_failed_why, *device, ""));
            state->again = true;
            state->without_save = true;
            break;
        case DeviceGameFailure::save_unknown:
            state->lines.push_back(facts->link_busy ? std::string(piccolo_text(strings, Str::device_link_busy))
                                                    : text_with(strings, Str::device_save_unknown, *device, *game));
            state->lines.push_back(text_with(strings, Str::device_save_unknown_why, *device, ""));
            state->again = true;
            state->without_save = true;
            break;
        case DeviceGameFailure::record_failed:
            state->lines.push_back(text_with(strings, Str::device_record_failed, *game, ""));
            state->again = true;
            break;
    }
}

void device_game_window_state(DeviceGameWindowState* state, const DeviceGameWindowFacts* facts, const Localization* strings)
{
    *state = DeviceGameWindowState();
    state->strings = strings;
    const DeviceGameStatus* status = facts->status;
    switch (status->step)
    {
        case DeviceGameStep::idle:
        case DeviceGameStep::connecting:
        case DeviceGameStep::looking:
        case DeviceGameStep::ready:
            state->lines.push_back(text_with(strings, Str::device_connecting, facts->device, ""));
            break;
        case DeviceGameStep::copying:
            state->lines.push_back(text_with(strings, Str::device_copying, facts->game, ""));
            state->bar = true;
            if (status->total > 0)
            {
                state->progress = static_cast<float>(static_cast<double>(status->copied) / static_cast<double>(status->total));
            }
            state->under = copied_text(status, strings);
            if (facts->rate_kbps > 0)
            {
                char rate[32] = {};
                kbps_text(facts->rate_kbps, rate, sizeof(rate));
                state->under += std::string(" · ") + rate;
            }
            break;
        case DeviceGameStep::copying_save:
            state->lines.push_back(piccolo_text(strings, Str::device_copying_save));
            state->bar = true;
            state->progress = 1.0f;
            break;
        case DeviceGameStep::failed:
            state_failed(state, facts);
            break;
    }
}

// ---------------------------------------------------------------------------
// Drawing

constexpr uint32_t FILES_SHOWN = 6;   // rows; more of them scroll

static void draw_files(const DeviceGameWindowState* state)
{
    uint32_t count = static_cast<uint32_t>(state->files.size());
    retro_ui_begin_list("files", 0.0f, retro_ui_list_height(count < FILES_SHOWN ? count : FILES_SHOWN));
    for (uint32_t i = 0; i < count; i++)
    {
        retro_ui_list_item(i, state->files[i].c_str(), false, nullptr);
    }
    retro_ui_end_list();
}

static void draw_answers(const DeviceGameWindowState* state, DeviceGameWindowAction* action)
{
    const Localization* strings = state->strings;
    RetroUiModalButton buttons[3] = {};
    DeviceGameAnswered answers[3] = {};
    uint32_t count = 0;
    if (state->again)
    {
        buttons[count].id = "again";
        buttons[count].label = piccolo_text(strings, Str::device_try_again);
        answers[count++] = DeviceGameAnswered::again;
    }
    if (state->without_save)
    {
        buttons[count].id = "without_save";
        buttons[count].label = piccolo_text(strings, Str::device_start_without);
        answers[count++] = DeviceGameAnswered::without_save;
    }
    buttons[count].id = "cancel";
    buttons[count].label = piccolo_text(strings, state->only_ok ? Str::settings_error_ok : Str::share_cancel);
    answers[count++] = DeviceGameAnswered::cancel;
    int32_t pressed = retro_ui_answer_buttons(buttons, count);
    if (pressed >= 0)
    {
        action->answer = answers[pressed];
    }
}

void device_game_window_draw(const DeviceGameWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             DeviceGameWindowAction* action)
{
    *action = {};
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow window = {};
    window.id = "device_game";
    window.title = piccolo_text(state->strings, Str::picker_title);
    window.width = ui_toolkit_window_width(300.0f, scale);
    window.centered = true;
    window.focus = true;
    window.modal = true;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        for (size_t i = 0; i < state->lines.size(); i++)
        {
            retro_ui_text_wrapped(state->lines[i].c_str());
        }
        if (!state->files.empty())
        {
            draw_files(state);
        }
        if (state->bar)
        {
            retro_ui_progress_bar(state->progress);
            retro_ui_dim_text(state->under.empty() ? " " : state->under.c_str(), nullptr);
        }
        retro_ui_spacing();
        draw_answers(state, action);
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        action->answer = DeviceGameAnswered::cancel;
    }
}
