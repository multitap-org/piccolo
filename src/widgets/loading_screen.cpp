#include "loading_screen.h"

#include "imgui.h"   // the display's size, for the touch scale
#include "piccolo_text.h"
#include "retro_ui.h"
#include "touch_ui.h"

void loading_screen_state(const Localization* strings, int32_t done, int32_t total, uint64_t now_ms,
                          LoadingViewState* state)
{
    *state = LoadingViewState{};
    state->title = "piccolo";   // the name, as HOME's header (a logo later)
    state->text = piccolo_text(strings, Str::loading_preparing_files);
    state->progress = total > 0 ? static_cast<float>(done) / static_cast<float>(total) : -1.0f;
    state->now_ms = now_ms;
}

void loading_screen_draw(const LoadingViewState* state, RetroUiFont* pixel_font)
{
    const ImGuiIO& io = ImGui::GetIO();
    TouchUi ui = {};
    ui.font = pixel_font;
    ui.scale = touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y);
    ui.palette = *retro_ui_palette();
    loading_view_draw(&ui, state);
}
