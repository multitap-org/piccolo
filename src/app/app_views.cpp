// A game's views on screen: their layout and SCREEN MANAGER (app_views.h).

#include "app_views.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_game.h"
#include "app_button_guide.h"
#include "app_input.h"
#include "app_net_remote.h"
#include "app_vhs.h"
#include "hud_view.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "ui.h"
#include "video_output.h"
#include "video_texture.h"
#include "viewport.h"

// The PRIMARY peek stays this long after the last move or touch (Andrés: "a
// couple of seconds"), and the layout card this long.
static constexpr uint64_t PEEK_MS = 2000;
static constexpr uint64_t CARD_MS = 3000;
static constexpr uint64_t LABELS_MS = 2000;   // TOP / BOTTOM and TOUCH (Andrés: "it fades after 2 seconds or so")
static constexpr uint64_t FADE_MS = 500;

void app_views_update_status(App* app)
{
    // QUICK SWITCH's primary is this game's only: the next game starts on view 0.
    if (app->views.game_starts != app->files.game_starts)
    {
        app->views.game_starts = app->files.game_starts;
        app->views.primary = 0;
        app->views.peeking = false;
    }
    if (app->session.host == nullptr)
    {
        return;
    }
    // Piccolo lays the views out, a shader preset or not: each view goes
    // through the stages on its own (shaded_view).
    app->session.host->views_presented = true;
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

// A view with a picture now (a link console starting, or stopped between
// others, has none; one on white noise shows none).
static bool has_picture(const App* app, uint32_t view)
{
    const AppViews* views = &app->views;
    if (view >= views->count)
    {
        return false;
    }
    if (views->external_count >= 2 && (views->external[view].excluded || views->external[view].noise_ms != 0))
    {
        return false;
    }
    return aspect_of(app, view) > 0.0f;
}

// The next view with a picture from `from`, one way (+1 / -1); `from` itself if none.
static uint32_t next_with_picture(const App* app, uint32_t from, int32_t direction)
{
    uint32_t count = app->views.count;
    for (uint32_t step = 1; count > 0 && step < count; step++)
    {
        uint32_t view = direction < 0 ? (from + count * step - step) % count : (from + step) % count;
        if (has_picture(app, view))
        {
            return view;
        }
    }
    return from;
}

// The primary as drawn: the chosen one, or the first with a picture when it has none.
static uint32_t chosen_primary(const App* app)
{
    uint32_t primary = app->views.primary;
    return has_picture(app, primary) ? primary : next_with_picture(app, primary, 1);
}

// A mouse move (or a touch) over the picture in PRIMARY: the next view for a moment.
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

static bool has_size(const ScreenRect* rect)
{
    return rect->width >= 1.0f && rect->height >= 1.0f;
}

// The texture view `index` comes from: the game's (a DS's screens), or a link console's own.
static VideoTexture* view_texture(App* app, uint32_t index)
{
    AppViews* views = &app->views;
    return views->external_count >= 2 ? views->external[index].texture : &app->session.texture;
}

// View `index`'s viewport for its chain or its plain picture. Made at the
// size the view settles at (the reflow's target; one going away, the size it
// leaves from) and drawn over the rectangle it has now: while views slide,
// it is scaled for a moment instead of remaking the images every frame.
static void view_viewport(const App* app, const VideoTexture* texture, uint32_t index, ViewportFilter filter,
                          ViewportResult* viewport)
{
    const AppViews* views = &app->views;
    const ScreenRect* now = &views->places.rect[index];
    const ScreenRect* settled = now;
    if (index < views->reflow.view_count)
    {
        const ScreenReflowView* moving = &views->reflow.view[index];
        settled = has_size(&moving->to) ? &moving->to : (has_size(&moving->from) ? &moving->from : now);
    }
    *viewport = {};
    viewport->x = static_cast<int32_t>(std::lround(now->x));
    viewport->y = static_cast<int32_t>(std::lround(now->y));
    viewport->width = static_cast<uint32_t>(std::lround(settled->width));
    viewport->height = static_cast<uint32_t>(std::lround(settled->height));
    if (views->external_count >= 2)
    {
        viewport->source_width = texture->content_width;   // a console's whole frame
        viewport->source_height = texture->content_height;
    }
    else
    {
        viewport->source_x = views->source[index][0];
        viewport->source_y = views->source[index][1];
        viewport->source_width = views->source[index][2];
        viewport->source_height = views->source[index][3];
    }
    viewport->filter = filter;
    // Sharp bilinear's prescale: the whole part of the scale, as viewport_compute gives it.
    if (viewport->source_width > 0 && viewport->width >= viewport->source_width)
    {
        viewport->prescale_x = viewport->width / viewport->source_width;
    }
    if (viewport->source_height > 0 && viewport->height >= viewport->source_height)
    {
        viewport->prescale_y = viewport->height / viewport->source_height;
    }
}

// The image made at the settled size, over the rectangle the view has now:
// 1:1 (nearest) once settled, scaled smoothly while it moves. A plain one
// keeps its filter (sharp bilinear's copy is drawn linear).
static void view_image_at(const ScreenRect* now, const ViewportResult* viewport, bool keep_filter, ShownImage* image)
{
    bool scaled = std::fabs(now->width - static_cast<float>(viewport->width)) > 0.5f ||
                  std::fabs(now->height - static_cast<float>(viewport->height)) > 0.5f;
    image->x = now->x;
    image->y = now->y;
    image->width = now->width;
    image->height = now->height;
    if (scaled)
    {
        image->filter = ShownImageFilter::linear;
    }
    else if (!keep_filter)
    {
        image->filter = ShownImageFilter::nearest;
    }
}

// The VHS look for the prepare that follows (each prepare takes it once): a
// link console's own, else the game's REWIND or FAST FORWARD, on every view.
static void set_view_vhs(App* app, uint32_t index)
{
    const VhsParams* params = &app->vhs.params;
    if (!app->remote.headless_noise && app->views.external_count >= 2 && index < app->views.external_count &&
        !vhs_params_at_rest(&app->views.external[index].vhs))
    {
        params = &app->views.external[index].vhs;
    }
    video_output_set_view_vhs(&app->picture.video, index, params);
}

// View `index` through its own shader chain (video_output_prepare_view), as
// the single picture goes through the stages. False: drawn plain.
static bool shaded_view(App* app, const ViewportInput* input, uint32_t index, ShownImage* image)
{
    VideoTexture* texture = view_texture(app, index);
    if (texture == nullptr || !texture->has_content)
    {
        return false;
    }
    ViewportResult viewport = {};
    view_viewport(app, texture, index, input->filter, &viewport);
    app->views.chained[index] = true;
    set_view_vhs(app, index);
    if (!video_output_prepare_view(&app->picture.video, &app->shaders.library, &app->shell, index, texture, &viewport) ||
        !video_output_view_image(&app->picture.video, index, image))
    {
        return false;
    }
    view_image_at(&app->views.places.rect[index], &viewport, false, image);
    return true;
}

// View `index` without the stages, through its own plain picture with
// `filter` (video_output_prepare_view_plain: sharp bilinear's prescaled
// copy, as the single picture's). False: drawn straight from the frame.
static bool plain_view(App* app, uint32_t index, ViewportFilter filter, ShownImage* image)
{
    VideoTexture* texture = view_texture(app, index);
    if (texture == nullptr || !texture->has_content)
    {
        return false;
    }
    ViewportResult viewport = {};
    view_viewport(app, texture, index, filter, &viewport);
    set_view_vhs(app, index);
    if (!video_output_prepare_view_plain(&app->picture.video, &app->shell, index, texture, &viewport) ||
        !video_output_view_image(&app->picture.video, index, image))
    {
        return false;
    }
    view_image_at(&app->views.places.rect[index], &viewport, true, image);
    return true;
}

// A console on white noise is still there, very faint in the end (Andrés, 2026-12-25).
constexpr uint32_t NOISE_COVER_MOST = 0xDC;

// The black over view `index`'s white noise this frame. Where the noise
// couldn't be drawn, all black: the picture is only for who plays it.
static uint32_t noise_cover(const App* app, uint32_t index, bool passed, uint64_t now_ms)
{
    const AppViews* views = &app->views;
    if (views->external_count < 2 || views->external[index].noise_ms == 0)
    {
        return 0;
    }
    uint32_t alpha = passed ? app_vhs_noise_cover(views->external[index].noise_ms, now_ms, NOISE_COVER_MOST) : 0xFF;
    return retro_ui_color_with_alpha(alpha << 24, views->places.alpha[index]);
}

// The views' chains go: all of them (`from` 0, the views went) or those past the last view.
static void free_view_chains(App* app, uint32_t from)
{
    video_output_free_views(&app->picture.video, &app->shaders.library, &app->shell, from);
    for (uint32_t i = from; i < SCREEN_LAYOUT_MAX_VIEWS; i++)
    {
        app->views.chained[i] = false;
    }
}

// VIDEO SCALING's integer modes on the views (screen_layout.h); the others fill.
static ScreenLayoutScaling layout_scaling(ViewportScaling scaling)
{
    switch (scaling)
    {
    case ViewportScaling::integer_under:
        return ScreenLayoutScaling::integer_under;
    case ViewportScaling::integer_over:
        return ScreenLayoutScaling::integer_over;
    case ViewportScaling::full:
    case ViewportScaling::automatic:
        break;
    }
    return ScreenLayoutScaling::fill;
}

// The views moved up as one, to the area's top (they're laid out centred in
// it): upright with the touch gamepad under them, as the single picture.
static void keep_top(ScreenLayoutResult* result)
{
    float top = -1.0f;
    for (uint32_t i = 0; i < result->view_count; i++)
    {
        if (result->shown[i] && (top < 0.0f || result->rect[i].y < top))
        {
            top = result->rect[i].y;
        }
    }
    if (top <= 0.0f)
    {
        return;   // at the top already, or past it (integer scaling's OVER)
    }
    for (uint32_t i = 0; i < result->view_count; i++)
    {
        result->rect[i].y -= top;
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
        free_view_chains(app, 0);
        return false;
    }
    uint64_t now_ms = SDL_GetTicks();
    ScreenLayoutMode mode = piccolo_settings_screen_layout(&app->settings);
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
        // The lines integer scaling multiplies: a DS screen's, a console's whole frame.
        const VideoTexture* lines = views->external_count >= 2 ? views->external[i].texture : nullptr;
        layout.base_height[i] = static_cast<float>(lines != nullptr ? lines->content_height : views->source[i][3]);
    }
    layout.mode = mode;
    layout.scaling = layout_scaling(input->scaling);
    uint32_t primary = chosen_primary(app);
    layout.primary = views->peeking ? next_with_picture(app, primary, 1) : primary;
    views->visible = screen_layout_shown_count(&layout);
    ScreenLayoutResult result = {};
    screen_layout_compute_gap_share(&layout, piccolo_settings_screen_gap_share(&app->settings), &result);
    if (input->anchor == ViewportAnchor::top)
    {
        keep_top(&result);
    }
    // PRIMARY's view changing (QUICK SWITCH, the peek) cross fades in place; anything else slides.
    ScreenReflowStyle style = ScreenReflowStyle::slide;
    if (mode == ScreenLayoutMode::primary && views->was_shown && result.primary != views->drawn_primary)
    {
        style = ScreenReflowStyle::fade;
    }
    views->reflow.duration_ms = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS) ? SCREEN_REFLOW_MS : 0;
    screen_reflow_set_target(&views->reflow, &result, style, now_ms);
    // The window changed size (a resize, FULLSCREEN): the views go straight there.
    if (views->area_width != input->window_width || views->area_height != input->window_height)
    {
        screen_reflow_cut(&views->reflow);
        views->area_width = input->window_width;
        views->area_height = input->window_height;
    }
    screen_reflow_frame(&views->reflow, now_ms, &views->places);

    // The card after a change of layout or of primary (and when the views
    // first show); the peek is a glance, not a change.
    if (!views->was_shown || mode != views->last_mode || primary != views->last_primary)
    {
        views->card_since_ms = now_ms;
        views->card_until_ms = now_ms + CARD_MS;
        views->labels_until_ms = now_ms + LABELS_MS;
    }
    views->was_shown = true;
    views->last_mode = mode;
    views->last_primary = primary;
    views->drawn_primary = result.primary;

    // One image per view. The primary and the views of its size (the grids)
    // through their own shader chains (shaded_view); the smaller ones
    // (PRIMARY / SECONDARY's) skip the chain, drawn plain with SHARP
    // BILINEAR whatever FILTER says (Andrés, 2026-12-16), and their chains
    // are freed. Where a chain can't run, plain with FILTER; where that
    // can't either, straight from the frame (nearest or linear).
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
        bool full = screen_reflow_primary_size(&views->reflow, views->drawn_primary, i);
        if (!full && views->chained[i])
        {
            video_output_free_view_chain(&app->picture.video, &app->shaders.library, &app->shell, i);
            views->chained[i] = false;
        }
        ShownImage drawn = {};
        bool passed = false;
        if ((full && shaded_view(app, input, i, &drawn)) ||
            plain_view(app, i, full ? input->filter : ViewportFilter::sharp_bilinear, &drawn))
        {
            drawn.alpha = image->alpha;
            *image = drawn;
            passed = true;
        }
        view->view_cover[view->view_count] = noise_cover(app, i, passed, now_ms);
        // A console without a picture (stopped between two that run, still
        // starting) fades out of its place with nothing to draw: texture 0
        // would reach the renderer as no descriptor set at all (Andrés,
        // 2026-12-16: STOP on GBA 3 with GBA 4 running crashed in the driver).
        if (image->texture == 0)
        {
            continue;
        }
        view->view_count++;
    }
    free_view_chains(app, views->count);   // views that went
    view->game_shown = view->view_count > 0;
    views->shown = view->game_shown;

    // The labels: a DS's TOP and BOTTOM (TOUCH over the bottom one); other views by number.
    ScreenLabelsView* labels = &view->view_labels;
    *labels = {};
    if (views->shown && now_ms < views->labels_until_ms && !external)
    {
        uint64_t left = views->labels_until_ms - now_ms;
        float alpha = left < FADE_MS ? static_cast<float>(left) / static_cast<float>(FADE_MS) : 1.0f;
        labels->count = views->count;
        for (uint32_t i = 0; i < views->count; i++)
        {
            labels->rect[i] = views->places.rect[i];
            labels->view_alpha[i] = views->places.alpha[i];
            if (views->count == 2)
            {
                std::snprintf(labels->name[i], sizeof(labels->name[i]), "%s",
                              piccolo_text(&app->strings, i == 0 ? Str::view_top : Str::view_bottom));
            }
            else
            {
                std::snprintf(labels->name[i], sizeof(labels->name[i]), "%u", i + 1);
            }
        }
        labels->alpha = alpha;
        if (views->count == 2)
        {
            labels->touch = 1;
            std::snprintf(labels->touch_text, sizeof(labels->touch_text), "%s", piccolo_text(&app->strings, Str::view_touch));
            labels->touch_alpha = alpha;
        }
    }
    // A link console's P2 CONNECTED or P2 DISCONNECTED: its words (drawn even where
    // the pass can't run: then they alone tell it).
    for (uint32_t i = 0; views->shown && external && i < views->count; i++)
    {
        const VhsOsd* words = &views->external[i].words;
        if (words->alpha <= 0.0f || view->vhs_words_count >= SCREEN_LAYOUT_MAX_VIEWS)
        {
            continue;
        }
        VhsOsd* osd = &view->vhs_words[view->vhs_words_count];
        *osd = *words;
        osd->x = views->places.rect[i].x;
        osd->y = views->places.rect[i].y;
        osd->width = views->places.rect[i].width;
        osd->height = views->places.rect[i].height;
        osd->alpha *= views->places.alpha[i];
        view->vhs_words_count++;
    }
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
    int32_t hit = screen_layout_hit(views->places.rect, views->places.alpha, views->count, x, y);
    if (hit < 0)
    {
        return false;
    }
    const ScreenRect* rect = &views->places.rect[hit];
    float u = (x - rect->x) / rect->width;
    float v = (y - rect->y) / rect->height;
    if (views->external_count >= 2)
    {
        // Console 1 is the game's whole frame; the others' input is the link cable's (app_views_hit).
        *frame_x = u;
        *frame_y = v;
        return hit == 0;
    }
    if (views->frame_width == 0 || views->frame_height == 0)
    {
        return false;
    }
    const uint32_t* source = views->source[hit];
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
    if (!app_views_relevant(app))
    {
        return;
    }
    views->primary = next_with_picture(app, chosen_primary(app), direction < 0 ? -1 : 1);
    views->peeking = false;
}

void app_views_add_hud(App* app, HudStack* stack, uint64_t now_ms)
{
    AppViews* views = &app->views;
    if (!views->shown || now_ms >= views->card_until_ms)
    {
        return;
    }
    HudCard card = {};
    app_input_keyboard_key_name(app, InputAction::hotkey_screen_manager, card.chip, sizeof(card.chip));
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(&app->strings, Str::screen_manager_title));
    ScreenLayoutMode layout = piccolo_settings_screen_layout(&app->settings);
    const char* mode = piccolo_text(&app->strings, piccolo_settings_screen_layout_label(layout));
    const char* label = piccolo_text(&app->strings, Str::setting_screen_layout);
    char line[160] = {};
    char shorter[160] = {};
    if (layout == ScreenLayoutMode::primary || layout == ScreenLayoutMode::primary_secondary)
    {
        // Which view is the primary: a link console's short name (GB 2), a DS's TOP or BOTTOM, else its number.
        char which[32] = {};
        if (views->external_count >= 2)
        {
            app_link_ui_console_name(app, views->last_primary + 1, false, which, sizeof(which));
        }
        else if (views->count == 2)
        {
            std::snprintf(which, sizeof(which), "%s",
                          piccolo_text(&app->strings, views->last_primary == 0 ? Str::view_top : Str::view_bottom));
        }
        else
        {
            std::snprintf(which, sizeof(which), "%u", views->last_primary + 1);
        }
        std::snprintf(line, sizeof(line), "%s: %s · %s", label, mode, which);
        std::snprintf(shorter, sizeof(shorter), "%s · %s", mode, which);
    }
    else
    {
        std::snprintf(line, sizeof(line), "%s: %s", label, mode);
        std::snprintf(shorter, sizeof(shorter), "%s", mode);
    }
    // SCREEN LAYOUT: and the layout; without the label when that doesn't fit the card's line (a long translation).
    const char* shown = std::strlen(line) < sizeof(card.before) ? line : shorter;
    size_t length = std::strlen(shown);
    length = length < sizeof(card.before) - 1 ? length : sizeof(card.before) - 1;
    std::memcpy(card.before, shown, length);
    card.before[length] = '\0';
    uint64_t left = views->card_until_ms - now_ms;
    card.alpha = left < 500 ? static_cast<float>(left) / 500.0f : 1.0f;
    card.since_ms = views->card_since_ms;
    hud_view_add_card(stack, &card);
}

void app_views_screen_manager(App* app)
{
    app_toggle_widget(app, UiLayer::screen_manager);
}

bool app_views_relevant(const App* app)
{
    // A DS's screens, or the link cable's consoles, laid out: two or more with a picture.
    return app->views.shown && app->views.visible >= 2;
}

ScreenRect app_views_picture(const App* app, const UiView* view)
{
    const AppViews* views = &app->views;
    if (!views->shown)
    {
        return ScreenRect{view->game_image.x, view->game_image.y, view->game_image.width, view->game_image.height};
    }
    ScreenRect all = {};
    for (uint32_t i = 0; i < views->count; i++)
    {
        const ScreenRect* rect = &views->places.rect[i];
        if (rect->width <= 0.0f || rect->height <= 0.0f || views->places.alpha[i] <= 0.0f)
        {
            continue;   // left out, or gone
        }
        if (all.width <= 0.0f)
        {
            all = *rect;
            continue;
        }
        float right = std::fmax(all.x + all.width, rect->x + rect->width);
        float bottom = std::fmax(all.y + all.height, rect->y + rect->height);
        all.x = std::fmin(all.x, rect->x);
        all.y = std::fmin(all.y, rect->y);
        all.width = right - all.x;
        all.height = bottom - all.y;
    }
    return all;
}

bool app_views_manager_open(App* app)
{
    AppViews* views = &app->views;
    if (!app_views_relevant(app))
    {
        set_status(app, piccolo_text(&app->strings, Str::screen_manager_one_screen));
        return false;
    }
    if (!views->manager_open)
    {
        views->manager_open = true;
        views->manager_opening = true;
        views->manager_changed = false;
    }
    return true;
}

void app_views_manager_closed(App* app)
{
    AppViews* views = &app->views;
    views->manager_open = false;
    if (views->manager_changed)
    {
        save_settings(app);
        views->manager_changed = false;
    }
}

// SCREEN LAYOUT written at its layer, however SCREEN MANAGER was opened
// (Andrés, 2026-12-23): the game's or folder's when it comes from there, else the core's.
static void app_views_set_layout(App* app, ScreenLayoutMode mode)
{
    if (piccolo_settings_screen_layout(&app->settings) == mode)
    {
        return;
    }
    SettingLayer source = SettingLayer::defaults;
    settings_get(&app->settings, PICCOLO_SCREEN_LAYOUT, &source);
    SettingLayer layer = source == SettingLayer::game || source == SettingLayer::folder ? source : SettingLayer::core;
    settings_set(&app->settings, layer, PICCOLO_SCREEN_LAYOUT, piccolo_settings_screen_layout_value(mode));
    app->views.manager_changed = true;
}

void app_views_view(App* app, UiView* view)
{
    AppViews* views = &app->views;
    if (views->manager_open && !app_views_relevant(app))
    {
        app_close(app, UiLayer::screen_manager);   // the views went (the game ended, a console stopped)
    }
    // Under anything else (the menu over it): out of sight, as the other widgets.
    view->screen_manager_shown = views->manager_open && ui_top(&app->ui) == UiLayer::screen_manager;
    view->screen_manager_opening = views->manager_opening;
    views->manager_opening = false;
    if (!view->screen_manager_shown)
    {
        return;
    }
    ScreenManagerWindowState* state = &view->screen_manager;
    *state = {};
    state->strings = &app->strings;
    state->mode = piccolo_settings_screen_layout(&app->settings);
    state->view_count = views->count;
    bool external = views->external_count >= 2;
    for (uint32_t i = 0; i < views->count; i++)
    {
        state->aspect[i] = aspect_of(app, i);
        state->excluded[i] = external && views->external[i].excluded;
    }
    state->primary = chosen_primary(app);
    state->gap_share = piccolo_settings_screen_gap_share(&app->settings);
    if (views->area_width > 0 && views->area_height > 0)
    {
        state->screen_aspect = static_cast<float>(views->area_width) / static_cast<float>(views->area_height);
    }
    state->ds = !external;
    // PAGE LEFT / RIGHT, as the controller in use names them (LB / RB, PG UP / PG DN): the cards' help.
    char back[24] = {};
    char next[24] = {};
    app_input_driver_key_name(app, InputAction::ui_page_left, back, sizeof(back));
    app_input_driver_key_name(app, InputAction::ui_page_right, next, sizeof(next));
    if (back[0] != '\0' && next[0] != '\0')
    {
        std::snprintf(state->switch_keys, sizeof(state->switch_keys), "%s / %s", back, next);
    }
    state->now_ms = SDL_GetTicks();
}

void app_views_apply(App* app, const UiActions* actions)
{
    if (!app->views.manager_open)
    {
        return;
    }
    const ScreenManagerWindowAction* action = &actions->screen_manager;
    if (action->focused)
    {
        app_views_set_layout(app, action->mode);
    }
    if (action->close)
    {
        app_close(app, UiLayer::screen_manager);
    }
}
