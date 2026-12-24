#include "bind_capture.h"

static void capture_begin(BindCapture* capture, InputSystem* input, uint64_t now_ms)
{
    capture->started_ms = now_ms;
    input_capture_begin(input, capture->device_id);
}

void bind_capture_start(BindCapture* capture, InputSystem* input, uint32_t device_id, InputAction action, uint32_t row,
                        uint64_t now_ms)
{
    capture->active = true;
    capture->all = false;
    capture->actions.clear();
    capture->actions.push_back(action);
    capture->at = 0;
    capture->row = row;
    capture->device_id = device_id;
    capture_begin(capture, input, now_ms);
}

void bind_capture_start_all(BindCapture* capture, InputSystem* input, uint32_t device_id, const InputAction* actions,
                            uint32_t count, uint64_t now_ms)
{
    capture->active = true;
    capture->all = true;
    capture->actions.clear();
    for (uint32_t i = 0; i < count; i++)
    {
        capture->actions.push_back(actions[i]);
    }
    capture->at = 0;
    capture->row = 0;
    capture->device_id = device_id;
    capture_begin(capture, input, now_ms);
}

InputAction bind_capture_action(const BindCapture* capture)
{
    if (!capture->active || capture->at >= capture->actions.size())
    {
        return InputAction::count;
    }
    return capture->actions[capture->at];
}

uint32_t bind_capture_rows(const BindCapture* capture, bool waiting, uint32_t count)
{
    uint32_t rows = count > 0 ? count : 1;
    return waiting && capture->row >= rows ? capture->row + 1 : rows;
}

void bind_capture_end(BindCapture* capture, InputSystem* input)
{
    capture->active = false;
    capture->all = false;
    input_capture_cancel(input);
}

void bind_capture_next(BindCapture* capture, InputSystem* input, uint64_t now_ms)
{
    if (capture->all && capture->at + 1 < capture->actions.size())
    {
        capture->at++;
        capture->row = 0;
        capture_begin(capture, input, now_ms);
        return;
    }
    bind_capture_end(capture, input);
}

BindCaptured bind_capture_update(BindCapture* capture, InputSystem* input, uint64_t now_ms, InputSource* source)
{
    if (!capture->active)
    {
        return BindCaptured::nothing;
    }
    uint64_t since = now_ms - capture->started_ms;
    InputSource taken = {};
    if ((!capture->all || since >= BIND_CAPTURE_COOL_OFF_MS) && input_capture_poll(input, now_ms, &taken))
    {
        if (taken.type == InputSourceType::key && taken.code == BIND_CAPTURE_HID_ESCAPE)
        {
            // input_capture_poll already ended the input capture with what it
            // took, so there is nothing to cancel here.
            capture->active = false;
            capture->all = false;
            return BindCaptured::ended;
        }
        *source = taken;
        return BindCaptured::source;
    }
    InputSource held = {};
    bool holding = input_capture_candidate(input, &held);   // no time-out while a control is being held
    uint64_t wait_ms = input->settings.press_ms + (capture->all ? BIND_CAPTURE_COOL_OFF_MS : 0);
    if (!input->capture.active || (!holding && since > wait_ms))
    {
        bind_capture_next(capture, input, now_ms);
        return capture->active ? BindCaptured::nothing : BindCaptured::ended;
    }
    return BindCaptured::nothing;
}

void bind_capture_progress(const BindCapture* capture, const InputSystem* input, uint64_t now_ms, uint64_t* elapsed_ms,
                           uint64_t* total_ms)
{
    *elapsed_ms = 0;
    *total_ms = 0;
    if (!capture->active)
    {
        return;
    }
    *elapsed_ms = now_ms - capture->started_ms;
    *total_ms = input->settings.press_ms + (capture->all ? BIND_CAPTURE_COOL_OFF_MS : 0);
}

uint64_t bind_capture_seconds_left(const BindCapture* capture, const InputSystem* input, uint64_t now_ms)
{
    uint64_t elapsed = 0;
    uint64_t total = 0;
    bind_capture_progress(capture, input, now_ms, &elapsed, &total);
    return elapsed < total ? (total - elapsed + 999) / 1000 : 0;
}
