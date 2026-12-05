#include "dvr_widget.h"

#include "input_hold.h"   // INPUT_LONG_PRESS_MS

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "button_guide.h"
#include "button_names.h"
#include "core_session.h"
#include "hud_view.h"
#include "imgui.h"   // the display's size, for the phone's panel (drawing only)
#include "input_bindings.h"
#include "input_window.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui_controls.h"
#include "settings.h"
#include "ui_toolkit.h"

// Previews every 5 s in CONTINUOUS (Andrés: "se ven frames cada 5 segundos").
constexpr double PREVIEW_SECONDS = 5.0;
// FORK FROM HERE and RESUME GAME: held this long (fixed, Andrés 2026-12-02).
constexpr uint64_t DVR_HOLD_MS = INPUT_LONG_PRESS_MS;
// LEFT / RIGHT (Andrés, 2026-11-22). CONTINUOUS: held this long, 2x while held.
// SNAPSHOTS: held, one more snapshot every SNAPSHOT_REPEAT_MS.
constexpr uint64_t SCRUB_FAST_AFTER_MS = 300;
constexpr double   SCRUB_FAST_SPEED    = 2.0;
constexpr int32_t  SCRUB_MAX_STEPS     = 8;      // per loop (a long loop doesn't jump far)
constexpr uint64_t SNAPSHOT_REPEAT_MS  = 1000;
// A thumbnail that took longer than this waits THUMB_SPACING times its cost
// before the next one (at most a quarter of the time on thumbnails).
constexpr uint64_t THUMB_SLOW_NS = 5000000;
constexpr uint64_t THUMB_SPACING = 3;

// --- State: frames, times and the cursor ------------------------------------

static double fps_of(const CoreRewind* rewind)
{
    return rewind->fps > 1.0 ? rewind->fps : 60.0;
}

// CONTINUOUS (the loop's frames), not SNAPSHOTS.
static bool scrubbing(const CoreRewind* rewind)
{
    return rewind->state != CoreRewindState::snapshots;
}

// Time is passing in the DVR: CONTINUOUS plays toward a direction, SNAPSHOTS is WATCHING.
static bool moving(const DvrWidget* widget, const CoreRewind* rewind)
{
    return scrubbing(rewind) ? widget->play_direction != 0 : rewind->playing;
}

// The time of `frame` counted from NOW (frame `now`): "-1:05", "+0:05", or
// with tenths "-1:05.3"; `now_word` at NOW itself.
static void format_time(char* out, size_t size, uint64_t frame, uint64_t now, double fps, bool tenths, const char* now_word)
{
    bool past = frame < now;
    double seconds = static_cast<double>(past ? now - frame : frame - now) / fps;
    uint32_t whole = static_cast<uint32_t>(seconds);
    uint32_t tenth = static_cast<uint32_t>((seconds - static_cast<double>(whole)) * 10.0);
    if (whole == 0 && (tenth == 0 || !tenths))
    {
        std::snprintf(out, size, "%s", now_word);
    }
    else if (tenths)
    {
        std::snprintf(out, size, "%s%u:%02u.%u", past ? "-" : "+", whole / 60, whole % 60, tenth);
    }
    else
    {
        std::snprintf(out, size, "%s%u:%02u", past ? "-" : "+", whole / 60, whole % 60);
    }
}

static uint64_t cursor_of(const CoreRewind* rewind)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    return position.cursor;
}

// The newest frame of the cursor's timeline.
static uint64_t timeline_end(const CoreRewindPosition* position)
{
    return position->on_kept ? position->kept_newest : position->newest;
}

// The previews on the cursor's timeline: every snapshot, or (CONTINUOUS) the first
// state of each 5 s.
static void build_previews(DvrWidget* widget, const CoreRewind* rewind)
{
    const RewindBuffer* buffer = core_rewind_dvr_buffer(rewind);
    bool scrub = scrubbing(rewind);
    widget->preview_frames = scrub ? static_cast<uint64_t>(PREVIEW_SECONDS * fps_of(rewind))
                                   : rewind->state_every;
    if (widget->preview_frames == 0)
    {
        widget->preview_frames = 1;
    }
    widget->previews.clear();
    uint64_t next = 0;
    for (uint32_t i = 0; i < buffer->count; i++)
    {
        const RewindRecord* record = rewind_buffer_record(buffer, i);
        if (record->kind != RewindRecordKind::state || (scrub && record->frame < next))
        {
            continue;
        }
        widget->previews.push_back(record->frame);
        next = (record->frame / widget->preview_frames + 1) * widget->preview_frames;
    }
}

// Where the DVR is now (`position`) and the previews shown around its
// cursor: [first, first + count), `selected` of them being the one at it.
static void visible_previews(const DvrWidget* widget, const CoreRewind* rewind, CoreRewindPosition* position, uint32_t* first,
                             uint32_t* count, uint32_t* selected)
{
    core_rewind_dvr_position(rewind, position);
    uint32_t total = static_cast<uint32_t>(widget->previews.size());
    uint32_t sel = 0;
    for (uint32_t i = 0; i < total; i++)
    {
        if (widget->previews[i] <= position->cursor)
        {
            sel = i;
        }
    }
    uint32_t half = DVR_VIEW_MAX_THUMBS / 2;
    uint32_t start = sel > half ? sel - half : 0;
    uint32_t end = start + DVR_VIEW_MAX_THUMBS < total ? start + DVR_VIEW_MAX_THUMBS : total;
    *first = start;
    *count = end - start;
    *selected = sel - start;
}

// `frame` as a place along the track: the visible preview at or before it
// plus the way to the next; past either end at the previews' spacing (both
// timelines count the same frames, so the other one's frames place too).
static float track_place(const DvrWidget* widget, uint32_t first, uint32_t count, uint64_t frame)
{
    if (count == 0)
    {
        return 0.0f;
    }
    double spacing = static_cast<double>(widget->preview_frames);
    uint64_t start = widget->previews[first];
    if (frame <= start)
    {
        return static_cast<float>(-static_cast<double>(start - frame) / spacing);
    }
    for (uint32_t i = 0; i + 1 < count; i++)
    {
        uint64_t here = widget->previews[first + i];
        uint64_t next = widget->previews[first + i + 1];
        if (frame < next)
        {
            return static_cast<float>(i) +
                   static_cast<float>(static_cast<double>(frame - here) / static_cast<double>(next - here));
        }
    }
    uint64_t last = widget->previews[first + count - 1];
    return static_cast<float>(count - 1) + static_cast<float>(static_cast<double>(frame - last) / spacing);
}

// --- State: the history's notes ---------------------------------------------

void dvr_widget_note(const CoreRewind* rewind, const Localization* strings, char* out, size_t out_size)
{
    out[0] = '\0';
    switch (rewind->state)
    {
    case CoreRewindState::measuring:
        std::snprintf(out, out_size, "%s", piccolo_text(strings, Str::rewind_note_measuring));
        break;
    case CoreRewindState::unsupported:
        std::snprintf(out, out_size, "%s", piccolo_text(strings, Str::rewind_note_unsupported));
        break;
    case CoreRewindState::scrub:
    case CoreRewindState::snapshots:
        break;   // (the caller says the mode: AUTO's choice is that one)
    case CoreRewindState::off:
        break;
    }
}

// --- State: the HUD card (why it did not open) ------------------------------

constexpr uint64_t HUD_CARD_MS = 2500;      // the card stays this long...
constexpr uint64_t HUD_CARD_FADE_MS = 500;  // ...then fades out

static void set_hud(DvrWidget* widget, const char* text, uint64_t now_ms)
{
    std::snprintf(widget->hud, sizeof(widget->hud), "%s", text);
    widget->hud_since_ms = now_ms;
}

void dvr_widget_add_hud(const DvrWidget* widget, HudStack* stack, uint64_t now_ms)
{
    uint64_t since = widget->hud_since_ms;
    if (since == 0 || now_ms < since || now_ms - since >= HUD_CARD_MS + HUD_CARD_FADE_MS)
    {
        return;
    }
    HudCard card = {};
    hud_view_card_text(&card, widget->hud);   // across two lines when it needs them
    card.since_ms = since;
    if (now_ms - since > HUD_CARD_MS)
    {
        card.alpha = 1.0f - static_cast<float>(now_ms - since - HUD_CARD_MS) / static_cast<float>(HUD_CARD_FADE_MS);
    }
    hud_view_add_card(stack, &card);
}

// --- State: opening and closing ---------------------------------------------

// The game stopping closes the history's DVR (core_session_stop): the GUI follows.
static void follow_history(DvrWidget* widget, const CoreRewind* rewind)
{
    widget->open = widget->open && rewind->dvr_open;
    widget->asking = widget->asking && widget->open;
    widget->rewinding = widget->rewinding && rewind->dvr_open;
}

bool dvr_widget_open(DvrWidget* widget, CoreRewind* rewind, const Localization* strings, uint64_t now_ms)
{
    if (widget->open)
    {
        return true;
    }
    CoreRewindState state = rewind->state;
    if (state == CoreRewindState::off)
    {
        set_hud(widget, piccolo_text(strings, Str::dvr_hud_off), now_ms);
        return false;
    }
    if (state == CoreRewindState::unsupported)
    {
        set_hud(widget, piccolo_text(strings, Str::dvr_hud_unsupported), now_ms);
        return false;
    }
    if (!core_rewind_dvr_open(rewind))
    {
        set_hud(widget, piccolo_text(strings, Str::dvr_hud_nothing), now_ms);
        return false;
    }
    widget->open = true;
    widget->asking = false;
    widget->pointer_spent = false;
    widget->hud_since_ms = 0;
    widget->held_direction = 0;
    widget->play_direction = 0;
    widget->play_frames = 0.0;
    widget->play_stepping = false;
    widget->bump_ms = 0;
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    widget->hold = DvrViewAction::none;
    widget->view.timelines = position.lanes;   // the strip's height, before its first draw
    SDL_Log("DVR: open, frames %llu..%llu, %s", static_cast<unsigned long long>(position.oldest),
            static_cast<unsigned long long>(position.newest), state == CoreRewindState::snapshots ? "SNAPSHOTS" : "CONTINUOUS");
    if (position.lanes)
    {
        SDL_Log("DVR: PREVIOUS from frame %llu to %llu", static_cast<unsigned long long>(position.fork),
                static_cast<unsigned long long>(position.kept_newest));
    }
    for (uint32_t i = 0; i < DVR_VIEW_MAX_THUMBS; i++)
    {
        widget->thumb_used[i] = false;   // the history moved on since: made again
    }
    build_previews(widget, rewind);
    return true;
}

void dvr_widget_close(DvrWidget* widget, CoreRewind* rewind)
{
    if (widget->open)
    {
        core_rewind_dvr_close(rewind);
        widget->open = false;
        widget->asking = false;
    }
}

// --- State: moving the cursor -----------------------------------------------

// The bounce at an end: a fresh press starts it again; a held repeat only
// once the last one is over.
static void bump(DvrWidget* widget, int32_t direction, uint64_t now_ms, bool repeat)
{
    uint64_t length_ms = static_cast<uint64_t>(DVR_VIEW_BUMP_SECONDS * 1000.0f);
    if (repeat && widget->bump_ms != 0 && now_ms - widget->bump_ms < length_ms)
    {
        return;
    }
    widget->bump_direction = direction;
    widget->bump_ms = now_ms == 0 ? 1 : now_ms;
}

// A jump or a click moved the cursor: seek and step stop the playback, but
// while watching forward (1x) it goes on from the new place (as it does
// backwards, stepped). Not from the newest frame: the end stops it and bounces.
static void keep_watching(DvrWidget* widget, CoreRewind* rewind, bool at_end)
{
    if (widget->play_direction > 0 && !widget->play_stepping && !at_end)
    {
        core_rewind_dvr_set_playing(rewind, true);
    }
}

// For the log.
static const char* lane_name(const CoreRewind* rewind)
{
    return rewind->on_kept ? "PREVIOUS" : "CURRENT";
}

// Plays on from the cursor: FORK FROM HERE (`fork`), or REWIND let go, which
// leaves PREVIOUS as it is. Returns when (the app keeps it: the PLAY
// state icon, the screen effects).
static uint64_t play_on(DvrWidget* widget, CoreRewind* rewind, bool fork, uint64_t now_ms)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    SDL_Log("%s, frame %llu on %s", fork ? "DVR: FORK FROM HERE" : "REWIND: let go",
            static_cast<unsigned long long>(position.cursor), lane_name(rewind));
    if (fork)
    {
        core_rewind_dvr_resume_here(rewind);
    }
    else
    {
        core_rewind_dvr_cut_here(rewind);
    }
    widget->open = false;
    widget->rewinding = false;
    widget->asking = false;
    widget->hold = DvrViewAction::none;
    widget->hud_since_ms = 0;
    return now_ms == 0 ? 1 : now_ms;
}

// FORK FROM HERE held long enough: it happens, or (it would lose
// PREVIOUS) the question comes up. Returns when it happened.
static uint64_t fork_or_ask(DvrWidget* widget, CoreRewind* rewind, uint64_t now_ms)
{
    if (!core_rewind_dvr_fork_loses_kept(rewind))
    {
        return play_on(widget, rewind, true, now_ms);
    }
    SDL_Log("DVR: FORK FROM HERE would lose PREVIOUS: asked");
    widget->asking = true;
    widget->hold = DvrViewAction::none;
    widget->held_direction = 0;
    if (scrubbing(rewind))
    {
        widget->play_direction = 0;
    }
    core_rewind_dvr_set_playing(rewind, false);
    return 0;
}

void dvr_widget_cancel_question(DvrWidget* widget)
{
    if (widget->asking)
    {
        SDL_Log("DVR: the question cancelled");
    }
    widget->asking = false;
}

static void resume_game(DvrWidget* widget, CoreRewind* rewind)
{
    SDL_Log("DVR: RESUME GAME");
    widget->hold = DvrViewAction::none;
    dvr_widget_close(widget, rewind);
}

// How much of `action`'s hold is done (0..1).
static float hold_fill(const DvrWidget* widget, DvrViewAction action, uint64_t now_ms)
{
    if (widget->hold != action || now_ms < widget->hold_since_ms)
    {
        return 0.0f;
    }
    float fill = static_cast<float>(now_ms - widget->hold_since_ms) / static_cast<float>(DVR_HOLD_MS);
    return fill > 1.0f ? 1.0f : fill;
}

// L / R: 5 s (CONTINUOUS), or a snapshot (SNAPSHOTS: the previews are the
// snapshots). Past an end it lands on the end, and bounces.
static void jump(DvrWidget* widget, CoreRewind* rewind, int32_t direction, uint64_t now_ms)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    uint64_t from = position.cursor;
    uint64_t target = from;
    if (direction < 0)
    {
        target = target > widget->preview_frames ? target - widget->preview_frames : 0;
    }
    else
    {
        target += widget->preview_frames;
    }
    bool edge = false;
    if (!scrubbing(rewind))
    {
        edge = !core_rewind_dvr_step(rewind, direction);
    }
    else
    {
        core_rewind_dvr_seek(rewind, target);
        uint64_t every = rewind->state_every > 0 ? rewind->state_every : 1;
        edge = direction < 0 ? target <= position.oldest : target + every >= timeline_end(&position);
    }
    uint64_t to = cursor_of(rewind);
    edge = edge || to == from;
    if (edge)
    {
        bump(widget, direction, now_ms, false);
    }
    keep_watching(widget, rewind, edge);
    SDL_Log("DVR: %s, frame %llu -> %llu%s", direction < 0 ? "L" : "R", static_cast<unsigned long long>(from),
            static_cast<unsigned long long>(to), edge ? (direction < 0 ? " (the oldest)" : " (the newest)") : "");
}

// LEFT / RIGHT (and the touch arrows): a step; at an end, the bounce.
static void step(DvrWidget* widget, CoreRewind* rewind, int32_t steps, uint64_t now_ms, bool repeat)
{
    uint64_t from = cursor_of(rewind);
    bool moved = core_rewind_dvr_step(rewind, steps);
    if (!moved)
    {
        bump(widget, steps < 0 ? -1 : 1, now_ms, repeat);
    }
    if (!repeat)
    {
        SDL_Log("DVR: %s, frame %llu -> %llu%s", steps < 0 ? "LEFT" : "RIGHT", static_cast<unsigned long long>(from),
                static_cast<unsigned long long>(cursor_of(rewind)),
                moved ? "" : (steps < 0 ? " (the oldest)" : " (the newest)"));
    }
}

// CONTINUOUS: plays toward `direction` (-1, 0 = still, 1) at 1x from now on.
static void set_play_direction(DvrWidget* widget, CoreRewind* rewind, int32_t direction, uint64_t now_ms)
{
    if (direction != widget->play_direction)
    {
        SDL_Log("DVR: %s, frame %llu", direction < 0 ? "PLAY BACK" : direction > 0 ? "PLAY" : "STILL",
                static_cast<unsigned long long>(cursor_of(rewind)));
    }
    widget->play_direction = direction;
    widget->play_frames = 0.0;
    widget->play_last_ms = now_ms;
    widget->play_stepping = false;
    core_rewind_dvr_set_playing(rewind, direction > 0);
}

static void pause_replay(DvrWidget* widget, CoreRewind* rewind, uint64_t now_ms)
{
    SDL_Log("DVR: PAUSE, frame %llu", static_cast<unsigned long long>(cursor_of(rewind)));
    if (scrubbing(rewind))
    {
        set_play_direction(widget, rewind, 0, now_ms);
        return;
    }
    core_rewind_dvr_set_playing(rewind, false);
}

// WATCH REPLAY: to the start of what's recorded (of the one looked at), and
// it plays from there.
static void watch_from_start(DvrWidget* widget, CoreRewind* rewind, uint64_t now_ms)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    core_rewind_dvr_seek(rewind, position.oldest);
    SDL_Log("DVR: WATCH REPLAY, frame %llu -> %llu", static_cast<unsigned long long>(position.cursor),
            static_cast<unsigned long long>(cursor_of(rewind)));
    if (scrubbing(rewind))
    {
        set_play_direction(widget, rewind, 1, now_ms);
        return;
    }
    core_rewind_dvr_set_playing(rewind, true);
}

// ALTERNATE on a pad: plays from where it is, in both modes (Andrés, 2026-12-04).
static void play_here(DvrWidget* widget, CoreRewind* rewind, uint64_t now_ms)
{
    SDL_Log("DVR: PLAY, frame %llu", static_cast<unsigned long long>(cursor_of(rewind)));
    if (scrubbing(rewind))
    {
        set_play_direction(widget, rewind, 1, now_ms);
        return;
    }
    core_rewind_dvr_set_playing(rewind, true);
}

// L held: to the start of what's recorded (of the one looked at); playing or not stays.
static void to_start(CoreRewind* rewind)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    core_rewind_dvr_seek(rewind, position.oldest);
    SDL_Log("DVR: TO THE START, frame %llu -> %llu", static_cast<unsigned long long>(position.cursor),
            static_cast<unsigned long long>(cursor_of(rewind)));
}

// `action` (WATCH REPLAY or a way out) is held by `by`, or nothing is (none):
// it happens once held long enough, letting go before does nothing. Returns
// when FORK FROM HERE happened (0: it did not).
static uint64_t hold(DvrWidget* widget, CoreRewind* rewind, DvrViewAction action, DvrHoldBy by, uint64_t now_ms)
{
    if (action == DvrViewAction::none)
    {
        if (widget->hold_by == by)
        {
            widget->hold = DvrViewAction::none;
        }
        return 0;
    }
    if (widget->hold != action || widget->hold_by != by)
    {
        widget->hold = action;
        widget->hold_by = by;
        widget->hold_since_ms = now_ms;
        return 0;
    }
    if (now_ms - widget->hold_since_ms < DVR_HOLD_MS)
    {
        return 0;
    }
    widget->hold = DvrViewAction::none;   // once per hold
    if (action == DvrViewAction::watch)
    {
        watch_from_start(widget, rewind, now_ms);
        return 0;
    }
    if (action == DvrViewAction::fork_here)
    {
        return fork_or_ask(widget, rewind, now_ms);
    }
    resume_game(widget, rewind);
    return 0;
}

// CONTINUOUS, once per loop: on toward play_direction. Forward at 1x the history
// plays itself (core_session's DVR frame, with its sound); back, and 2x
// either way, step through the states at the game's rate (silent), by the
// clock so a faster display doesn't play faster. An end stops it, bouncing.
static void scrub_motion(DvrWidget* widget, CoreRewind* rewind, bool fast, uint64_t now_ms)
{
    uint64_t elapsed_ms = now_ms > widget->play_last_ms ? now_ms - widget->play_last_ms : 0;
    widget->play_last_ms = now_ms;
    int32_t direction = widget->play_direction;
    if (direction == 0)
    {
        return;
    }
    if (direction > 0 && !fast)
    {
        if (widget->play_stepping)
        {
            widget->play_stepping = false;   // let go after a 2x: the playback again
            widget->play_frames = 0.0;
            core_rewind_dvr_set_playing(rewind, true);
        }
        else if (!rewind->playing)
        {
            set_play_direction(widget, rewind, 0, now_ms);   // the history's end: the newest frame
            bump(widget, 1, now_ms, false);
        }
        return;
    }
    if (direction > 0 && !widget->play_stepping)
    {
        widget->play_stepping = true;   // 2x forward: stepped, not the playback
        core_rewind_dvr_set_playing(rewind, false);
    }
    double speed = fast ? SCRUB_FAST_SPEED : 1.0;
    double frames = widget->play_frames + static_cast<double>(elapsed_ms) * fps_of(rewind) / 1000.0 * speed;
    int32_t steps = static_cast<int32_t>(frames);
    steps = steps > SCRUB_MAX_STEPS ? SCRUB_MAX_STEPS : steps;
    widget->play_frames = frames - static_cast<double>(steps);
    if (steps > 0 && !core_rewind_dvr_step(rewind, direction * steps))
    {
        set_play_direction(widget, rewind, 0, now_ms);   // an end
        bump(widget, direction, now_ms, false);
    }
}

// UP / DOWN: to PREVIOUS or CURRENT, at the same frame; nothing changes, it's
// only looked at. Any motion stops; the previews are the new one's.
static void switch_lane(DvrWidget* widget, CoreRewind* rewind, bool previous, uint64_t now_ms)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    if (!position.lanes || position.on_kept == previous)
    {
        return;
    }
    set_play_direction(widget, rewind, 0, now_ms);
    uint64_t from = position.cursor;
    bool switched = core_rewind_dvr_switch_lane(rewind);
    build_previews(widget, rewind);
    SDL_Log("DVR: SWITCH, frame %llu -> %llu on %s%s", static_cast<unsigned long long>(from),
            static_cast<unsigned long long>(cursor_of(rewind)), lane_name(rewind), switched ? "" : " (failed)");
}

// --- State: REWIND held -----------------------------------------------------

DvrRewind dvr_widget_rewind(DvrWidget* widget, CoreRewind* rewind, bool held, uint64_t now_ms, uint64_t* played_from_ms)
{
    *played_from_ms = 0;
    follow_history(widget, rewind);
    if (widget->open)
    {
        return DvrRewind::none;
    }
    if (!widget->rewinding)
    {
        if (!held)
        {
            widget->rewind_held = false;
            return DvrRewind::none;
        }
        if (widget->rewind_held)
        {
            return DvrRewind::none;   // the press already did its part (it couldn't rewind, or the game stopped)
        }
        widget->rewind_held = true;
        if (!core_rewind_dvr_open(rewind))
        {
            return DvrRewind::show_dvr;   // off, no savestates, nothing recorded: the DVR's card says it
        }
        SDL_Log("REWIND: held, frame %llu", static_cast<unsigned long long>(cursor_of(rewind)));
        widget->rewinding = true;
        widget->rewound = false;
        widget->bump_ms = 0;
        widget->held_direction = -1;
        widget->held_since_ms = now_ms;
        widget->next_step_ms = now_ms + SNAPSHOT_REPEAT_MS;
        if (scrubbing(rewind))
        {
            set_play_direction(widget, rewind, -1, now_ms);
        }
        else
        {
            widget->rewound = core_rewind_dvr_step(rewind, -1);
        }
        return DvrRewind::rewinding;
    }
    if (held)
    {
        if (!scrubbing(rewind))
        {
            if (now_ms >= widget->next_step_ms)
            {
                widget->rewound = core_rewind_dvr_step(rewind, -1) || widget->rewound;
                widget->next_step_ms += SNAPSHOT_REPEAT_MS;
            }
            return DvrRewind::rewinding;
        }
        uint64_t before = cursor_of(rewind);
        scrub_motion(widget, rewind, now_ms - widget->held_since_ms >= SCRUB_FAST_AFTER_MS, now_ms);
        widget->rewound = widget->rewound || cursor_of(rewind) != before;
        return DvrRewind::rewinding;   // (at the oldest frame it waits there)
    }
    widget->rewind_held = false;
    widget->held_direction = 0;
    widget->play_direction = 0;
    if (widget->rewound)
    {
        *played_from_ms = play_on(widget, rewind, false, now_ms);
        return DvrRewind::played_on;
    }
    core_rewind_dvr_close(rewind);
    widget->rewinding = false;
    return DvrRewind::show_dvr;
}

// --- State: input every frame -----------------------------------------------

static bool pressed(const InputFrame* frame, InputAction action)
{
    return frame->pressed[static_cast<uint32_t>(action)];
}

static bool held(const InputFrame* frame, InputAction action)
{
    return frame->held[static_cast<uint32_t>(action)];
}

uint64_t dvr_widget_update(DvrWidget* widget, CoreRewind* rewind, const InputFrame* frame, uint64_t now_ms)
{
    if (frame->ui_gamepad >= 0)
    {
        widget->gamepad = frame->ui_gamepad;   // (also the hotkey that opens it)
    }
    follow_history(widget, rewind);
    if (!widget->open)
    {
        return 0;
    }
    // Which the hints name: the keyboard if a key did something, else the pads.
    for (uint32_t a = static_cast<uint32_t>(InputAction::ui_up); a <= static_cast<uint32_t>(InputAction::ui_alternate); a++)
    {
        if (frame->keyboard_pressed[a])
        {
            widget->keyboard = true;
        }
        else if (frame->pressed[a])
        {
            widget->keyboard = false;
        }
    }
    if (widget->asking)
    {
        return 0;   // the question has the buttons
    }
    // The keyboard's back (Escape) leaves at once.
    if (frame->keyboard_pressed[static_cast<uint32_t>(InputAction::ui_back)])
    {
        resume_game(widget, rewind);
        return 0;
    }
    // The holds. Only a press in here starts one (the button that opened the
    // DVR may still be down). A pad's ALTERNATE plays or pauses from here (a
    // tap); the keyboard's (F10) does nothing: Space is WATCH REPLAY (dvr_widget_apply).
    bool alternate_press = pressed(frame, InputAction::ui_alternate) &&
                           !frame->keyboard_pressed[static_cast<uint32_t>(InputAction::ui_alternate)];
    bool by_buttons = widget->hold_by == DvrHoldBy::buttons;
    DvrViewAction out = DvrViewAction::none;
    if (pressed(frame, InputAction::ui_accept) ||
        (held(frame, InputAction::ui_accept) && widget->hold == DvrViewAction::fork_here && by_buttons))
    {
        out = DvrViewAction::fork_here;
    }
    else if (pressed(frame, InputAction::ui_back) ||
             (held(frame, InputAction::ui_back) && widget->hold == DvrViewAction::resume_game && by_buttons))
    {
        out = DvrViewAction::resume_game;
    }
    else if (alternate_press && moving(widget, rewind))
    {
        pause_replay(widget, rewind, now_ms);
    }
    else if (alternate_press)
    {
        play_here(widget, rewind, now_ms);
    }
    uint64_t forked_ms = hold(widget, rewind, out, DvrHoldBy::buttons, now_ms);
    if (!widget->open)
    {
        return forked_ms;
    }
    if (pressed(frame, InputAction::ui_up))
    {
        switch_lane(widget, rewind, true, now_ms);
    }
    if (pressed(frame, InputAction::ui_down))
    {
        switch_lane(widget, rewind, false, now_ms);
    }
    if (pressed(frame, InputAction::ui_page_left))
    {
        jump(widget, rewind, -1, now_ms);
        widget->start_since_ms = now_ms == 0 ? 1 : now_ms;
    }
    // L held: to the start (Andrés, 2026-12-04); a tap is the jump above.
    if (!held(frame, InputAction::ui_page_left))
    {
        widget->start_since_ms = 0;
    }
    else if (widget->start_since_ms != 0 && now_ms - widget->start_since_ms >= DVR_HOLD_MS)
    {
        widget->start_since_ms = 0;
        to_start(rewind);
    }
    if (pressed(frame, InputAction::ui_page_right))
    {
        jump(widget, rewind, 1, now_ms);
    }

    // LEFT / RIGHT: the direction (CONTINUOUS) or a snapshot (SNAPSHOTS).
    int32_t press = pressed(frame, InputAction::ui_left) ? -1 : pressed(frame, InputAction::ui_right) ? 1 : 0;
    if (press != 0)
    {
        widget->held_direction = press;
        widget->held_since_ms = now_ms;
        widget->next_step_ms = now_ms + SNAPSHOT_REPEAT_MS;
        if (scrubbing(rewind))
        {
            set_play_direction(widget, rewind, press, now_ms);
        }
        else
        {
            step(widget, rewind, press, now_ms, false);
        }
    }
    bool still_held = widget->held_direction != 0 &&
                      held(frame, widget->held_direction < 0 ? InputAction::ui_left : InputAction::ui_right);
    if (!still_held)
    {
        widget->held_direction = 0;
    }
    if (scrubbing(rewind))
    {
        bool fast = still_held && widget->held_direction == widget->play_direction &&
                    now_ms - widget->held_since_ms >= SCRUB_FAST_AFTER_MS;
        scrub_motion(widget, rewind, fast, now_ms);
    }
    else if (still_held && press == 0 && now_ms >= widget->next_step_ms)
    {
        step(widget, rewind, widget->held_direction, now_ms, true);   // (repeats aren't logged)
        widget->next_step_ms += SNAPSHOT_REPEAT_MS;
    }
    return 0;
}

// --- State: the thumbnails --------------------------------------------------

// A thumbnail made on either timeline before the fork shows on both.
static bool thumb_fits(const DvrWidget* widget, const CoreRewind* rewind, uint32_t i, uint64_t frame)
{
        return widget->thumb_used[i] && widget->thumb_frame[i] == frame &&
           (widget->thumb_kept[i] == rewind->on_kept || !rewind->has_kept || frame < rewind->fork_frame);
}

static int32_t thumb_for(const DvrWidget* widget, const CoreRewind* rewind, uint64_t frame)
{
    for (uint32_t i = 0; i < DVR_VIEW_MAX_THUMBS; i++)
    {
        if (thumb_fits(widget, rewind, i, frame))
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

void dvr_widget_upload(DvrWidget* widget, CoreRewind* rewind, CoreSession* session, AppShell* shell)
{
    follow_history(widget, rewind);
    // Only when the core may be moved and put back: not while WATCHING, and
    // not after it (the core is then the game at the cursor, kept for B).
    if (!widget->open || rewind->playing || rewind->synced)
    {
        return;
    }
    CoreRewindPosition position = {};
    uint32_t first = 0;
    uint32_t count = 0;
    uint32_t selected = 0;
    visible_previews(widget, rewind, &position, &first, &count, &selected);

    // The missing one nearest the cursor.
    int32_t want = -1;
    for (uint32_t distance = 0; distance < DVR_VIEW_MAX_THUMBS && want < 0; distance++)
    {
        for (int32_t sign = -1; sign <= 1 && want < 0; sign += 2)
        {
            int64_t i = static_cast<int64_t>(selected) + sign * static_cast<int64_t>(distance);
            if (i >= 0 && i < static_cast<int64_t>(count) && thumb_for(widget, rewind, widget->previews[first + static_cast<uint32_t>(i)]) < 0)
            {
                want = static_cast<int32_t>(i);
            }
        }
    }
    if (want < 0)
    {
        return;
    }
    // A free texture, or one holding a preview not shown now.
    int32_t slot = -1;
    for (uint32_t t = 0; t < DVR_VIEW_MAX_THUMBS && slot < 0; t++)
    {
        bool shown = false;
        for (uint32_t i = 0; i < count && widget->thumb_used[t]; i++)
        {
            shown = shown || thumb_fits(widget, rewind, t, widget->previews[first + i]);
        }
        if (!shown)
        {
            slot = static_cast<int32_t>(t);
        }
    }
    if (slot < 0)
    {
        return;
    }
    uint64_t now_ms = SDL_GetTicks();
    if (now_ms < widget->next_thumb_ms)
    {
        return;
    }
    // Its picture: the core goes there and comes back to the cursor.
    uint64_t started = SDL_GetTicksNS();
    uint64_t frame = widget->previews[first + static_cast<uint32_t>(want)];
    if (core_rewind_dvr_seek(rewind, frame) &&
        core_session_copy_picture(session, shell, &widget->thumbs[slot]))
    {
        widget->thumb_used[slot] = true;
        widget->thumb_frame[slot] = frame;
        widget->thumb_kept[slot] = rewind->on_kept;
    }
    core_rewind_dvr_seek(rewind, position.cursor);
    uint64_t cost = SDL_GetTicksNS() - started;
    widget->next_thumb_ms = cost > THUMB_SLOW_NS ? now_ms + cost * THUMB_SPACING / 1000000 : 0;
}

void dvr_widget_destroy(DvrWidget* widget, AppShell* shell)
{
    for (uint32_t i = 0; i < DVR_VIEW_MAX_THUMBS; i++)
    {
        video_texture_destroy(&widget->thumbs[i], shell);
        widget->thumb_used[i] = false;
    }
}

// --- State: the strip's view and its words ----------------------------------

float dvr_widget_strip_height(const DvrWidget* widget, const CoreRewind* rewind, int32_t scale)
{
    return widget->open && rewind->dvr_open ? dvr_view_height(&widget->view, scale) : 0.0f;
}

// A hint's control: its name, or the RetroPad's (nothing named).
static const char* named(const char* name, const char* retropad)
{
    return name[0] == '\0' ? retropad : name;
}

// The controller whose controls the hints name: the keyboard's first when
// it was used last, else the gamepad used last, else port 1's first gamepad
// (-1: none, the RetroPad's names).
static int32_t hint_controller(const DvrWidget* widget, const InputSystem* input)
{
    InputDeviceKind kind = widget->keyboard ? InputDeviceKind::keyboard : InputDeviceKind::gamepad;
    if (!widget->keyboard && widget->gamepad >= 0 && static_cast<size_t>(widget->gamepad) < input->controllers.size())
    {
        const InputDevice* device =
            input_devices_find_const(&input->devices, input->controllers[static_cast<size_t>(widget->gamepad)].device_id);
        if (device != nullptr && device->connected && device->kind == kind)
        {
            return widget->gamepad;
        }
    }
    for (size_t m = 0; m < input->ports[0].size(); m++)
    {
        uint32_t controller = input->ports[0][m];
        const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
        if (device != nullptr && device->connected && device->kind == kind)
        {
            return static_cast<int32_t>(controller);
        }
    }
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[c].device_id);
        if (device != nullptr && device->connected && device->kind == kind && !device->game_only)
        {
            return static_cast<int32_t>(c);
        }
    }
    return -1;
}

// A face button's enum from input_window_action_face (0 none, 1 A, 2 B, 3 X, 4 Y).
static DvrViewFace face_of(const InputSystem* input, uint32_t controller, InputAction action)
{
    const DvrViewFace faces[5] = {DvrViewFace::none, DvrViewFace::a, DvrViewFace::b, DvrViewFace::x, DvrViewFace::y};
    uint32_t face = input_window_action_face(input, controller, action);
    return faces[face < 5 ? face : 0];
}

void dvr_widget_name_keys(DvrWidget* widget, const InputSystem* input, const InputSdl* sdl, const InputLayouts* layouts)
{
    widget->key_accept[0] = '\0';
    widget->key_watch[0] = '\0';
    widget->key_back[0] = '\0';
    widget->key_pages[0] = '\0';
    widget->face_accept = DvrViewFace::none;
    widget->face_watch = DvrViewFace::none;
    widget->face_back = DvrViewFace::none;
    if (!widget->open)
    {
        return;
    }
    int32_t found = hint_controller(widget, input);
    if (found < 0)
    {
        return;
    }
    uint32_t controller = static_cast<uint32_t>(found);
    if (!widget->keyboard)
    {
        widget->face_accept = face_of(input, controller, InputAction::ui_accept);
        widget->face_back = face_of(input, controller, InputAction::ui_back);
        widget->face_watch = face_of(input, controller, InputAction::ui_alternate);
    }
    input_window_action_label(input, sdl, layouts, controller, InputAction::ui_accept, widget->key_accept,
                              sizeof(widget->key_accept));
    input_window_action_label(input, sdl, layouts, controller, InputAction::ui_back, widget->key_back,
                              sizeof(widget->key_back));
    if (widget->keyboard)
    {
        // WATCH REPLAY on the keyboard is Space, not ALTERNATE's key (dvr_widget_draw).
        std::snprintf(widget->key_watch, sizeof(widget->key_watch), "SPACE");
    }
    else
    {
        input_window_action_label(input, sdl, layouts, controller, InputAction::ui_alternate, widget->key_watch,
                                  sizeof(widget->key_watch));
    }
    char left[32] = {};
    char right[32] = {};
    bool has_left = input_window_action_label(input, sdl, layouts, controller, InputAction::ui_page_left, left, sizeof(left));
    bool has_right = input_window_action_label(input, sdl, layouts, controller, InputAction::ui_page_right, right, sizeof(right));
    if (widget->keyboard)
    {
        button_guide_short_key(widget->key_accept, sizeof(widget->key_accept));   // ENTER, ESC, PG UP, PG DN
        button_guide_short_key(widget->key_back, sizeof(widget->key_back));
        button_guide_short_key(left, sizeof(left));
        button_guide_short_key(right, sizeof(right));
    }
    if (has_left && has_right)
    {
        button_names_pair(left, right, widget->key_pages, sizeof(widget->key_pages));
    }
}

// Copies a key that ends in a note ("A (HOLD)") into `key`, cut before the
// note; the note is what follows ("(HOLD)"), or "" when there is none.
static const char* split_note(char* key, size_t size, const char* full)
{
    std::snprintf(key, size, "%s", full);
    char* gap = std::strstr(key, " (");
    if (gap == nullptr)
    {
        return "";
    }
    *gap = '\0';
    return gap + 1;
}

// One hint more in a row; it holds DVR_VIEW_MAX_HINTS and no more.
static void add_hint(DvrView* view, uint32_t row, DvrViewHint hint)
{
    if (view->hint_count[row] >= DVR_VIEW_MAX_HINTS)
    {
        return;
    }
    view->hints[row][view->hint_count[row]] = hint;
    view->hint_count[row]++;
}

// One move more in the LEGEND.
static void add_move(DvrView* view, DvrViewHint hint)
{
    if (view->legend_move_count < DVR_VIEW_MAX_HINTS)
    {
        view->legend_moves[view->legend_move_count] = hint;
        view->legend_move_count++;
    }
}

// The view from where the cursor is now (the game stopping closes it
// first: the history's DVR closed with it).
void dvr_widget_prepare(DvrWidget* widget, const CoreRewind* rewind, const Localization* strings, bool touch_screen, bool by_buttons,
                        uint64_t now_ms)
{
    bool touch = touch_screen && !by_buttons;
    follow_history(widget, rewind);
    if (!widget->open)
    {
        return;
    }
    DvrView* view = &widget->view;
    CoreRewindPosition position = {};
    double fps = fps_of(rewind);
    uint32_t first = 0;
    uint32_t count = 0;
    uint32_t selected = 0;
    visible_previews(widget, rewind, &position, &first, &count, &selected);

    view->touch = touch;
    view->covered = widget->asking;
    view->count = count;
    view->selected = selected;
    bool is_moving = moving(widget, rewind);
    view->playing = is_moving;
    view->bump_direction = 0;
    if (widget->bump_ms != 0 && now_ms >= widget->bump_ms)
    {
        float since = static_cast<float>(now_ms - widget->bump_ms) / 1000.0f;
        if (since < DVR_VIEW_BUMP_SECONDS)
        {
            view->bump_direction = widget->bump_direction;
            view->bump_seconds = since;
        }
    }
    view->between = 0.0f;
    if (selected + 1 < count)
    {
        uint64_t here = widget->previews[first + selected];
        uint64_t next = widget->previews[first + selected + 1];
        view->between = static_cast<float>(position.cursor - here) / static_cast<float>(next - here);
    }
    const char* now_word = piccolo_text(strings, Str::dvr_now);
    for (uint32_t i = 0; i < count; i++)
    {
        DvrViewThumb* thumb = &view->thumbs[i];
        uint64_t frame = widget->previews[first + i];
        format_time(thumb->label, sizeof(thumb->label), frame, position.newest, fps, false, now_word);
        thumb->after = frame > position.cursor;
        int32_t t = thumb_for(widget, rewind, frame);
        thumb->texture = t >= 0 ? widget->thumbs[t].ui_texture : 0;
        if (t >= 0)
        {
            video_texture_uv_max(&widget->thumbs[t], &thumb->u_max, &thumb->v_max);
            if (widget->core_aspect > 0.0f)
            {
                view->aspect = widget->core_aspect;
            }
            else if (widget->thumbs[t].content_height > 0)
            {
                view->aspect = static_cast<float>(widget->thumbs[t].content_width) /
                               static_cast<float>(widget->thumbs[t].content_height);
            }
        }
    }

    // Where the other timeline leaves this one, along the track (dvr_view's places).
    view->timelines = position.lanes;
    view->fork_at = track_place(widget, first, count, position.fork);

    format_time(widget->readout, sizeof(widget->readout), position.cursor, position.newest, fps, true, now_word);
    uint64_t end = timeline_end(&position);   // the cursor's timeline's own end
    uint32_t span = static_cast<uint32_t>(static_cast<double>(end > position.oldest ? end - position.oldest : 0) / fps);
    char length[16] = {};
    std::snprintf(length, sizeof(length), "%u:%02u", span / 60, span % 60);
    std::snprintf(widget->recorded, sizeof(widget->recorded), piccolo_text(strings, Str::dvr_recorded), length);
    bool scrub = scrubbing(rewind);
    if (scrub)
    {
        std::snprintf(widget->mode, sizeof(widget->mode), "%s", piccolo_text(strings, Str::dvr_mode_scrub));
    }
    else
    {
        std::snprintf(widget->mode, sizeof(widget->mode), piccolo_text(strings, Str::dvr_mode_snapshots),
                      rewind->settings.snapshot_seconds);
    }
    view->fork_fill = hold_fill(widget, DvrViewAction::fork_here, now_ms);
    view->resume_fill = hold_fill(widget, DvrViewAction::resume_game, now_ms);
    // The controls' names (dvr_widget_name_keys), or the RetroPad's.
    const char* hold_key = piccolo_text(strings, Str::dvr_hold_key);
    const char* hold_button = piccolo_text(strings, Str::dvr_hold_button);
    std::snprintf(widget->fork_key, sizeof(widget->fork_key), hold_key, named(widget->key_accept, "B"));
    // (The keyboard's back isn't held.)
    std::snprintf(widget->resume_key, sizeof(widget->resume_key), widget->keyboard ? "%s" : hold_key, named(widget->key_back, "A"));
    // A pad's ALTERNATE is a tap (PLAY / PAUSE); the keyboard's Space holds for WATCH REPLAY.
    bool pad_plays = by_buttons && !widget->keyboard;
    std::snprintf(widget->watch_key, sizeof(widget->watch_key), is_moving || pad_plays ? "%s" : hold_key,
                  named(widget->key_watch, "Y"));
    std::snprintf(widget->speed_key, sizeof(widget->speed_key), hold_key, "\xE2\x97\x80 \xE2\x96\xB6");   // ◀ ▶
    std::snprintf(widget->hold_fork, sizeof(widget->hold_fork), hold_button, piccolo_text(strings, Str::dvr_fork_here));
    std::snprintf(widget->hold_resume, sizeof(widget->hold_resume), hold_button, piccolo_text(strings, Str::dvr_resume_game));
    std::snprintf(widget->hold_watch, sizeof(widget->hold_watch), hold_button, piccolo_text(strings, Str::dvr_watch));

    // The hints: moving on top, acting below (touch: the same as buttons,
    // with arrows for the steps).
    const char* switch_label = piccolo_text(strings, position.on_kept ? Str::dvr_to_current : Str::dvr_to_previous);
    const char* jump_label = piccolo_text(strings, scrub ? Str::dvr_hint_jump : Str::dvr_hint_snapshot);
    view->hint_count[0] = 0;
    view->hint_count[1] = 0;
    if (touch)
    {
        add_hint(view, 0, {.label = "\xE2\x97\x80", .action = DvrViewAction::back});
        if (scrub)
        {
            add_hint(view, 0, {.label = piccolo_text(strings, Str::dvr_jump_back), .action = DvrViewAction::jump_back});
            add_hint(view, 0, {.label = piccolo_text(strings, Str::dvr_jump_forward), .action = DvrViewAction::jump_forward});
        }
        add_hint(view, 0, {.label = "\xE2\x96\xB6", .action = DvrViewAction::forward});
        if (position.lanes)
        {
            add_hint(view, 0, {.label = switch_label, .action = DvrViewAction::switch_timeline});
        }
    }
    else
    {
        add_hint(view, 0, {.key = "\xE2\x97\x80\xE2\x96\xB6",   // ◀▶
                           .label = piccolo_text(strings, scrub ? Str::dvr_hint_play : Str::dvr_hint_snapshot)});
        if (scrub)   // (in SNAPSHOTS L / R do what LEFT / RIGHT do)
        {
            add_hint(view, 0, {.key = named(widget->key_pages, "L R"), .label = jump_label});
        }
        if (position.lanes)
        {
            add_hint(view, 0, {.key = "\xE2\x96\xB2\xE2\x96\xBC", .label = switch_label,   // ▲▼
                               .action = DvrViewAction::switch_timeline});
        }
    }
    add_hint(view, 1, {.key = widget->fork_key, .face = widget->face_accept,
                       .label = touch ? widget->hold_fork : piccolo_text(strings, Str::dvr_fork_here), .hold = true,
                       .fill = view->fork_fill, .action = DvrViewAction::fork_here});
    const char* watch_words = piccolo_text(strings, is_moving ? Str::dvr_pause : pad_plays ? Str::dvr_play : Str::dvr_watch);
    float watch_fill = hold_fill(widget, DvrViewAction::watch, now_ms);
    DvrViewAction watch_action = is_moving ? DvrViewAction::pause : DvrViewAction::watch;
    add_hint(view, 1, {.key = widget->watch_key, .face = widget->face_watch, .label = touch && !is_moving ? widget->hold_watch : watch_words, .lit = is_moving,
                       .hold = !is_moving && !pad_plays, .fill = watch_fill, .action = watch_action});

    // The phone's LEGEND: what moves, then the three holds.
    view->legend_touch = !by_buttons;
    view->legend_move_count = 0;
    if (by_buttons)
    {
        add_move(view, {.key = "\xE2\x97\x80 \xE2\x96\xB6",   // ◀ ▶
                        .label = piccolo_text(strings, scrub ? Str::dvr_legend_direction : Str::dvr_hint_snapshot)});
        if (scrub)
        {
            const char* speed_note = split_note(widget->legend_keys[0], sizeof(widget->legend_keys[0]), widget->speed_key);
            add_move(view, {.key = widget->legend_keys[0], .note = speed_note, .label = piccolo_text(strings, Str::dvr_legend_speed)});
            add_move(view, {.key = named(widget->key_pages, "L R"), .label = jump_label});
        }
        if (position.lanes)
        {
            add_move(view, {.key = "\xE2\x96\xB2 \xE2\x96\xBC", .label = switch_label});   // ▲ ▼
        }
    }
    else
    {
        // (SNAPSHOTS: ◀◀ / ▶▶ go to the oldest / newest.)
        add_move(view, {.label = "\xE2\x97\x80", .action = DvrViewAction::back});
        add_move(view, {.label = scrub ? piccolo_text(strings, Str::dvr_jump_back) : "\xE2\x97\x80\xE2\x97\x80",
                        .action = DvrViewAction::jump_back});
        add_move(view, {.label = scrub ? piccolo_text(strings, Str::dvr_jump_forward) : "\xE2\x96\xB6\xE2\x96\xB6",
                        .action = DvrViewAction::jump_forward});
        add_move(view, {.label = "\xE2\x96\xB6", .action = DvrViewAction::forward});
        if (position.lanes)
        {
            add_move(view, {.label = switch_label, .action = DvrViewAction::switch_timeline});
        }
    }
    const char* hold_word = piccolo_text(strings, Str::dvr_legend_hold);
    const char* watch_touch = is_moving ? "" : hold_word;   // PAUSE is pressed
    // By buttons, the keys' chips without "(HOLD)", which follows them dim.
    const char* watch_note = split_note(widget->legend_keys[1], sizeof(widget->legend_keys[1]), widget->watch_key);
    const char* fork_note = split_note(widget->legend_keys[2], sizeof(widget->legend_keys[2]), widget->fork_key);
    const char* resume_note = split_note(widget->legend_keys[3], sizeof(widget->legend_keys[3]), widget->resume_key);
    view->legend_holds[0] = {.key = by_buttons ? widget->legend_keys[1] : watch_touch,
                             .face = by_buttons ? widget->face_watch : DvrViewFace::none,
                             .note = by_buttons ? watch_note : "", .label = watch_words, .hold = !is_moving && !pad_plays,
                             .fill = watch_fill, .action = watch_action};
    view->legend_holds[1] = {.key = by_buttons ? widget->legend_keys[2] : hold_word,
                             .face = by_buttons ? widget->face_accept : DvrViewFace::none,
                             .note = by_buttons ? fork_note : "", .label = piccolo_text(strings, Str::dvr_fork_here),
                             .hold = true, .fill = view->fork_fill, .action = DvrViewAction::fork_here};
    view->legend_holds[2] = {.key = by_buttons ? widget->legend_keys[3] : hold_word,
                             .face = by_buttons ? widget->face_back : DvrViewFace::none,
                             .note = by_buttons ? resume_note : "",
                             .label = piccolo_text(strings, Str::dvr_resume_game), .hold = true, .fill = view->resume_fill,
                             .action = DvrViewAction::resume_game};
}

void dvr_widget_state(DvrWidgetState* state, const DvrWidget* widget, const CoreRewind* rewind, const Localization* strings, bool phone,
                      float game_aspect)
{
    state->phone = phone;
    state->game_aspect = game_aspect;
    state->strings = strings;
    state->asking = widget->asking;
    Str what = Str::dvr_state_paused;
    if (scrubbing(rewind) ? widget->play_direction > 0 : rewind->playing)
    {
        what = Str::dvr_state_playing;
    }
    else if (scrubbing(rewind) && widget->play_direction < 0)
    {
        what = Str::dvr_state_back;
    }
    state->text.title = piccolo_text(strings, Str::dvr_title);
    state->text.state = piccolo_text(strings, what);
    // (SNAPSHOTS never plays back.)
    state->text.widest_state = piccolo_text(strings, scrubbing(rewind) ? Str::dvr_state_back : Str::dvr_state_playing);
    state->text.mode = widget->mode;
    state->text.timeline = !widget->view.timelines ? "" : piccolo_text(strings, rewind->on_kept ? Str::dvr_previous : Str::dvr_current);
    state->text.recorded = widget->recorded;
    state->text.readout = widget->readout;
    state->text.fork_tag = piccolo_text(strings, rewind->on_kept ? Str::dvr_tag_current : Str::dvr_tag_previous);
    state->text.resume_key = widget->view.touch ? "" : widget->resume_key;
    state->text.resume_face = widget->face_back;
    state->text.resume = widget->view.touch ? widget->hold_resume : piccolo_text(strings, Str::dvr_resume_game);
    state->text.legend = piccolo_text(strings, Str::dvr_legend);
}

bool dvr_widget_phone_game_area(const DvrWidget* widget, const CoreRewind* rewind, float screen_width, float screen_height, int32_t scale,
                                float game_aspect, float* width, float* height)
{
    if (!widget->open || !rewind->dvr_open || scale <= 0)
    {
        return false;
    }
    float block = static_cast<float>(scale);
    DvrPhoneAreas areas;
    dvr_view_phone_areas(&widget->view, screen_width / block, screen_height / block, game_aspect, &areas);
    *width = std::floor(areas.game_width * block);
    *height = std::floor(areas.game_height * block);
    return true;
}

// --- Drawing ----------------------------------------------------------------

RetroUiAnswer dvr_widget_draw_question(const Localization* strings, RetroUiFont* pixel_font, int32_t scale)
{
    // As wide as the text wants, never wider than the screen.
    float width = 240.0f * static_cast<float>(scale);
    float room = ImGui::GetIO().DisplaySize.x - 8.0f * static_cast<float>(scale);
    RetroUiQuestion question = {};
    question.id = "dvr_replace";
    question.title = piccolo_text(strings, Str::dvr_replace_title);
    question.text = piccolo_text(strings, Str::dvr_replace_text);
    question.yes = piccolo_text(strings, Str::dvr_fork_here);
    question.no = piccolo_text(strings, Str::dvr_replace_no);
    question.width = width < room ? width : room;
    question.no_first = true;
    retro_ui_push_theme(pixel_font, scale);
    RetroUiAnswer answer = retro_ui_question(&question, true);
    retro_ui_pop_theme();
    return answer;
}

void dvr_widget_draw(DvrWidget* widget, const DvrWidgetState* state, RetroUiFont* pixel_font, int32_t scale,
                     DvrWidgetAction* action)
{
    if (!widget->open)
    {
        return;
    }
    DvrViewInput input = {};
    if (state->phone)
    {
        // The phone: the panel at touch size (the game is fitted into its
        // room by the frontend: dvr_widget_phone_game_area).
        float block = static_cast<float>(scale > 0 ? scale : 1);
        const ImGuiIO& io = ImGui::GetIO();
        DvrPhoneAreas areas;
        dvr_view_phone_areas(&widget->view, io.DisplaySize.x / block, io.DisplaySize.y / block, state->game_aspect, &areas);
        dvr_view_draw_phone(&widget->view, pixel_font, scale, &state->text, &areas, &input);
        action->dragging = input.dragging;
        action->drag_from = input.drag_from;
        action->drag_moved = input.drag_moved;
    }
    else
    {
        dvr_view_draw(&widget->view, pixel_font, scale, &state->text, &input);
    }
    action->held = input.held;
    if (state->asking)
    {
        // The question over the strip: nothing under it is touched.
        action->dragging = false;
        action->held = DvrViewAction::none;
        action->answer = dvr_widget_draw_question(state->strings, pixel_font, scale);
        return;
    }
    // WATCH REPLAY / PAUSE on the keyboard: Space (not an interface action of the router).
    if (!ui_toolkit_wants_text())
    {
        action->space_pressed = retro_ui_key_pressed(RetroUiKey::space, false);
        action->space_down = retro_ui_key_down(RetroUiKey::space);
        action->keyboard = action->space_pressed;
    }
    action->press = input.action;
    action->clicked = input.clicked;
}

// --- Apply: clicks, taps and drags ------------------------------------------

// The phone's -5 S / +5 S (CONTINUOUS: as L / R), or ◀◀ / ▶▶ (SNAPSHOTS: the
// oldest / the newest snapshot of the cursor's timeline).
static void jump_or_end(DvrWidget* widget, CoreRewind* rewind, int32_t direction, uint64_t now_ms)
{
    if (scrubbing(rewind))
    {
        jump(widget, rewind, direction, now_ms);
        return;
    }
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    uint64_t from = position.cursor;
    core_rewind_dvr_seek(rewind, direction < 0 ? position.oldest : timeline_end(&position));
    if (cursor_of(rewind) == from)
    {
        bump(widget, direction, now_ms, false);
    }
    SDL_Log("DVR: %s, frame %llu -> %llu", direction < 0 ? "OLDEST" : "NEWEST", static_cast<unsigned long long>(from),
            static_cast<unsigned long long>(cursor_of(rewind)));
}

// Past this (in pictures) from where the finger went down, CONTINUOUS moves; at
// one picture away it moves DRAG_SPEED times real time, more further out
// (Andrés, 2026-11-26: slow near the start, faster the further you drag).
constexpr float  DRAG_DEAD  = 0.15f;
constexpr double DRAG_SPEED = 4.0;

// The phone's strip held by a finger: the finger going right goes back in
// time (the pictures follow it).
static void drag(DvrWidget* widget, CoreRewind* rewind, const DvrWidgetAction* action, uint64_t now_ms)
{
    if (!action->dragging)
    {
        widget->dragging = false;
        return;
    }
    if (!widget->dragging)
    {
        widget->dragging = true;
        widget->drag_last_ms = now_ms;
        widget->drag_frames = 0.0;
        if (scrubbing(rewind))
        {
            set_play_direction(widget, rewind, 0, now_ms);   // a held finger takes over from WATCH
        }
        else if (rewind->playing)
        {
            pause_replay(widget, rewind, now_ms);
        }
        SDL_Log("DVR: drag, frame %llu", static_cast<unsigned long long>(cursor_of(rewind)));
    }
    double seconds = static_cast<double>(now_ms - widget->drag_last_ms) / 1000.0;
    widget->drag_last_ms = now_ms;
    if (scrubbing(rewind))
    {
        float away = std::fabs(action->drag_from) - DRAG_DEAD;
        if (away <= 0.0f)
        {
            return;
        }
        double speed = DRAG_SPEED * static_cast<double>(away) * static_cast<double>(away + DRAG_DEAD);   // grows with distance
        widget->drag_frames += speed * fps_of(rewind) * seconds;
        int32_t frames = static_cast<int32_t>(widget->drag_frames);
        if (frames > 0)
        {
            widget->drag_frames -= frames;
            step(widget, rewind, action->drag_from > 0.0f ? -frames : frames, now_ms, true);
        }
        return;
    }
    // SNAPSHOTS: a snapshot per picture the strip slides.
    widget->drag_frames += static_cast<double>(action->drag_moved);
    while (widget->drag_frames >= 1.0)
    {
        widget->drag_frames -= 1.0;
        step(widget, rewind, -1, now_ms, true);
    }
    while (widget->drag_frames <= -1.0)
    {
        widget->drag_frames += 1.0;
        step(widget, rewind, 1, now_ms, true);
    }
}

uint64_t dvr_widget_apply(DvrWidget* widget, CoreRewind* rewind, const DvrWidgetAction* action, uint64_t now_ms)
{
    uint64_t played_from_ms = 0;
    if (widget->asking)
    {
        if (action->answer == RetroUiAnswer::yes)
        {
            return play_on(widget, rewind, true, now_ms);
        }
        if (action->answer == RetroUiAnswer::no)
        {
            dvr_widget_cancel_question(widget);
        }
        return 0;
    }
    if (action->keyboard)
    {
        widget->keyboard = true;
    }
    // A click / tap: as the buttons do.
    if (action->clicked >= 0)
    {
        CoreRewindPosition position = {};
        uint32_t first = 0;
        uint32_t count = 0;
        uint32_t selected = 0;
        visible_previews(widget, rewind, &position, &first, &count, &selected);
        if (static_cast<uint32_t>(action->clicked) < count)
        {
            core_rewind_dvr_seek(rewind, widget->previews[first + static_cast<uint32_t>(action->clicked)]);
            keep_watching(widget, rewind, cursor_of(rewind) >= timeline_end(&position));
        }
    }
    drag(widget, rewind, action, now_ms);
    switch (action->press)
    {
    case DvrViewAction::jump_back:
    case DvrViewAction::jump_forward:
        jump_or_end(widget, rewind, action->press == DvrViewAction::jump_back ? -1 : 1, now_ms);
        break;
    case DvrViewAction::back:
    case DvrViewAction::forward:
    {
        int32_t direction = action->press == DvrViewAction::back ? -1 : 1;   // a press of LEFT / RIGHT
        if (scrubbing(rewind))
        {
            set_play_direction(widget, rewind, direction, now_ms);
        }
        else
        {
            step(widget, rewind, direction, now_ms, false);
        }
        break;
    }
    case DvrViewAction::pause:
        pause_replay(widget, rewind, now_ms);
        widget->pointer_spent = true;
        break;
    case DvrViewAction::switch_timeline:
        switch_lane(widget, rewind, !rewind->on_kept, now_ms);
        break;
    case DvrViewAction::watch:
    case DvrViewAction::fork_here:
    case DvrViewAction::resume_game:
        break;   // held, not pressed (below)
    case DvrViewAction::none:
        break;
    }
    if (action->held == DvrViewAction::none && action->press == DvrViewAction::none)
    {
        widget->pointer_spent = false;
    }
    DvrViewAction by_space = DvrViewAction::none;
    if (action->space_pressed && moving(widget, rewind))
    {
        pause_replay(widget, rewind, now_ms);
    }
    else if (action->space_pressed ||
             (action->space_down && widget->hold == DvrViewAction::watch && widget->hold_by == DvrHoldBy::space))
    {
        by_space = DvrViewAction::watch;
    }
    hold(widget, rewind, by_space, DvrHoldBy::space, now_ms);
    if (widget->open)
    {
        DvrViewAction by_pointer = widget->pointer_spent ? DvrViewAction::none : action->held;
        played_from_ms = hold(widget, rewind, by_pointer, DvrHoldBy::pointer, now_ms);
    }
    return played_from_ms;
}
