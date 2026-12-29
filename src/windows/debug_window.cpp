// The debug window drawn with retroui (debug_window.h). No toolkit calls.

#include "debug_window.h"

#include "retro_ui.h"
#include "retro_ui_controls.h"

// Which build this is.
static void draw_build(const DebugWindowState* state)
{
    if (state->commit[0] == '\0')
    {
        retro_ui_text_format("piccolo %s", state->version);
        return;
    }
    retro_ui_text_format("piccolo %s, commit %s", state->version, state->commit);
}

// The lines of STATISTICS' card (fps_meter.h), without its graph.
static void draw_statistics(const DebugWindowState* state)
{
    if (!state->game_running)
    {
        retro_ui_dim_text("The statistics show while a game runs.", nullptr);
        return;
    }
    const FpsMeterCard* card = &state->statistics;
    retro_ui_text(card->title);
    for (uint32_t i = 0; i < card->line_count; i++)
    {
        retro_ui_text_format("%s: %s", card->lines[i].label, card->lines[i].text);
    }
}

static void press(DebugWindowAction* action, bool pressed, DebugWindowPress what)
{
    if (pressed)
    {
        action->press = what;
    }
}

// The knobs' sliders line up in a column after the widest label.
static void snow_label(const char* label)
{
    float column = retro_ui_label_column_width(retro_ui_text_width("DRIFT RIGHT (0..)"));
    float left = retro_ui_cursor_x();
    retro_ui_label(label);
    retro_ui_same_line_at(left + column);
}

static void snow_slider(const char* label, const char* id, float* value, float min, float max, const char* format)
{
    snow_label(label);
    retro_ui_slider(id, value, min, max, format);
}

static void snow_slider_int(const char* label, const char* id, int32_t* value, int32_t min, int32_t max,
                            const char* format)
{
    snow_label(label);
    retro_ui_slider_int(id, value, min, max, format);
}

// EXPERIMENTAL FEATURES: a line on what they are, then a saved check per
// feature with its help under it (as SHOW EXPERIMENTAL CORES in CORE MANAGER).
// The sentences wrap at the window's edge: the window is as wide as its
// other lines, at any UI size (Andrés, 2026-12-27).
static void draw_experimental(const DebugWindowState* state, DebugWindowAction* action)
{
    static const char* const IDS[DEBUG_EXPERIMENTAL_COUNT] = {"experimental_link_cable", "experimental_run_ahead",
                                                                           "experimental_netplay"};
    retro_ui_dim_text_wrapped_at(state->experimental_help, 0.0f);
    for (uint32_t i = 0; i < DEBUG_EXPERIMENTAL_COUNT; i++)
    {
        retro_ui_check(IDS[i], state->experimental[i].label, &action->experimental[i]);
        retro_ui_dim_text_wrapped_at(state->experimental[i].help, 0.0f);
    }
}

// The menu snow and its sleigh, an easter egg (retroui's snow_view).
static void draw_snow(const DebugWindowState* state, DebugWindowAction* action)
{
    static const char* const SNOW_NAMES[3] = {"AUTO", "ON", "OFF"};
    uint32_t current = static_cast<uint32_t>(action->snow);
    retro_ui_label("SNOW");
    retro_ui_same_line();
    if (retro_ui_begin_choice("snow", SNOW_NAMES[current]))
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            if (retro_ui_choice_item(i, SNOW_NAMES[i], i == current))
            {
                action->snow = static_cast<DebugSnow>(i);
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_dim_text(state->snow_in_season ? "AUTO: in season (December 24 to 28), it falls."
                                            : "AUTO: out of season (December 24 to 28), no snow.",
                      nullptr);
    retro_ui_dim_text("It falls in MAIN MENU and over widgets, never in GAME.", nullptr);
    retro_ui_begin_disabled(!state->snow_falling);
    press(action, retro_ui_button("SLEIGH NOW"), DebugWindowPress::sleigh_now);
    retro_ui_end_disabled();
    retro_ui_same_line();
    retro_ui_dim_text(state->snow_falling ? "On December 25 it crosses once a minute."
                                          : "The snow must be falling: set SNOW to ON first.",
                      nullptr);

    // The knobs, live (memory only; DEFAULTS is the look as shipped).
    SnowParams* params = &action->snow_params;
    snow_slider_int("FLAKES: 1 PER", "snow_density", &params->pixels_per_flake, 50, 2000, "%d retro px");
    snow_slider_int("STEPS A SECOND", "snow_hz", &params->step_hz, 6, 120, "%d Hz");
    snow_slider("FALL", "snow_fall", &params->fall, 0.0f, 4.0f, "%.2f px a step");
    snow_slider("FALL EXTRA (0..)", "snow_fall_extra", &params->fall_extra, 0.0f, 4.0f, "%.2f px a step");
    snow_slider("DRIFT RIGHT (0..)", "snow_drift", &params->drift, 0.0f, 4.0f, "%.2f px a step");
    snow_slider_int("SHADES TO PANEL", "snow_spread", &params->shade_spread, 0, 100, "%d%%");
    if (retro_ui_button("DEFAULTS"))
    {
        *params = SnowParams{};
    }
    retro_ui_same_line();
    press(action, retro_ui_button("FROM THE SKY"), DebugWindowPress::snow_restart);
}

void debug_window_draw(const DebugWindowState* state, RetroUiFont* pixel_font, int32_t scale, DebugWindowAction* action)
{
    *action = {};
    action->drawn = true;
    action->snow = state->snow;
    for (uint32_t i = 0; i < DEBUG_EXPERIMENTAL_COUNT; i++)
    {
        action->experimental[i] = state->experimental[i].on;
    }
    action->snow_params = state->snow_params;

    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow window = {};
    window.id = "debug";
    window.title = "piccolo";
    window.x = 40.0f;
    window.y = 80.0f;
    if (retro_ui_window_begin(&window, scale, &action->closed))
    {
        draw_build(state);
        draw_statistics(state);
        // The sections under the numbers fold away, closed at first (Andrés, testing rounds 1 and 2).
        if (retro_ui_section_header("experimental", state->experimental_title, false))
        {
            draw_experimental(state, action);
        }
        if (retro_ui_section_header("snow_section", "Snow", false))
        {
            draw_snow(state, action);
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}
