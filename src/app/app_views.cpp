// A game's views on screen: their layout and SCREEN MANAGER (app_views.h).

#include "app_views.h"

#include <SDL3/SDL.h>

#include <algorithm>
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

void app_views_screens(const LibretroVideoViews* map, uint32_t frame_width, uint32_t frame_height, AppScreens* screens)
{
    *screens = {};
    if (map->count < 2 || !libretro_video_views_fit(map, frame_width, frame_height))
    {
        return;
    }
    // One view per screen: a stereo pair shows its left eye (no 3D output).
    for (uint32_t i = 0; i < map->count; i++)
    {
        const retro_video_view* view = &map->view[i];
        if (view->eye == RETRO_VIDEO_VIEW_EYE_RIGHT || view->screen >= SCREEN_LAYOUT_MAX_VIEWS)
        {
            continue;
        }
        uint32_t* place = screens->place[view->screen];
        place[0] = view->x;
        place[1] = view->y;
        place[2] = view->width;
        place[3] = view->height;
        float shape = view->height > 0 ? static_cast<float>(view->width) / static_cast<float>(view->height) : 0.0f;
        screens->aspect[view->screen] = view->aspect_ratio > 0.0f ? view->aspect_ratio : shape;
        screens->count = screens->count > view->screen + 1 ? screens->count : view->screen + 1;
    }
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
    if (!session->host->views_presented)
    {
        return false;
    }
    app_views_screens(map, session->texture.content_width, session->texture.content_height, &views->game);
    views->count = views->game.count;
    views->frame_width = session->texture.content_width;
    views->frame_height = session->texture.content_height;
    return views->count >= 2;
}

static float aspect_of(const App* app, uint32_t view)
{
    return app->views.external_count >= 2 ? app->views.external[view].aspect : app->views.game.aspect[view];
}

// SCREENS leaves this view of a linked console out (its TOP or its BOTTOM).
static bool screen_left_out(const App* app, uint32_t view)
{
    const AppViews* views = &app->views;
    if (views->external_count < 2 || views->screens < 2)
    {
        return false;
    }
    uint32_t screen = view % views->screens;
    switch (piccolo_settings_screens_shown(&app->settings))
    {
        case ScreensShown::both:   return false;
        case ScreensShown::top:    return screen != 0;
        case ScreensShown::bottom: return screen != views->screens - 1;
    }
    return false;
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
    if (screen_left_out(app, view) ||
        (views->external_count >= 2 && (views->external[view].excluded || views->external[view].noise_ms != 0)))
    {
        return false;
    }
    return aspect_of(app, view) > 0.0f;
}

// Console `index` (0-based)'s first view with a picture, or the views' count.
static uint32_t first_of_console(const App* app, uint32_t index)
{
    const AppViews* views = &app->views;
    for (uint32_t view = index * views->screens; view < (index + 1) * views->screens; view++)
    {
        if (has_picture(app, view))
        {
            return view;
        }
    }
    return views->count;
}

// The next view with a picture from `from`, one way (+1 / -1); `from` itself if
// none. With linked consoles of several screens, the next console's (Andrés,
// 2026-12-27: QUICK SWITCH changes the whole console), while another one shows.
static uint32_t next_with_picture(const App* app, uint32_t from, int32_t direction)
{
    uint32_t count = app->views.count;
    if (app->views.external_count >= 2 && app->views.screens >= 2)
    {
        uint32_t consoles = count / app->views.screens;
        uint32_t at = from / app->views.screens;
        for (uint32_t step = 1; step < consoles; step++)
        {
            uint32_t view = first_of_console(app, direction < 0 ? (at + consoles - step) % consoles : (at + step) % consoles);
            if (view < count)
            {
                return view;
            }
        }
    }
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
    if (has_picture(app, primary))
    {
        return primary;
    }
    uint32_t same = first_of_console(app, primary / app->views.screens);   // SCREENS left that one out
    return same < app->views.count ? same : next_with_picture(app, primary, 1);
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

// View `index` in the picture it comes from: x, y, width, height.
static const uint32_t* view_place(const AppViews* views, uint32_t index)
{
    return views->external_count >= 2 ? views->external[index].place : views->game.place[index];
}

// View `index`'s viewport for its chain or its plain picture. Made at the
// size the view settles at (the reflow's target; one going away, the size it
// leaves from) and drawn over the rectangle it has now: while views slide,
// it is scaled for a moment instead of remaking the images every frame.
static void view_viewport(const App* app, uint32_t index, ViewportFilter filter, ViewportResult* viewport)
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
    const uint32_t* place = view_place(views, index);
    viewport->source_x = place[0];
    viewport->source_y = place[1];
    viewport->source_width = place[2];
    viewport->source_height = place[3];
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
    view_viewport(app, index, input->filter, &viewport);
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
    view_viewport(app, index, filter, &viewport);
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

// `all` grown to hold a view's place too, unless the view is left out or gone.
static void join_place(ScreenRect* all, const ScreenRect* rect, float alpha)
{
    if (rect->width <= 0.0f || rect->height <= 0.0f || alpha <= 0.0f)
    {
        return;
    }
    if (all->width <= 0.0f)
    {
        *all = *rect;
        return;
    }
    float right = std::fmax(all->x + all->width, rect->x + rect->width);
    float bottom = std::fmax(all->y + all->height, rect->y + rect->height);
    all->x = std::fmin(all->x, rect->x);
    all->y = std::fmin(all->y, rect->y);
    all->width = right - all->x;
    all->height = bottom - all->y;
}

// Screen `screen` of `count`: TOP or BOTTOM of two, else its number.
static void screen_name(const App* app, uint32_t screen, uint32_t count, char* out, size_t out_size)
{
    if (count == 2)
    {
        std::snprintf(out, out_size, "%s", piccolo_text(&app->strings, screen == 0 ? Str::view_top : Str::view_bottom));
        return;
    }
    std::snprintf(out, out_size, "%u", screen + 1);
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
    layout.group_size = views->external_count >= 2 ? views->screens : 1;
    views->visible = 0;
    for (uint32_t i = 0; i < views->count; i++)
    {
        layout.aspect[i] = aspect_of(app, i);
        bool gone = views->external_count >= 2 && views->external[i].excluded;
        layout.excluded[i] = gone || screen_left_out(app, i);
        views->visible += !gone && layout.aspect[i] > 0.0f ? 1u : 0u;   // SCREENS aside: SCREEN MANAGER can bring them back
        layout.base_height[i] = static_cast<float>(view_place(views, i)[3]);   // the lines integer scaling multiplies
    }
    layout.mode = mode;
    layout.scaling = layout_scaling(input->scaling);
    uint32_t primary = chosen_primary(app);
    layout.primary = views->peeking ? next_with_picture(app, primary, 1) : primary;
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
    view->view_count = 0;
    bool external = views->external_count >= 2;
    for (uint32_t i = 0; i < views->count; i++)
    {
        if (views->places.alpha[i] <= 0.0f)
        {
            continue;
        }
        const VideoTexture* texture = view_texture(app, i);
        bool pictured = texture != nullptr && texture->capacity_width > 0 && texture->capacity_height > 0;
        if (!external && !pictured)
        {
            continue;
        }
        ShownImage* image = &view->view_images[view->view_count];
        *image = {};
        image->texture = external ? views->external[i].ui_texture : texture->ui_texture;
        image->x = views->places.rect[i].x;
        image->y = views->places.rect[i].y;
        image->width = views->places.rect[i].width;
        image->height = views->places.rect[i].height;
        if (pictured)
        {
            const uint32_t* place = view_place(views, i);
            float capacity_width = static_cast<float>(texture->capacity_width);
            float capacity_height = static_cast<float>(texture->capacity_height);
            image->u_min = static_cast<float>(place[0]) / capacity_width;
            image->v_min = static_cast<float>(place[1]) / capacity_height;
            image->u_max = static_cast<float>(place[0] + place[2]) / capacity_width;
            image->v_max = static_cast<float>(place[1] + place[3]) / capacity_height;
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

    // The labels: a DS's TOP and BOTTOM (TOUCH over the bottom one), with its
    // name when several are linked; other views by number.
    ScreenLabelsView* labels = &view->view_labels;
    *labels = {};
    uint32_t screens = external ? views->screens : views->count;
    if (views->shown && now_ms < views->labels_until_ms && screens >= 2)
    {
        uint64_t left = views->labels_until_ms - now_ms;
        float alpha = left < FADE_MS ? static_cast<float>(left) / static_cast<float>(FADE_MS) : 1.0f;
        labels->count = views->count;
        for (uint32_t i = 0; i < views->count; i++)
        {
            labels->rect[i] = views->places.rect[i];
            labels->view_alpha[i] = views->places.alpha[i];
            char screen[16] = {};
            screen_name(app, i % screens, screens, screen, sizeof(screen));
            char console[16] = {};
            if (external)
            {
                app_link_ui_console_name(app, i / screens + 1, false, console, sizeof(console) - 1);
                std::strcat(console, " ");
            }
            std::snprintf(labels->name[i], sizeof(labels->name[i]), "%s%s", console, screen);
            labels->touch[i] = screens == 2 && i % screens == 1;
        }
        labels->alpha = alpha;
        std::snprintf(labels->touch_text, sizeof(labels->touch_text), "%s", piccolo_text(&app->strings, Str::view_touch));
        labels->touch_alpha = alpha;
    }
    // A link console's P2 CONNECTED or P2 DISCONNECTED: its words (drawn even where
    // the pass can't run: then they alone tell it).
    for (uint32_t i = 0; views->shown && external && i < views->count; i += views->screens)
    {
        ScreenRect console = {};
        float alpha = 0.0f;
        for (uint32_t v = i; v < i + views->screens && v < views->count; v++)
        {
            join_place(&console, &views->places.rect[v], views->places.alpha[v]);
            alpha = std::fmax(alpha, views->places.alpha[v]);
        }
        const VhsOsd* words = &views->external[i].words;
        if (words->alpha <= 0.0f || view->vhs_words_count >= SCREEN_LAYOUT_MAX_VIEWS)
        {
            continue;
        }
        VhsOsd* osd = &view->vhs_words[view->vhs_words_count];
        *osd = *words;
        osd->x = console.x;
        osd->y = console.y;
        osd->width = console.width;
        osd->height = console.height;
        osd->alpha *= alpha;
        view->vhs_words_count++;
    }
    return views->shown;
}

void app_views_set_sources(App* app, const AppViewSource* sources, uint32_t count, uint32_t screens)
{
    AppViews* views = &app->views;
    if (views->external_count < 2 && count >= 2)
    {
        views->primary = 0;   // the consoles come up: console 1, not the lone game's BOTTOM
    }
    views->screens = screens;
    views->external_count = count < SCREEN_LAYOUT_MAX_VIEWS ? count : SCREEN_LAYOUT_MAX_VIEWS;
    for (uint32_t i = 0; i < views->external_count; i++)
    {
        views->external[i] = sources[i];
    }
}

bool app_views_point(const App* app, float x, float y, uint32_t* console, float* frame_x, float* frame_y)
{
    const AppViews* views = &app->views;
    *console = 1;
    int32_t hit = screen_layout_hit(views->places.rect, views->places.alpha, views->count, x, y);
    if (hit < 0)
    {
        return false;
    }
    uint32_t view = static_cast<uint32_t>(hit);
    bool external = views->external_count >= 2;
    uint32_t width = views->frame_width;
    uint32_t height = views->frame_height;
    if (external)
    {
        const VideoTexture* texture = views->external[view].texture;
        *console = view / views->screens + 1;
        width = texture != nullptr ? texture->content_width : 0;
        height = texture != nullptr ? texture->content_height : 0;
    }
    if (width == 0 || height == 0)
    {
        return false;
    }
    const ScreenRect* rect = &views->places.rect[view];
    const uint32_t* place = view_place(views, view);
    float u = (x - rect->x) / rect->width;
    float v = (y - rect->y) / rect->height;
    *frame_x = (static_cast<float>(place[0]) + u * static_cast<float>(place[2])) / static_cast<float>(width);
    *frame_y = (static_cast<float>(place[1]) + v * static_cast<float>(place[3])) / static_cast<float>(height);
    return true;
}

bool app_views_console_area(const App* app, uint32_t console, ScreenRect* area)
{
    const AppViews* views = &app->views;
    bool found = false;
    for (uint32_t view = 0; views->shown && views->external_count >= 2 && view < views->count; view++)
    {
        const ScreenRect* rect = &views->places.rect[view];
        if (view / views->screens + 1 != console || views->places.alpha[view] <= 0.0f || rect->width <= 0.0f || rect->height <= 0.0f)
        {
            continue;
        }
        float left = found ? std::min(area->x, rect->x) : rect->x;
        float top = found ? std::min(area->y, rect->y) : rect->y;
        float right = found ? std::max(area->x + area->width, rect->x + rect->width) : rect->x + rect->width;
        float bottom = found ? std::max(area->y + area->height, rect->y + rect->height) : rect->y + rect->height;
        *area = ScreenRect{left, top, right - left, bottom - top};
        found = true;
    }
    return found;
}

bool app_views_apart(const App* app)
{
    const AppViews* views = &app->views;
    bool consoles = views->external_count >= 2 && views->screens >= 2 &&
                    piccolo_settings_screens_shown(&app->settings) == ScreensShown::both;   // PRIMARY is two screens
    return app_views_relevant(app) && (consoles || piccolo_settings_screen_layout(&app->settings) != ScreenLayoutMode::primary);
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
            app_link_ui_console_name(app, views->last_primary / views->screens + 1, false, which, sizeof(which));
        }
        else
        {
            screen_name(app, views->last_primary, views->count, which, sizeof(which));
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
        join_place(&all, &views->places.rect[i], views->places.alpha[i]);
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

// SCREEN LAYOUT or SCREENS written at its layer, however SCREEN MANAGER was
// opened (Andrés, 2026-12-23): the game's or folder's when it comes from there,
// else the core's.
static void write_at_its_layer(App* app, const char* key, const char* value)
{
    SettingLayer source = SettingLayer::defaults;
    settings_get(&app->settings, key, &source);
    SettingLayer layer = source == SettingLayer::game || source == SettingLayer::folder ? source : SettingLayer::core;
    settings_set(&app->settings, layer, key, value);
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
        state->excluded[i] = (external && views->external[i].excluded) || screen_left_out(app, i);
    }
    state->screens = external ? views->screens : 1;
    state->screens_shown = piccolo_settings_screens_shown(&app->settings);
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
    if (action->focused && action->mode != piccolo_settings_screen_layout(&app->settings))
    {
        write_at_its_layer(app, PICCOLO_SCREEN_LAYOUT, piccolo_settings_screen_layout_value(action->mode));
    }
    if (action->screens_picked && action->screens_shown != piccolo_settings_screens_shown(&app->settings))
    {
        write_at_its_layer(app, PICCOLO_SCREENS_SHOWN, piccolo_settings_screens_shown_value(action->screens_shown));
    }
    if (action->close)
    {
        app_close(app, UiLayer::screen_manager);
    }
}
