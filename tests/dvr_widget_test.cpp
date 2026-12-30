// Checks the DVR widget's input (dvr_widget.h) on host-libretro's test core,
// with no window and nothing drawn:
//
//   REWIND held rewinds and, let go, plays on from there (PREVIOUS
//   untouched, no question); let go with nothing rewound, or where rewind is off, the DVR should show.
//   The gamepad's two ways out need a hold of 1 s: let go before, nothing
//   happens; the fill follows the time. The mouse's / a finger's the same.
//   The keyboard's back (Escape) leaves at once, the game as it was.
//   A fork that would lose PREVIOUS asks first; CANCEL changes nothing,
//   YES forks. REWIND's doesn't ask.
//
// Left out: the drawing, the thumbnails and the key names (stubs below).
//
// Usage: piccolo_dvr_widget_test <test core>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "core_rewind.h"
#include "dvr_widget.h"
#include "host_log.h"
#include "input_bindings.h"
#include "input_window.h"
#include "libretro_host.h"
#include "localization.h"
#include "piccolo_text.h"
#include "ui_toolkit.h"
#include "test_check.h"

// What the widget asks of the windows and the toolkit, not tested here.
bool input_window_action_label(const InputSystem*, const InputSdl*, const InputLayouts*, uint32_t, InputAction, char* out, size_t)
{
    out[0] = '\0';
    return false;
}

uint32_t input_window_action_face(const InputSystem*, uint32_t, InputAction)
{
    return 0;
}

bool ui_toolkit_wants_text()
{
    return false;
}

static void play(CoreRewind* rewind, LibretroHost* host, uint32_t frames)
{
    for (uint32_t i = 0; i < frames; i++)
    {
        LibretroInputState input = {};
        libretro_host_set_input(host, &input);
        core_rewind_before_frame(rewind, &input);
        libretro_host_run_frame(host);
        core_rewind_after_frame(rewind, 1000000);
        if (core_rewind_recording(rewind))
        {
            rewind_recorder_drain(&rewind->recorder);   // faster than a game: no state skipped
        }
    }
}

static void start(CoreRewind* rewind, LibretroHost* host, RewindMode mode, uint32_t frames)
{
    rewind->settings.mode = mode;
    rewind->settings.memory_bytes = static_cast<size_t>(16) << 20;
    rewind->settings.snapshot_seconds = 1;
    check(core_rewind_start(rewind, host, 60.0), "start: recording");
    play(rewind, host, frames);
}

// One loop of the widget with `action` down (pressed this loop or held).
static uint64_t step(DvrWidget* widget, CoreRewind* rewind, InputAction action, bool pressed, bool keyboard, uint64_t now_ms)
{
    InputFrame frame = {};
    uint32_t a = static_cast<uint32_t>(action);
    frame.pressed[a] = pressed;
    frame.held[a] = true;
    frame.keyboard_pressed[a] = pressed && keyboard;
    return dvr_widget_update(widget, rewind, &frame, now_ms);
}

static uint64_t nothing(DvrWidget* widget, CoreRewind* rewind, uint64_t now_ms)
{
    InputFrame frame = {};
    return dvr_widget_update(widget, rewind, &frame, now_ms);
}

static void test_rewind(LibretroHost* host, const Localization* strings)
{
    DvrWidget* widget = new DvrWidget{};
    CoreRewind rewind = {};
    uint64_t played = 0;
    check(dvr_widget_rewind(widget, &rewind, true, 1000, &played) == DvrRewind::show_dvr, "REWIND: rewind off, the DVR says why");
    check(dvr_widget_rewind(widget, &rewind, true, 1020, &played) == DvrRewind::none, "REWIND: once per press");
    check(dvr_widget_rewind(widget, &rewind, false, 1040, &played) == DvrRewind::none && !rewind.dvr_open, "REWIND: let go, nothing");

    start(&rewind, host, RewindMode::scrub, 300);
    check(dvr_widget_rewind(widget, &rewind, true, 2000, &played) == DvrRewind::rewinding && widget->rewinding && !widget->open,
          "REWIND: held, no DVR window");
    for (uint64_t now = 2016; now <= 2200; now += 16)
    {
        dvr_widget_rewind(widget, &rewind, true, now, &played);
    }
    CoreRewindPosition position = {};
    core_rewind_dvr_position(&rewind, &position);
    check(position.cursor < 299 && position.cursor > 280, "REWIND: at 1x at first");
    for (uint64_t now = 2216; now <= 3200; now += 16)
    {
        dvr_widget_rewind(widget, &rewind, true, now, &played);
    }
    core_rewind_dvr_position(&rewind, &position);
    uint64_t at = position.cursor;
    check(at < 200, "REWIND: 2x while it's held");
    check(dvr_widget_rewind(widget, &rewind, false, 3216, &played) == DvrRewind::played_on && played == 3216,
          "REWIND: let go, the game plays on");
    check(!widget->rewinding && !rewind.dvr_open && rewind.frame == at && !rewind.has_kept, "REWIND: from there, no PREVIOUS made");

    // With a PREVIOUS: only CURRENT is cut.
    play(&rewind, host, 200);
    core_rewind_dvr_open(&rewind);
    core_rewind_dvr_seek(&rewind, 150);
    core_rewind_dvr_resume_here(&rewind);   // a fork: the future left is PREVIOUS
    play(&rewind, host, 200);
    uint32_t kept_count = rewind.kept.count;
    dvr_widget_rewind(widget, &rewind, true, 5000, &played);
    for (uint64_t now = 5016; now <= 5500; now += 16)
    {
        dvr_widget_rewind(widget, &rewind, true, now, &played);
    }
    check(dvr_widget_rewind(widget, &rewind, false, 5516, &played) == DvrRewind::played_on && !widget->asking,
          "REWIND: with a PREVIOUS, no question");
    check(rewind.has_kept && rewind.kept.count == kept_count, "REWIND: PREVIOUS untouched");

    // After a swap: still what is being played.
    core_rewind_dvr_open(&rewind);
    core_rewind_dvr_switch_lane(&rewind);
    core_rewind_dvr_resume_here(&rewind);
    play(&rewind, host, 200);
    kept_count = rewind.kept.count;
    dvr_widget_rewind(widget, &rewind, true, 6000, &played);
    for (uint64_t now = 6016; now <= 6500; now += 16)
    {
        dvr_widget_rewind(widget, &rewind, true, now, &played);
    }
    check(!rewind.on_kept, "REWIND: on CURRENT after a swap");
    check(dvr_widget_rewind(widget, &rewind, false, 6516, &played) == DvrRewind::played_on && rewind.kept.count == kept_count,
          "REWIND: PREVIOUS untouched after a swap");

    // The oldest frame: it waits there; let go, it plays on from it.
    for (uint64_t now = 8000; now <= 40000; now += 16)
    {
        dvr_widget_rewind(widget, &rewind, true, now, &played);
    }
    core_rewind_dvr_position(&rewind, &position);
    check(position.cursor == position.oldest, "REWIND: stops at the oldest frame");
    check(dvr_widget_rewind(widget, &rewind, false, 40016, &played) == DvrRewind::played_on, "REWIND: and plays on from it");

    // A tap shorter than a frame.
    play(&rewind, host, 60);
    dvr_widget_rewind(widget, &rewind, true, 50000, &played);
    check(dvr_widget_rewind(widget, &rewind, false, 50004, &played) == DvrRewind::show_dvr && !rewind.dvr_open,
          "REWIND: nothing rewound, the DVR shows");

    // The game stops under it.
    dvr_widget_rewind(widget, &rewind, true, 60000, &played);
    core_rewind_stop(&rewind);
    check(dvr_widget_rewind(widget, &rewind, true, 60016, &played) == DvrRewind::none && !widget->rewinding, "REWIND: the game stopped");

    // SNAPSHOTS: one per press, then one a second; none to go to: the DVR.
    CoreRewind snapshots = {};
    dvr_widget_rewind(widget, &snapshots, false, 60020, &played);
    start(&snapshots, host, RewindMode::snapshots, 30);
    dvr_widget_rewind(widget, &snapshots, true, 70000, &played);
    check(dvr_widget_rewind(widget, &snapshots, false, 70500, &played) == DvrRewind::show_dvr, "REWIND: one snapshot only, the DVR shows");
    play(&snapshots, host, 570);
    dvr_widget_rewind(widget, &snapshots, true, 80000, &played);
    core_rewind_dvr_position(&snapshots, &position);
    check(position.cursor == 480, "REWIND: a press is a snapshot");
    dvr_widget_rewind(widget, &snapshots, true, 81001, &played);
    core_rewind_dvr_position(&snapshots, &position);
    check(position.cursor == 420, "REWIND: then one a second");
    check(dvr_widget_rewind(widget, &snapshots, false, 81100, &played) == DvrRewind::played_on && snapshots.frame == 420,
          "REWIND: and plays on from it");
    core_rewind_stop(&snapshots);
    check(dvr_widget_open(widget, &snapshots, strings, 1) == false, "open: the game stopped, refused");
    delete widget;
}

static void test_holds(LibretroHost* host, const Localization* strings)
{
    DvrWidget* widget = new DvrWidget{};
    CoreRewind rewind = {};
    start(&rewind, host, RewindMode::scrub, 300);
    check(dvr_widget_open(widget, &rewind, strings, 1000), "holds: opens");

    // RESUME GAME on a gamepad.
    check(step(widget, &rewind, InputAction::ui_back, false, false, 1000) == 0 && widget->hold == DvrViewAction::none,
          "holds: a button down before the DVR opened starts nothing");
    step(widget, &rewind, InputAction::ui_back, true, false, 2000);
    step(widget, &rewind, InputAction::ui_back, false, false, 2500);
    dvr_widget_prepare(widget, &rewind, strings, false, true, 2500);
    check(widget->view.resume_fill > 0.49f && widget->view.resume_fill < 0.51f && widget->view.fork_fill == 0.0f,
          "holds: half of RESUME GAME's key filled");
    step(widget, &rewind, InputAction::ui_back, false, false, 2999);
    check(widget->open, "holds: not before 1 s");
    nothing(widget, &rewind, 3000);
    dvr_widget_prepare(widget, &rewind, strings, false, true, 3000);
    check(widget->open && widget->view.resume_fill == 0.0f, "holds: let go, nothing happens");
    step(widget, &rewind, InputAction::ui_back, true, false, 4000);
    step(widget, &rewind, InputAction::ui_back, false, false, 5000);
    check(!widget->open && rewind.frame == 300, "holds: RESUME GAME after 1 s, the game as it was");

    // FORK FROM HERE.
    dvr_widget_open(widget, &rewind, strings, 6000);
    core_rewind_dvr_seek(&rewind, 150);
    step(widget, &rewind, InputAction::ui_accept, true, false, 6000);
    check(step(widget, &rewind, InputAction::ui_accept, false, false, 6999) == 0 && widget->open, "holds: FORK not before 1 s");
    check(step(widget, &rewind, InputAction::ui_accept, false, false, 7000) == 7000 && !widget->open && rewind.frame == 150,
          "holds: FORK FROM HERE after 1 s");

    // Escape: at once, from wherever the cursor is, even while FORK is held.
    play(&rewind, host, 50);
    dvr_widget_open(widget, &rewind, strings, 8000);
    core_rewind_dvr_seek(&rewind, 100);
    step(widget, &rewind, InputAction::ui_accept, true, false, 8000);
    check(step(widget, &rewind, InputAction::ui_back, true, true, 8100) == 0 && !widget->open && rewind.frame == 200,
          "holds: Escape leaves at once, the game as it was");

    // The mouse / a finger.
    dvr_widget_open(widget, &rewind, strings, 9000);
    DvrWidgetAction action = {};
    action.held = DvrViewAction::resume_game;
    dvr_widget_apply(widget, &rewind, &action, 9000);
    dvr_widget_apply(widget, &rewind, &action, 9900);
    nothing(widget, &rewind, 9900);
    check(widget->open && widget->hold == DvrViewAction::resume_game, "holds: a finger's hold survives the buttons' loop");
    action.held = DvrViewAction::none;
    dvr_widget_apply(widget, &rewind, &action, 9950);
    action.held = DvrViewAction::resume_game;
    dvr_widget_apply(widget, &rewind, &action, 10000);
    check(widget->open, "holds: a finger lifted starts over");
    dvr_widget_apply(widget, &rewind, &action, 11000);
    check(!widget->open, "holds: a finger's RESUME GAME after 1 s");
    core_rewind_stop(&rewind);
    delete widget;
}

// A pad: PLAY / PAUSE a tap, L held the start. Space: WATCH REPLAY held; PAUSE: a press.
static void test_watch(LibretroHost* host, const Localization* strings, RewindMode mode)
{
    DvrWidget* widget = new DvrWidget{};
    CoreRewind rewind = {};
    start(&rewind, host, mode, 600);
    dvr_widget_open(widget, &rewind, strings, 1000);
    CoreRewindPosition position = {};
    // A pad's ALTERNATE (Andrés, 2026-12-04): a tap plays from here, a tap pauses; L held goes to the start.
    core_rewind_dvr_position(&rewind, &position);
    uint64_t here = position.cursor;
    step(widget, &rewind, InputAction::ui_alternate, true, false, 1000);
    core_rewind_dvr_position(&rewind, &position);
    check(rewind.playing && position.cursor == here && widget->hold == DvrViewAction::none, "play: a tap plays from here");
    step(widget, &rewind, InputAction::ui_alternate, false, false, 1100);
    dvr_widget_prepare(widget, &rewind, strings, false, true, 1100);
    check(!widget->view.legend_holds[0].hold && widget->view.legend_holds[0].action == DvrViewAction::pause,
          "play: the line is PAUSE, pressed");
    step(widget, &rewind, InputAction::ui_alternate, true, false, 1200);
    check(!rewind.playing, "play: a tap pauses");
    step(widget, &rewind, InputAction::ui_alternate, false, false, 1300);
    dvr_widget_prepare(widget, &rewind, strings, false, true, 1300);
    check(!widget->view.legend_holds[0].hold, "play: PLAY is a tap, not held");
    step(widget, &rewind, InputAction::ui_page_left, true, false, 2000);
    step(widget, &rewind, InputAction::ui_page_left, false, false, 2500);
    core_rewind_dvr_position(&rewind, &position);
    check(position.cursor != position.oldest, "start: L held, not before 1 s");
    step(widget, &rewind, InputAction::ui_page_left, false, false, 3000);
    core_rewind_dvr_position(&rewind, &position);
    check(position.cursor == position.oldest, "start: L held 1 s, the start");
    check(!rewind.playing, "start: still before, still after");
    core_rewind_dvr_seek(&rewind, here);
    nothing(widget, &rewind, 3010);
    step(widget, &rewind, InputAction::ui_alternate, true, false, 3020);
    step(widget, &rewind, InputAction::ui_alternate, false, false, 3030);
    check(rewind.playing, "start: playing again");
    step(widget, &rewind, InputAction::ui_page_left, true, false, 3040);
    step(widget, &rewind, InputAction::ui_page_left, false, false, 4040);
    core_rewind_dvr_position(&rewind, &position);
    check(position.cursor == position.oldest && rewind.playing, "start: playing before, it plays on from the start");
    step(widget, &rewind, InputAction::ui_alternate, true, false, 4050);
    step(widget, &rewind, InputAction::ui_alternate, false, false, 4060);
    check(!rewind.playing, "start: and pauses as always");
    nothing(widget, &rewind, 3100);

    // Space.
    DvrWidgetAction space = {};
    space.space_pressed = true;
    space.space_down = true;
    dvr_widget_apply(widget, &rewind, &space, 7000);
    space.space_pressed = false;
    dvr_widget_apply(widget, &rewind, &space, 7999);
    check(!rewind.playing, "watch: Space not before 1 s");
    nothing(widget, &rewind, 7999);
    dvr_widget_apply(widget, &rewind, &space, 8000);
    check(rewind.playing, "watch: Space held plays");
    space.space_pressed = true;
    dvr_widget_apply(widget, &rewind, &space, 9000);
    check(!rewind.playing, "watch: Space pauses");

    // The mouse / a finger: pausing isn't the start of a hold.
    DvrWidgetAction finger = {};
    dvr_widget_apply(widget, &rewind, &finger, 9500);
    finger.held = DvrViewAction::watch;
    dvr_widget_apply(widget, &rewind, &finger, 10000);
    dvr_widget_apply(widget, &rewind, &finger, 11000);
    check(rewind.playing, "watch: a finger held plays");
    finger.held = DvrViewAction::none;
    finger.press = DvrViewAction::pause;
    dvr_widget_apply(widget, &rewind, &finger, 12000);
    check(!rewind.playing, "watch: a tap on PAUSE pauses");
    finger.press = DvrViewAction::none;
    finger.held = DvrViewAction::watch;
    dvr_widget_apply(widget, &rewind, &finger, 12010);
    dvr_widget_apply(widget, &rewind, &finger, 13500);
    check(!rewind.playing, "watch: that mouse press doesn't hold too");
    dvr_widget_close(widget, &rewind);
    core_rewind_stop(&rewind);
    delete widget;
}

// What the screen effects follow.
static void test_tape(LibretroHost* host, const Localization* strings, RewindMode mode)
{
    DvrWidget* widget = new DvrWidget{};
    CoreRewind rewind = {};
    start(&rewind, host, mode, 600);
    check(dvr_widget_tape(widget, &rewind, 900) == DvrTape::still, "tape: still with the DVR closed");
    dvr_widget_open(widget, &rewind, strings, 1000);
    core_rewind_dvr_seek(&rewind, 300);
    check(dvr_widget_tape(widget, &rewind, 1000) == DvrTape::still, "tape: still when it opens");
    step(widget, &rewind, InputAction::ui_alternate, true, false, 1000);
    check(dvr_widget_tape(widget, &rewind, 1000) == DvrTape::play, "tape: the recording plays");
    step(widget, &rewind, InputAction::ui_alternate, true, false, 1100);
    check(dvr_widget_tape(widget, &rewind, 1100) == DvrTape::still, "tape: paused");
    step(widget, &rewind, InputAction::ui_right, true, false, 1200);
    step(widget, &rewind, InputAction::ui_right, false, false, 1600);
    check(dvr_widget_tape(widget, &rewind, 1600) == DvrTape::forward, "tape: RIGHT held");
    step(widget, &rewind, InputAction::ui_left, true, false, 1700);
    step(widget, &rewind, InputAction::ui_left, false, false, 2100);
    check(dvr_widget_tape(widget, &rewind, 2100) == DvrTape::back, "tape: LEFT held");
    dvr_widget_close(widget, &rewind);
    check(dvr_widget_tape(widget, &rewind, 2200) == DvrTape::still, "tape: closed again");
    core_rewind_stop(&rewind);
    delete widget;
}

// The words of the buttons: alone by touch, with the control's name by buttons.
static void test_names(LibretroHost* host, const Localization* strings)
{
    DvrWidget* widget = new DvrWidget{};
    CoreRewind rewind = {};
    start(&rewind, host, RewindMode::scrub, 300);
    dvr_widget_open(widget, &rewind, strings, 1000);
    std::snprintf(widget->key_accept, sizeof(widget->key_accept), "A");
    std::snprintf(widget->key_back, sizeof(widget->key_back), "B");
    std::snprintf(widget->key_watch, sizeof(widget->key_watch), "X");
    std::snprintf(widget->key_pages, sizeof(widget->key_pages), "LB RB");
    dvr_widget_prepare(widget, &rewind, strings, true, false, 1000);
    const DvrView* view = &widget->view;
    check(view->touch && view->legend_touch && view->legend_move_count == 4 && view->legend_moves[0].key[0] == '\0',
          "names: by touch, arrows and steps without keys");
    for (uint32_t i = 0; i < DVR_VIEW_HOLDS; i++)
    {
        check(view->legend_holds[i].key[0] == '\0' && view->legend_holds[i].hold, "names: by touch, no key: the label and its ring");
    }
    dvr_widget_prepare(widget, &rewind, strings, true, true, 1010);
    check(!view->touch && !view->legend_touch, "names: a gamepad drives, keys on a touch screen too");
    check(std::strcmp(view->legend_holds[0].key, "X") == 0 && !view->legend_holds[0].hold &&
              view->legend_holds[0].action == DvrViewAction::watch &&
              std::strcmp(view->legend_holds[1].key, "A") == 0 && view->legend_holds[1].hold &&
              view->legend_holds[1].action == DvrViewAction::fork_here &&
              std::strcmp(view->legend_holds[2].key, "B") == 0 && view->legend_holds[2].hold &&
              view->legend_holds[2].action == DvrViewAction::resume_game,
          "names: the three holds, in the mockup's order");
    check(view->legend_move_count == 3 && std::strcmp(view->legend_moves[2].key, "LB RB") == 0, "names: the moves' keys");
    widget->keyboard = true;
    std::snprintf(widget->key_back, sizeof(widget->key_back), "ESC");
    dvr_widget_prepare(widget, &rewind, strings, true, true, 1020);
    check(std::strcmp(view->legend_holds[2].key, "ESC") == 0, "names: Escape isn't held");
    dvr_widget_close(widget, &rewind);
    core_rewind_stop(&rewind);
    delete widget;
}

static void test_question(LibretroHost* host, const Localization* strings)
{
    DvrWidget* widget = new DvrWidget{};
    CoreRewind rewind = {};
    start(&rewind, host, RewindMode::scrub, 300);
    dvr_widget_open(widget, &rewind, strings, 1000);
    core_rewind_dvr_seek(&rewind, 150);
    step(widget, &rewind, InputAction::ui_accept, true, false, 1000);
    step(widget, &rewind, InputAction::ui_accept, false, false, 2000);
    check(!widget->open && !widget->asking, "question: not for the first fork");
    play(&rewind, host, 150);

    dvr_widget_open(widget, &rewind, strings, 3000);
    core_rewind_dvr_seek(&rewind, 200);
    step(widget, &rewind, InputAction::ui_accept, true, false, 3000);
    check(step(widget, &rewind, InputAction::ui_accept, false, false, 4000) == 0 && widget->open && widget->asking,
          "question: the second fork asks");
    uint64_t fork_before = rewind.fork_frame;
    step(widget, &rewind, InputAction::ui_back, true, true, 4100);
    step(widget, &rewind, InputAction::ui_up, true, false, 4150);
    check(widget->open && widget->asking && !rewind.on_kept, "question: the DVR takes no buttons under it");
    DvrWidgetAction action = {};
    action.answer = RetroUiAnswer::no;
    check(dvr_widget_apply(widget, &rewind, &action, 4200) == 0 && widget->open && !widget->asking, "question: CANCEL, the DVR stays");
    check(rewind.fork_frame == fork_before && rewind.frame == 300 && core_rewind_dvr_fork_loses_kept(&rewind),
          "question: CANCEL changes nothing");
    step(widget, &rewind, InputAction::ui_accept, false, false, 5500);
    check(!widget->asking, "question: the button still down doesn't ask again");

    step(widget, &rewind, InputAction::ui_accept, true, false, 6000);
    step(widget, &rewind, InputAction::ui_accept, false, false, 7000);
    check(widget->asking, "question: asked again");
    action.answer = RetroUiAnswer::yes;
    check(dvr_widget_apply(widget, &rewind, &action, 7100) == 7100 && !widget->open && !widget->asking && rewind.frame == 200,
          "question: YES forks");

    // Answered YES once: the next fork replaces without asking, until a new game.
    check(widget->replace_confirmed, "question: YES is remembered");
    play(&rewind, host, 100);
    dvr_widget_open(widget, &rewind, strings, 7200);
    core_rewind_dvr_seek(&rewind, 50);
    check(core_rewind_dvr_fork_loses_kept(&rewind), "question: the next fork would lose PREVIOUS");
    step(widget, &rewind, InputAction::ui_accept, true, false, 7200);
    check(step(widget, &rewind, InputAction::ui_accept, false, false, 8200) == 8200 && !widget->asking && !widget->open,
          "question: not asked again this game");
    dvr_widget_new_game(widget);
    check(!widget->replace_confirmed, "question: a new game asks again");
    widget->replace_confirmed = true;

    // On PREVIOUS it doesn't ask: the two swap.
    play(&rewind, host, 100);
    dvr_widget_open(widget, &rewind, strings, 7500);
    step(widget, &rewind, InputAction::ui_up, true, false, 7500);
    check(rewind.on_kept, "switch: UP looks at PREVIOUS");
    step(widget, &rewind, InputAction::ui_down, true, false, 7510);
    check(!rewind.on_kept, "switch: DOWN is back on CURRENT");
    step(widget, &rewind, InputAction::ui_up, true, false, 7520);
    core_rewind_dvr_seek(&rewind, 180);
    step(widget, &rewind, InputAction::ui_accept, true, false, 7600);
    check(step(widget, &rewind, InputAction::ui_accept, false, false, 8600) == 8600 && !widget->asking && !widget->open &&
              rewind.frame == 180 && rewind.has_kept,
          "question: not on PREVIOUS, the game plays on there");

    // The game stops with the question up.
    play(&rewind, host, 100);
    dvr_widget_open(widget, &rewind, strings, 8000);
    core_rewind_dvr_seek(&rewind, 250);
    step(widget, &rewind, InputAction::ui_accept, true, false, 8000);
    step(widget, &rewind, InputAction::ui_accept, false, false, 9000);
    core_rewind_stop(&rewind);
    nothing(widget, &rewind, 9100);
    check(!widget->open && !widget->asking, "question: gone with the game");
    delete widget;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_dvr_widget_test <test core>\n");
        return 1;
    }
    host_log_set_min_level(LogLevel::warning);
    LibretroHost* host = new LibretroHost{};
    LibretroHostConfig config;
    check(libretro_host_load_core(host, argv[1], &config) && libretro_host_load_game(host, nullptr), "test core loaded");
    Localization strings;
    check(localization_init(&strings, piccolo_strings_table(), text_id(Str::count)), "the English texts");
    test_rewind(host, &strings);
    test_holds(host, &strings);
    test_names(host, &strings);
    test_watch(host, &strings, RewindMode::scrub);
    test_watch(host, &strings, RewindMode::snapshots);
    test_tape(host, &strings, RewindMode::scrub);
    test_tape(host, &strings, RewindMode::snapshots);
    test_question(host, &strings);
    libretro_host_unload_core(host);
    delete host;
    return test_result("dvr widget");
}
