#include "app_views.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>

#include "app.h"
#include "hud_view.h"
#include "input_window.h"
#include "piccolo_text.h"
#include "ui.h"
#include "viewport.h"

// SCREEN GAP's sizes, as a share of a view's height: SMALL, and DS (a real
// DS's hinge: about 90 px between two 192 px screens).
static constexpr float GAP_SMALL = 0.1f;
static constexpr float GAP_DS = 90.0f / 192.0f;
// The PRIMARY peek stays this long after the last move or touch (Andrés: "a
// couple of seconds"), and the layout card this long.
static constexpr uint64_t PEEK_MS = 2000;
static constexpr uint64_t CARD_MS = 3000;

static const ScreenLayoutMode MODES[] = {
    ScreenLayoutMode::automatic, ScreenLayoutMode::side_by_side, ScreenLayoutMode::stacked,
    ScreenLayoutMode::primary_secondary, ScreenLayoutMode::primary,
};
static const Str MODE_NAMES[] = {
    Str::value_screen_layout_auto, Str::value_screen_layout_side_by_side, Str::value_screen_layout_stacked,
    Str::value_screen_layout_primary_secondary, Str::value_screen_layout_primary,
};

static uint32_t mode_index(const App* app)
{
    uint32_t index = settings_get_enum(&app->settings, PICCOLO_SCREEN_LAYOUT);
    return index < sizeof(MODES) / sizeof(MODES[0]) ? index : 0;
}

void app_views_update_status(App* app)
{
    if (app->session.host == nullptr)
    {
        return;
    }
    // A shader preset runs on one picture: with one on, the core keeps its own layout.
    const char* preset = settings_get_text(&app->settings, PICCOLO_VIDEO_SHADER_PRESET);
    app->session.host->views_presented = preset[0] == '\0';
}

// The views of this frame, if the core sent a map piccolo lays out.
static bool views_of_frame(App* app)
{
    AppViews* views = &app->views;
    const CoreSession* session = &app->session;
    views->count = 0;
    if (views->external_count >= 2)
    {
        views->count = views->external_count;
        return true;
    }
    if (session->host == nullptr)
    {
        return false;
    }
    const LibretroVideoViews* map = &session->host->video.views;
    if (!session->host->views_presented || map->count < 2 ||
        !libretro_video_views_fit(map, session->texture.content_width, session->texture.content_height))
    {
        return false;
    }
    // One view per screen: a stereo pair shows its left eye (no 3D output).
    for (uint32_t i = 0; i < map->count && views->count < SCREEN_LAYOUT_MAX_VIEWS; i++)
    {
        const retro_video_view* view = &map->view[i];
        if (view->eye == RETRO_VIDEO_VIEW_EYE_RIGHT)
        {
            continue;
        }
        uint32_t* source = views->source[view->screen];
        source[0] = view->x;
        source[1] = view->y;
        source[2] = view->width;
        source[3] = view->height;
        views->count = views->count > view->screen + 1 ? views->count : view->screen + 1;
    }
    views->frame_width = session->texture.content_width;
    views->frame_height = session->texture.content_height;
    return views->count >= 2;
}

static float aspect_of(const App* app, uint32_t screen)
{
    if (app->views.external_count >= 2)
    {
        return app->views.external[screen].aspect;
    }
    const LibretroVideoViews* map = &app->session.host->video.views;
    for (uint32_t i = 0; i < map->count; i++)
    {
        if (map->view[i].screen == screen && map->view[i].eye != RETRO_VIDEO_VIEW_EYE_RIGHT && map->view[i].aspect_ratio > 0.0f)
        {
            return map->view[i].aspect_ratio;
        }
    }
    const uint32_t* source = app->views.source[screen];
    return source[3] > 0 ? static_cast<float>(source[2]) / static_cast<float>(source[3]) : 0.0f;
}

// A mouse move (or a touch) over the picture in PRIMARY: the other view for a moment.
static void update_peek(App* app, ScreenLayoutMode mode, uint64_t now_ms)
{
    AppViews* views = &app->views;
    float x = 0.0f;
    float y = 0.0f;
    SDL_GetMouseState(&x, &y);
    bool moved = views->mouse_x >= 0.0f && (std::fabs(x - views->mouse_x) > 0.5f || std::fabs(y - views->mouse_y) > 0.5f);
    views->mouse_x = x;
    views->mouse_y = y;
    if (mode != ScreenLayoutMode::primary)
    {
        views->peeking = false;
        return;
    }
    if (moved)
    {
        views->peeking = true;
        views->peek_until_ms = now_ms + PEEK_MS;
    }
    if (views->peeking && now_ms >= views->peek_until_ms)
    {
        views->peeking = false;
    }
}

bool app_views_prepare(App* app, const ViewportInput* input, UiView* view)
{
    AppViews* views = &app->views;
    views->shown = false;
    if (!views_of_frame(app))
    {
        views->was_shown = false;
        views->reflow = {};   // the next map starts with a cut
        return false;
    }
    uint64_t now_ms = SDL_GetTicks();
    uint32_t mode_at = mode_index(app);
    ScreenLayoutMode mode = MODES[mode_at];
    if (views->primary >= views->count)
    {
        views->primary = 0;
    }
    update_peek(app, mode, now_ms);

    ScreenLayoutInput layout = {};
    layout.area.width = static_cast<float>(input->window_width);
    layout.area.height = static_cast<float>(input->window_height);
    layout.view_count = views->count;
    for (uint32_t i = 0; i < views->count; i++)
    {
        layout.aspect[i] = aspect_of(app, i);
        layout.excluded[i] = views->external_count >= 2 && views->external[i].excluded;
    }
    layout.mode = mode;
    layout.primary = views->peeking ? (views->primary + 1) % views->count : views->primary;
    ScreenLayoutResult result = {};
    screen_layout_compute(&layout, &result);
    // SCREEN GAP is a share of a view's height: found from the layout without
    // one, then once more with it (close enough: the gap is small next to a view).
    uint32_t gap = settings_get_enum(&app->settings, PICCOLO_SCREEN_GAP);
    float share = gap == 1 ? GAP_SMALL : (gap == 2 ? GAP_DS : 0.0f);
    if (share > 0.0f && mode != ScreenLayoutMode::primary)
    {
        for (uint32_t pass = 0; pass < 2; pass++)
        {
            layout.gap = std::floor(result.rect[result.primary].height * share);
            screen_layout_compute(&layout, &result);
        }
    }
    // PRIMARY's view changing (QUICK SWITCH, the peek) cross fades in place; anything else slides.
    ScreenReflowStyle style = ScreenReflowStyle::slide;
    if (mode == ScreenLayoutMode::primary && views->was_shown && result.primary != views->last_primary)
    {
        style = ScreenReflowStyle::fade;
    }
    views->reflow.duration_ms = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS) ? SCREEN_REFLOW_MS : 0;
    screen_reflow_set_target(&views->reflow, &result, style, now_ms);
    screen_reflow_frame(&views->reflow, now_ms, &views->places);

    // The card after a change of layout (and when the views first show).
    if (!views->was_shown || mode_at != views->last_mode || (!views->peeking && views->primary != views->last_primary))
    {
        views->card_since_ms = now_ms;
        views->card_until_ms = now_ms + CARD_MS;
    }
    views->was_shown = true;
    views->last_mode = mode_at;
    views->last_primary = result.primary;

    // One image per view, from the core's frame as it was uploaded (plain: FILTER's nearest or linear).
    const VideoTexture* texture = &app->session.texture;
    float capacity_width = static_cast<float>(texture->capacity_width);
    float capacity_height = static_cast<float>(texture->capacity_height);
    view->view_count = 0;
    bool external = views->external_count >= 2;
    for (uint32_t i = 0; i < views->count && (external || (capacity_width > 0.0f && capacity_height > 0.0f)); i++)
    {
        if (views->places.alpha[i] <= 0.0f)
        {
            continue;
        }
        ShownImage* image = &view->view_images[view->view_count];
        *image = {};
        image->texture = texture->ui_texture;
        image->x = views->places.rect[i].x;
        image->y = views->places.rect[i].y;
        image->width = views->places.rect[i].width;
        image->height = views->places.rect[i].height;
        image->u_min = static_cast<float>(views->source[i][0]) / capacity_width;
        image->v_min = static_cast<float>(views->source[i][1]) / capacity_height;
        image->u_max = static_cast<float>(views->source[i][0] + views->source[i][2]) / capacity_width;
        image->v_max = static_cast<float>(views->source[i][1] + views->source[i][3]) / capacity_height;
        if (external)
        {
            const AppViewSource* source = &views->external[i];
            image->texture = source->ui_texture;
            image->u_min = source->u_min;
            image->v_min = source->v_min;
            image->u_max = source->u_max;
            image->v_max = source->v_max;
        }
        image->filter = input->filter == ViewportFilter::nearest ? ShownImageFilter::nearest : ShownImageFilter::linear;
        image->alpha = views->places.alpha[i];
        view->view_count++;
    }
    view->game_shown = view->view_count > 0;
    views->shown = view->game_shown;
    return views->shown;
}

void app_views_set_sources(App* app, const AppViewSource* sources, uint32_t count)
{
    AppViews* views = &app->views;
    views->external_count = count < SCREEN_LAYOUT_MAX_VIEWS ? count : SCREEN_LAYOUT_MAX_VIEWS;
    for (uint32_t i = 0; i < views->external_count; i++)
    {
        views->external[i] = sources[i];
    }
}

int32_t app_views_hit(const App* app, float x, float y, float* view_x, float* view_y)
{
    const AppViews* views = &app->views;
    int32_t hit = screen_layout_hit(views->places.rect, views->places.alpha, views->count, x, y);
    if (hit >= 0)
    {
        const ScreenRect* rect = &views->places.rect[hit];
        *view_x = (x - rect->x) / rect->width;
        *view_y = (y - rect->y) / rect->height;
    }
    return hit;
}

bool app_views_cursor(const App* app, float x, float y, float* frame_x, float* frame_y)
{
    const AppViews* views = &app->views;
    if (views->external_count >= 2)
    {
        return false;   // the consoles' input is the link cable's (app_views_hit)
    }
    int32_t hit = screen_layout_hit(views->places.rect, views->places.alpha, views->count, x, y);
    if (hit < 0 || views->frame_width == 0 || views->frame_height == 0)
    {
        return false;
    }
    const ScreenRect* rect = &views->places.rect[hit];
    const uint32_t* source = views->source[hit];
    float u = (x - rect->x) / rect->width;
    float v = (y - rect->y) / rect->height;
    *frame_x = (static_cast<float>(source[0]) + u * static_cast<float>(source[2])) / static_cast<float>(views->frame_width);
    *frame_y = (static_cast<float>(source[1]) + v * static_cast<float>(source[3])) / static_cast<float>(views->frame_height);
    return true;
}

void app_views_set_primary(App* app, uint32_t primary)
{
    app->views.primary = primary < SCREEN_LAYOUT_MAX_VIEWS ? primary : 0;
    app->views.peeking = false;
}

void app_views_quick_switch(App* app, int32_t direction)
{
    AppViews* views = &app->views;
    if (!views->shown || views->count < 2)
    {
        return;
    }
    uint32_t count = views->count;
    views->primary = direction < 0 ? (views->primary + count - 1) % count : (views->primary + 1) % count;
    views->peeking = false;
}

// The keyboard's key for a hotkey ("F7"), or nothing.
static void key_name(const App* app, InputAction action, char* out, size_t out_size)
{
    out[0] = '\0';
    for (uint32_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->kind == InputDeviceKind::keyboard)
        {
            char name[64] = {};
            if (input_window_action_label(&app->input, &app->input_state.input_sdl, &app->files.layouts, c, action, name, sizeof(name)))
            {
                std::snprintf(out, out_size, "%s", name);
            }
            return;
        }
    }
}

void app_views_add_hud(App* app, HudStack* stack, uint64_t now_ms)
{
    AppViews* views = &app->views;
    if (!views->shown || now_ms >= views->card_until_ms)
    {
        return;
    }
    HudCard card = {};
    key_name(app, InputAction::hotkey_screen_manager, card.chip, sizeof(card.chip));
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(&app->strings, Str::screen_manager_title));
    const char* mode = piccolo_text(&app->strings, MODE_NAMES[mode_index(app)]);
    ScreenLayoutMode layout = MODES[mode_index(app)];
    if (layout == ScreenLayoutMode::primary || layout == ScreenLayoutMode::primary_secondary)
    {
        // Which view is the primary: a DS's TOP or BOTTOM, else its number.
        char which[16] = {};
        if (views->count == 2)
        {
            std::snprintf(which, sizeof(which), "%s",
                          piccolo_text(&app->strings, views->last_primary == 0 ? Str::view_top : Str::view_bottom));
        }
        else
        {
            std::snprintf(which, sizeof(which), "%u", views->last_primary + 1);
        }
        std::snprintf(card.before, sizeof(card.before), "%s: %s · %s", piccolo_text(&app->strings, Str::setting_screen_layout), mode,
                      which);
    }
    else
    {
        std::snprintf(card.before, sizeof(card.before), "%s: %s", piccolo_text(&app->strings, Str::setting_screen_layout), mode);
    }
    uint64_t left = views->card_until_ms - now_ms;
    card.alpha = left < 500 ? static_cast<float>(left) / 500.0f : 1.0f;
    card.since_ms = views->card_since_ms;
    hud_view_add_card(stack, &card);
}

void app_views_screen_manager(App* app)
{
    AppViews* views = &app->views;
    if (!views->shown)
    {
        return;
    }
    uint64_t now_ms = SDL_GetTicks();
    views->card_since_ms = views->card_until_ms > now_ms ? views->card_since_ms : now_ms;
    views->card_until_ms = now_ms + CARD_MS;
}
