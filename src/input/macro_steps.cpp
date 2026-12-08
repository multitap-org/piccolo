#include "macro_steps.h"

uint32_t macro_steps_add(std::vector<InputMacroStep>* steps, int32_t at, uint16_t frames)
{
    InputMacroStep step = {};
    step.frames = frames == 0 ? 1 : frames;   // (no buttons: a pause until EDIT gives it some)
    size_t where = at < 0 ? 0 : static_cast<size_t>(at) + 1;
    where = where > steps->size() ? steps->size() : where;
    steps->insert(steps->begin() + static_cast<long>(where), step);
    return static_cast<uint32_t>(where);
}

void macro_steps_delete(std::vector<InputMacroStep>* steps, uint32_t at)
{
    if (at < steps->size())
    {
        steps->erase(steps->begin() + static_cast<long>(at));
    }
}

uint32_t macro_steps_move(std::vector<InputMacroStep>* steps, uint32_t at, bool up)
{
    if (at >= steps->size() || (up && at == 0) || (!up && at + 1 >= steps->size()))
    {
        return at;
    }
    uint32_t to = up ? at - 1 : at + 1;
    InputMacroStep moved = (*steps)[at];
    (*steps)[at] = (*steps)[to];
    (*steps)[to] = moved;
    return to;
}

void macro_steps_set_frames(std::vector<InputMacroStep>* steps, uint32_t at, int32_t frames, int32_t max)
{
    if (at >= steps->size())
    {
        return;
    }
    frames = frames < 1 ? 1 : (frames > max ? max : frames);
    (*steps)[at].frames = static_cast<uint16_t>(frames);
}

int32_t macro_steps_after_delete(int32_t selected, uint32_t deleted)
{
    int32_t gone = static_cast<int32_t>(deleted);
    return selected == gone ? -1 : (selected > gone ? selected - 1 : selected);
}

void macro_steps_set_lengths(std::vector<InputMacroStep>* steps, bool pauses, uint16_t frames)
{
    for (size_t i = 0; i < steps->size(); i++)
    {
        if (((*steps)[i].buttons == 0) == pauses)
        {
            (*steps)[i].frames = frames;
        }
    }
}
