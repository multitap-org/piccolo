#include "macro_recorder.h"

double macro_recorder_fps(double core_fps)
{
    return core_fps > 1.0 ? core_fps : 60.0;
}

void macro_recorder_steps(const std::vector<uint64_t>* times, const std::vector<uint16_t>* buttons, uint64_t end_ms,
                          double fps, std::vector<InputMacroStep>* steps)
{
    steps->clear();
    if (times->empty())
    {
        return;   // nothing was pressed
    }
    std::vector<uint64_t> at = *times;
    std::vector<uint16_t> held = *buttons;
    at.push_back(end_ms);   // the end of the last change
    held.push_back(0);
    for (size_t i = 0; i + 1 < at.size(); i++)
    {
        uint64_t from = static_cast<uint64_t>(static_cast<double>(at[i] - at[0]) * fps / 1000.0 + 0.5);
        uint64_t to = static_cast<uint64_t>(static_cast<double>(at[i + 1] - at[0]) * fps / 1000.0 + 0.5);
        if (to <= from)
        {
            continue;   // shorter than a frame
        }
        uint64_t frames = to - from;
        if (!steps->empty() && steps->back().buttons == held[i])
        {
            frames += steps->back().frames;
            steps->pop_back();
        }
        InputMacroStep step = {};
        step.buttons = held[i];
        step.frames = static_cast<uint16_t>(frames < MACRO_FRAMES_MAX ? frames : MACRO_FRAMES_MAX);
        steps->push_back(step);
    }
    while (!steps->empty() && steps->back().buttons == 0)
    {
        steps->pop_back();   // the wait at the end
    }
}

void macro_recorder_start(MacroRecorder* recorder, InputSystem* input, uint64_t now_ms)
{
    recorder->state = MacroRecording::getting_ready;
    recorder->ms = now_ms;
    recorder->times.clear();
    recorder->buttons.clear();
    input->suspended = true;
    input->suspended_one = false;
}

uint64_t macro_recorder_seconds_left(const MacroRecorder* recorder, uint64_t now_ms)
{
    if (recorder->state != MacroRecording::getting_ready)
    {
        return 0;
    }
    uint64_t elapsed = now_ms - recorder->ms;
    return elapsed < MACRO_GET_READY_MS ? (MACRO_GET_READY_MS - elapsed + 999) / 1000 : 0;
}

void macro_recorder_cancel(MacroRecorder* recorder, InputSystem* input)
{
    if (recorder->state != MacroRecording::off)
    {
        recorder->state = MacroRecording::off;
        input->suspended = false;
    }
}

// The recording ends at `end_ms`: the router runs again, and what was pressed
// becomes steps. False when nothing was pressed (`steps` is left as it was).
static bool recorder_finish(MacroRecorder* recorder, InputSystem* input, double fps, uint64_t end_ms,
                            std::vector<InputMacroStep>* steps)
{
    recorder->state = MacroRecording::off;
    input->suspended = false;
    if (recorder->times.empty())
    {
        return false;
    }
    macro_recorder_steps(&recorder->times, &recorder->buttons, end_ms, fps, steps);
    return true;
}

bool macro_recorder_update(MacroRecorder* recorder, InputSystem* input, uint32_t controller, uint32_t port, double fps,
                           uint64_t now_ms, std::vector<InputMacroStep>* steps)
{
    if (recorder->state == MacroRecording::off)
    {
        return false;
    }
    if (recorder->state == MacroRecording::getting_ready)
    {
        if (now_ms - recorder->ms >= MACRO_GET_READY_MS)
        {
            recorder->state = MacroRecording::recording;
            recorder->ms = now_ms;
        }
        return false;
    }
    uint16_t held = input_controller_pad_buttons(input, controller, port);
    uint16_t last = recorder->buttons.empty() ? 0 : recorder->buttons.back();
    if (held != last)
    {
        recorder->times.push_back(now_ms);   // (the first press starts it)
        recorder->buttons.push_back(held);
        recorder->ms = now_ms;
    }
    bool started = !recorder->times.empty();
    if ((started && held == 0 && now_ms - recorder->ms >= MACRO_IDLE_STOP_MS) ||
        (started && now_ms - recorder->times[0] >= MACRO_RECORD_MAX_MS) ||
        (!started && now_ms - recorder->ms >= MACRO_RECORD_MAX_MS))
    {
        return recorder_finish(recorder, input, fps, held == 0 ? recorder->ms : now_ms, steps);
    }
    return false;
}

bool macro_recorder_stop(MacroRecorder* recorder, InputSystem* input, double fps, uint64_t now_ms,
                         std::vector<InputMacroStep>* steps)
{
    if (recorder->state == MacroRecording::recording)
    {
        return recorder_finish(recorder, input, fps, now_ms, steps);
    }
    macro_recorder_cancel(recorder, input);
    return false;
}
