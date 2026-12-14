#include "app_views.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_game.h"
#include "app_input.h"
#include "hud_view.h"
#include "piccolo_text.h"
#include "ui.h"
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

// A view with a picture now (a link console starting, or stopped between others, has none).
static bool has_picture(const App* app, uint32_t view)
{
    const AppViews* views = &app->views;
    if (view >= views->count)
    {
        return false;
    }
    if (views->external_count >= 2 && views->external[view].excluded)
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
    }
    layout.mode = mode;
    uint32_t primary = chosen_primary(app);
    layout.primary = views->peeking ? next_with_picture(app, primary, 1) : primary;
    views->visible = screen_layout_shown_count(&layout);
    ScreenLayoutResult result = {};
    screen_layout_compute_gap_share(&layout, piccolo_settings_screen_gap_share(&app->settings), &result);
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
    if ((!views->shown && !views->card_preview) || now_ms >= views->card_until_ms)
    {
        views->card_preview = views->card_preview && now_ms < views->card_until_ms;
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
        if (views->external_count >= 2 && views->shown)
        {
            app_link_ui_console_name(app, views->last_primary + 1, false, which, sizeof(which));
        }
        else if (views->count == 2 || views->card_preview)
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

void app_views_preview_card(App* app)
{
    uint64_t now_ms = SDL_GetTicks();
    app->views.card_preview = true;
    app->views.card_since_ms = now_ms;
    app->views.card_until_ms = now_ms + CARD_MS;
}

void app_views_screen_manager(App* app)
{
    if (!app->views.manager_open)
    {
        app->views.manager_scoped = false;   // its hotkey's rule (app_views_set_layout)
    }
    app_toggle_widget(app, UiLayer::screen_manager);
}

void app_views_open_manager_at(App* app, SettingLayer scope)
{
    app->views.manager_scoped = true;
    app->views.manager_layer = scope;
    app_open_widget(app, UiLayer::screen_manager);
}

bool app_views_relevant(const App* app)
{
    // A DS's screens, or the link cable's consoles, laid out: two or more with a picture.
    return app->views.shown && app->views.visible >= 2;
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

void app_views_set_layout(App* app, ScreenLayoutMode mode)
{
    if (piccolo_settings_screen_layout(&app->settings) == mode)
    {
        return;
    }
    SettingLayer source = SettingLayer::defaults;
    settings_get(&app->settings, PICCOLO_SCREEN_LAYOUT, &source);
    SettingLayer layer = source == SettingLayer::game || source == SettingLayer::folder ? source : SettingLayer::core;
    if (app->views.manager_scoped)
    {
        layer = app->views.manager_layer;   // opened from PICTURE: its row's SCOPE, as the rows around it
    }
    settings_set(&app->settings, layer, PICCOLO_SCREEN_LAYOUT, piccolo_settings_screen_layout_value(mode));
    app->views.manager_changed = true;
}

void app_views_view(App* app, UiView* view)
{
    AppViews* views = &app->views;
    if (views->manager_open && !app_views_relevant(app))
    {
        app_close(app, UiLayer::screen_manager);   // the views went (the game ended, a preset came on, a console stopped)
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
    // PAGE LEFT / RIGHT, as the controller in use names them (LB / RB, PG UP / PG DN).
    char back[24] = {};
    char next[24] = {};
    app_input_driver_key_name(app, InputAction::ui_page_left, back, sizeof(back));
    app_input_driver_key_name(app, InputAction::ui_page_right, next, sizeof(next));
    if (back[0] != '\0' && next[0] != '\0')
    {
        std::snprintf(state->switch_keys, sizeof(state->switch_keys), "%s / %s", back, next);
    }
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
