// The frame's drawing (ui.h): retroui, the game view and the windows' draw
// functions only. No model here: what is shown comes in the UiView, what was
// done goes out in the UiActions.

#include "ui.h"

#include "platform.h"

#include "game_view.h"
#include "netplay_panel.h"
#include "ports_view.h"
#include "touch_ui.h"

// ---------------------------------------------------------------------------
// Drawing helpers

// The VHS look's words, over the game and behind every window.
static void draw_vhs_words(const UiView* view, RetroUiFont* pixel_font, int32_t scale)
{
    if (view->vhs_words_count == 0)
    {
        return;
    }
    retro_ui_begin_layer("##vhs_words", pixel_font, scale, false);
    for (uint32_t i = 0; i < view->vhs_words_count; i++)
    {
        vhs_osd_draw(&view->vhs_words[i], pixel_font);
    }
    retro_ui_end_layer();
}

// Over the views, under their labels and words.
static void draw_view_covers(const UiView* view, RetroUiFont* pixel_font, int32_t scale)
{
    retro_ui_begin_layer("##view_covers", pixel_font, scale, false);
    for (uint32_t i = 0; i < view->view_count; i++)
    {
        const ShownImage* image = &view->view_images[i];
        if ((view->view_cover[i] >> 24) != 0)
        {
            retro_ui_layer_rect(image->x, image->y, image->width, image->height, view->view_cover[i]);
        }
    }
    retro_ui_end_layer();
}

// The game view widget: behind every window, menu bar included.
static void draw_game(const UiView* view, RetroUiFont* pixel_font, int32_t scale)
{
    if (view->game_shown && view->view_count > 0)
    {
        for (uint32_t i = 0; i < view->view_count; i++)
        {
            if (view->view_images[i].texture != 0)   // (none: no descriptor set to bind)
            {
                game_view_draw(&view->view_images[i]);
            }
        }
        draw_view_covers(view, pixel_font, scale);
        screen_labels_draw(&view->view_labels, pixel_font, scale);
        draw_vhs_words(view, pixel_font, scale);
        return;
    }
    if (view->game_shown)
    {
        game_view_draw(&view->game_image);
    }
    if (view->game_shown && view->compare_shown)
    {
        game_view_draw(&view->compare_image);   // over its left half, a line where they meet
        game_view_draw_divider(view->compare_image.x + view->compare_image.width, view->compare_image.y,
                               view->compare_image.height);
    }
    if (view->game_shown)
    {
        draw_vhs_words(view, pixel_font, scale);
    }
}

// Over the game, behind the HUD and every window.
static void draw_game_cover(const UiView* view, RetroUiFont* pixel_font, int32_t scale)
{
    if ((view->game_cover >> 24) == 0)
    {
        return;
    }
    retro_ui_begin_layer("##game_cover", pixel_font, scale, false);
    retro_ui_layer_rect(0.0f, 0.0f, view->screen_width, view->screen_height, view->game_cover);
    retro_ui_end_layer();
}

// The HUD widgets' state icons and notification cards (retroui's hud_view),
// behind every window.
// At HUD SIZE's scale (UiView::hud_scale), not the windows'.
static void draw_hud(const UiView* view, RetroUiFont* pixel_font)
{
    hud_view_draw(view->hud, &view->hud_area, pixel_font, view->hud_scale, view->hud_now_ms, view->hud_front);
}

// INTERFACE > BACKGROUND TRANSPARENCY: the whole screen covered by the
// theme's BACKGROUND color at that opacity, behind every window (the menu bar
// stays on top of it). The only one: drawn once a frame, here; widgets and
// modals don't dim the screen themselves.
static void draw_menu_backdrop(const UiView* view, RetroUiFont* pixel_font, int32_t scale)
{
    if ((view->backdrop >> 24) == 0)
    {
        return;
    }
    retro_ui_begin_layer("##menu_backdrop", pixel_font, scale, false);
    retro_ui_layer_rect(0.0f, 0.0f, view->screen_width, view->screen_height, view->backdrop);
    retro_ui_end_layer();
}

// The menu bar, while it shows (no status line: messages, and why a game
// is paused, are HUD cards). Returns its pick (-1: none).
static int32_t draw_menu_bar(const UiView* view, const UiWindows* windows, RetroUiFont* pixel_font, int32_t scale)
{
    if (!view->menu_shown)
    {
        return -1;
    }
    bool pointed = view->tour_shown && view->tour.target == TourTarget::menu_item;
    return retro_ui_menu_bar(pixel_font, scale, view->menus, view->menu_count, view->open_menu,
                             pointed ? view->tour.item : RETRO_UI_MENU_NONE, pointed ? &windows->tour->spot : nullptr);
}

// The QUICK MENU panel being drawn, nullptr: none (or the desktop's window,
// which leaves the screen's edges alone).
static const QuickMenu* quick_menu_drawn(const UiView* view, const UiWindows* windows)
{
    return view->quick_shown && !windows->quick->window ? windows->quick : nullptr;
}

// The button guide: the QUICK MENU panel's last row, else right of the ports'
// tabs. Returns where its line starts (retro pixels).
static float draw_button_guide(const UiView* view, const UiWindows* windows, RetroUiFont* pixel_font, int32_t scale)
{
    float block = static_cast<float>(scale > 0 ? scale : 1);
    float left = view->ports_tabs.menu_shown && !view->guide.strip ? ports_view_tabs_right(&windows->ports->view) : 0.0f;
    float right = view->screen_width / block;
    const QuickMenu* quick = quick_menu_drawn(view, windows);
    if (quick != nullptr && view->quick.touch && !view->guide.strip)
    {
        return right;   // a finger drives it: the panel keeps no row for the line
    }
    if (quick != nullptr)
    {
        left = quick->panel_left;
    }
    return button_guide_bar_draw(&view->guide, pixel_font, scale, left, right, view->screen_height / block, quick != nullptr);
}

// Where what the tour points at is, this frame.
static RetroUiSpot tour_spot(const UiView* view, const UiWindows* windows, int32_t scale)
{
    float block = static_cast<float>(scale);
    const TourBox* box = &view->tour.box;
    switch (view->tour.target)
    {
    case TourTarget::none:
        break;
    case TourTarget::menu_bar:
        return RetroUiSpot{view->menu_shown, 0.0f, 0.0f, view->screen_width, retro_ui_menu_bar_height(scale)};
    case TourTarget::menu_item:
        return view->menu_shown ? windows->tour->spot : RetroUiSpot{};
    case TourTarget::guide:
    {
        float left = windows->tour->guide_left * block;
        float height = retro_ui_guide_height() * block;
        return RetroUiSpot{height > 0.0f && left < view->screen_width, left, view->screen_height - height, view->screen_width - left, height};
    }
    case TourTarget::phone_menu:
    case TourTarget::phone_rotate:
    case TourTarget::phone_load:
    case TourTarget::phone_item:
        return windows->mobile_home->spot;
    case TourTarget::tabs:
    case TourTarget::pad:
    case TourTarget::squares:
        return RetroUiSpot{box->width > 0.0f && box->height > 0.0f, box->x, box->y, box->width, box->height};
    }
    return RetroUiSpot{};
}

// The tour over everything the frame drew, and the button guide with its keys over that.
static void draw_tour(const UiView* view, UiWindows* windows, RetroUiFont* pixel_font, int32_t scale, UiActions* actions)
{
    RetroUiSpot spot = tour_spot(view, windows, scale);
    actions->tour = tour_widget_draw(&view->tour, &spot, &windows->tour->pointer, pixel_font, scale, view->screen_width, view->screen_height);
    windows->tour->guide_left = draw_button_guide(view, windows, pixel_font, scale);
    ui_toolkit_return_pointer(&windows->tour->pointer);   // for the cursor
}

// To draw this window now (UiView::stack)? Not under another one; back on top
// it keeps its place and its focus. (A closed one's draw does nothing.)
static bool window_shown(const UiView* view, UiLayer layer)
{
    bool top = ui_top(view->stack) == layer;
    retro_ui_window_returns(top && view->covered[static_cast<uint32_t>(layer)]);
    return top || !ui_is_open(view->stack, layer);
}

// ---------------------------------------------------------------------------
// The frame

void ui_draw(const UiView* view, UiWindows* windows, RetroUiFont* pixel_font, int32_t scale, UiActions* actions)
{
    // The phone UI's screens end above the button guide (the QUICK MENU has its own row for it).
    windows->quick->panel.touch_guide = view->guide.strip;
    windows->mobile_home->panel.touch_guide = view->guide.strip;   // the one panel's MAIN MENU and TOOLS, alike
    windows->netplay->panel.side.touch_guide = view->guide.strip;
    bool strip = view->guide.strip && quick_menu_drawn(view, windows) == nullptr;
    // (Two lines upright when one doesn't fit, at UI HELP SIZE: the height the guide had last frame.)
    float guide_lines = retro_ui_guide_height() > 0.0f ? retro_ui_guide_height() : SIDE_PANEL_GUIDE;
    retro_ui_set_bottom_reserved(strip ? guide_lines * static_cast<float>(scale) : 0.0f);
    draw_game(view, pixel_font, scale);   // background, behind everything
    draw_game_cover(view, pixel_font, scale);
    if (view->picture_alone)
    {
        return;
    }
    if (view->game_alone)
    {
        draw_hud(view, pixel_font);
        retro_ui_cursor(scale, false);
        return;
    }
    if (view->tour_shown)
    {
        ui_toolkit_take_pointer(&windows->tour->pointer);   // nothing under it is pressed
    }
    // The menu snow, on the same background list after the game: over the
    // picture, behind every window and the menu bar.
    if (view->snow != nullptr)
    {
        snow_view_draw(view->snow, 0.0f, 0.0f, scale);
    }
    // Who plays over the network, under the touch gamepad.
    if (view->session != nullptr)
    {
        session_widget_draw(view->session, &view->session_view, pixel_font, view->hud_scale);
    }
    // The touch gamepad over the game (or its EDIT LAYOUT).
    onscreen_pad_draw(windows->pad, &view->pad, pixel_font, &actions->pad);
    if (windows->pad->editor.active)
    {
        overlay_window_draw(&windows->pad->button_window, &windows->pad->extras, &view->overlay, pixel_font, scale, &actions->overlay);
    }
    StatsHudSquaresLook squares_look = {windows->pad->buttons, view->pad.look.smooth};
    pad_squares_draw(&view->squares, &squares_look, pixel_font);
    // ROTATE for a few seconds after the phone was turned, over the pad.
    HudChip rotate = view->rotate;
    actions->rotate = rotate_widget_draw(&rotate, pixel_font, scale, view->rotate_now_ms);
    // The ports' tabs, behind every window (they peek while the menu is up).
    ports_widget_draw_tabs(windows->ports, &view->ports_tabs, pixel_font, scale);
    draw_hud(view, pixel_font);
    draw_menu_backdrop(view, pixel_font, scale);   // (after the tabs: behind them and every window)
    actions->menu_picked = draw_menu_bar(view, windows, pixel_font, scale);
    // The phone: HOME behind every window (a page covers it), the ☰ sidebar
    // over it (never up with a window). SETTINGS' pages and INPUT's are drawn
    // inside it, a level of the one panel (mobile_home.h): the panel, the
    // page in its place, then the panel's help bar.
    bool hosted = view->phone && view->mobile_home.hosted;
    RetroUiHost* host = hosted ? &windows->mobile_home->host : nullptr;
    bool input_hosted = hosted && view->mobile_home.hosted_input;
    if (view->phone)
    {
        mobile_home_draw(windows->mobile_home, &view->mobile_home, pixel_font, scale, &actions->mobile_home);
    }

    if (window_shown(view, UiLayer::settings))
    {
        settings_window_draw(windows->settings, windows->network, &view->settings, pixel_font, scale,
                             input_hosted ? nullptr : host, &actions->settings);
    }
    if (input_hosted && window_shown(view, UiLayer::input))
    {
        input_window_draw(windows->input, windows->bind_capture, &view->input, pixel_font, scale, host, &actions->input);
    }
    if (view->phone)
    {
        mobile_home_draw_end(windows->mobile_home, pixel_font, scale);
    }
    if (view->settings.network != nullptr && window_shown(view, UiLayer::devices))
    {
        devices_window_draw(windows->devices, view->settings.network, pixel_font, scale, &actions->settings.network);
    }
    // LOAD GAME, SETTINGS' CHOOSE FOLDER.
    if (window_shown(view, windows->picker->mode == FilePickerMode::folder ? UiLayer::choose_folder : UiLayer::load_game))
    {
        file_picker_draw(windows->picker, &view->picker, pixel_font, scale, &actions->picker);
    }
    if (view->quick_shown)
    {
        if (windows->quick->window)
        {
            quick_menu_window_draw(windows->quick, windows->options_ui, &view->quick, pixel_font, scale, &actions->quick);
        }
        else
        {
            quick_menu_draw(windows->quick, windows->options_ui, &view->quick, pixel_font, scale, &actions->quick);
        }
    }
    else
    {
        windows->quick->covered = windows->quick->open;
    }
    if (window_shown(view, UiLayer::image_settings))
    {
        image_window_draw(windows->image, &view->image, pixel_font, scale, &actions->image);
    }
    if (window_shown(view, UiLayer::shader_params))
    {
        params_window_draw(windows->params, &view->params, pixel_font, scale, &actions->params);
    }
    // PICTURE > PRESET > CHOOSE's picker.
    if (window_shown(view, UiLayer::choose_shader))
    {
        file_picker_draw(windows->shader_picker, &view->shader_picker, pixel_font, scale, &actions->shader_picker);
    }
    if (view->ports_shown)
    {
        ports_widget_draw_board(windows->ports, &view->ports_board, pixel_font, scale, &actions->ports);
    }
    if (view->dvr_shown)
    {
        dvr_widget_draw(windows->dvr, &view->dvr, pixel_font, scale, &actions->dvr);
    }
    if (view->remapper_shown)
    {
        remapper_widget_draw(windows->remapper, &windows->remapper_parts, &view->remapper, pixel_font, scale, &actions->remapper);
    }
    if (window_shown(view, UiLayer::core_options))
    {
        core_options_manager_draw(windows->manager_open, windows->options_ui, &view->manager, pixel_font, scale,
                                  &actions->manager);
    }
    if (window_shown(view, UiLayer::cores))
    {
        cores_window_draw(windows->cores, &view->cores, pixel_font, scale, &actions->cores);
    }
    if (view->share_shown && window_shown(view, UiLayer::share))
    {
        file_manager_window_draw(windows->share, windows->share_browser, &view->share, pixel_font, scale, &actions->share);
    }
    // TOOLS > PAIR..., also a device asking to pair (over anything).
    if (view->pair_shown && window_shown(view, UiLayer::pair))
    {
        pair_window_draw(windows->pair, windows->pairing, &view->pair, pixel_font, scale, &actions->pair);
    }
    if (view->netplay_shown && window_shown(view, UiLayer::netplay))
    {
        if (windows->netplay->panel.on)
        {
            netplay_panel_draw(windows->netplay, &view->netplay, pixel_font, scale, &actions->netplay);
        }
        else
        {
            netplay_window_draw(windows->netplay, &view->netplay, pixel_font, scale, &actions->netplay);
        }
    }
    else if (view->netplay_shown)
    {
        windows->netplay->panel.covered = true;
    }
    if (!input_hosted && window_shown(view, UiLayer::input))
    {
        input_window_draw(windows->input, windows->bind_capture, &view->input, pixel_font, scale, nullptr, &actions->input);
    }
    if (window_shown(view, UiLayer::map_controller))
    {
        map_window_draw(windows->map, &view->map, pixel_font, scale, &actions->map);
    }
    if (view->load_core_shown)
    {
        if (windows->load_page != nullptr)
        {
            load_page_core_draw(windows->load_page, &view->load_core, pixel_font, scale, &actions->load_core);
        }
        else
        {
            load_core_window_draw(&view->load_core, pixel_font, scale, &actions->load_core);
        }
    }
    if (view->device_game_shown)
    {
        if (windows->load_page != nullptr)
        {
            load_page_device_game_draw(windows->load_page, &view->device_game, pixel_font, scale, &actions->device_game);
        }
        else
        {
            device_game_window_draw(&view->device_game, pixel_font, scale, &actions->device_game);
        }
    }
    // The questions: in the browser the page asks them (app_web_question).
    if (view->safe_start_shown && !PICCOLO_BROWSER)
    {
        safe_start_window_draw(&view->safe_start, pixel_font, scale, &actions->safe_start);
    }
    if (view->settings_error_shown && !PICCOLO_BROWSER)
    {
        settings_error_window_draw(&view->settings_error, pixel_font, scale, &actions->settings_error);
    }
    if (view->shader_check_shown && !PICCOLO_BROWSER)
    {
        actions->shader_check = shader_check_view_draw_window(pixel_font, scale, &view->shader_check_text,
                                                              view->shader_check_preset.c_str(),
                                                              view->shader_check_measured_fps,
                                                              view->shader_check_target_fps,
                                                              view->shader_check_asked_ms, view->shader_check_now_ms);
    }
    if (view->text_input_shown && !PICCOLO_BROWSER)
    {
        text_input_window_draw(windows->text_input, &view->text_input, pixel_font, scale, &actions->text_input);
    }
    if (window_shown(view, UiLayer::about))
    {
        about_window_draw(windows->about, &view->about, pixel_font, scale, &actions->about);
    }
    if (window_shown(view, UiLayer::help))
    {
        help_window_draw(windows->help, &view->help, pixel_font, scale, &actions->help);
    }
    if (view->link_cable_shown)
    {
        link_cable_window_draw(&view->link_cable, windows->link_cable, pixel_font, scale, view->link_cable_opening,
                               &actions->link_cable);
        actions->link_cable_drawn = true;
    }
    if (view->screen_manager_shown)
    {
        screen_manager_window_draw(&view->screen_manager, windows->screen_sheet, pixel_font, scale, view->screen_manager_opening,
                                   &actions->screen_manager);
    }
    if (view->slots_shown)
    {
        slots_window_draw(&view->slots, windows->slots_sheet, pixel_font, scale, view->slots_opening, &actions->slots);
    }
    // (The question about a newer save is the page's in the browser.)
    if (view->save_file_shown && !(PICCOLO_BROWSER && ui_top(view->stack) == UiLayer::newer_save))
    {
        save_file_window_draw(&view->save_file, windows->save_file_sheet, pixel_font, scale, view->save_file_opening, &actions->save_file);
    }
    if (window_shown(view, UiLayer::continue_window))
    {
        continue_window_draw(windows->continue_window, &view->continue_window, pixel_font, scale, &actions->continue_window);
    }
    if (view->debug_shown && window_shown(view, UiLayer::debug))
    {
        // At UI HELP SIZE, as the help (Andrés, 2026-12-27; UI SIZE was too big).
        debug_window_draw(&view->debug, pixel_font, retro_ui_help_scale(scale), &actions->debug);
    }
    if (view->fps_shown)
    {
        // (Under the touch gamepad's buttons, which keep working. At the right it
        // goes under the squares, or over them at the bottom, when they are there.)
        float top = view->menu_shown ? retro_ui_menu_bar_height(scale) : 0.0f;
        const StatsHudRect* squares = &view->squares.row;
        if (view->squares.shown && squares->y < squares->height && view->fps_spot.y <= 0.0f && view->fps_spot.x > 0.5f)
        {
            top = squares->y + squares->height;
        }
        float bottom = view->screen_height;
        if (view->squares.shown && squares->y + 2.0f * squares->height > bottom && view->fps_spot.y >= 1.0f && view->fps_spot.x > 0.5f)
        {
            bottom = squares->y;
        }
        fps_meter_draw(&view->fps_card, &view->fps_spot, pixel_font, view->hud_scale, view->screen_width, bottom, top,
                       !windows->pad->shown, &actions->fps_places);
    }
    if (!view->tour_shown)
    {
        draw_button_guide(view, windows, pixel_font, scale);
    }
    retro_ui_raise_popups();   // the temporary popups over the guide; full widgets stay under it
    if (view->tour_shown)
    {
        draw_tour(view, windows, pixel_font, scale, actions);
    }
    retro_ui_scrollbars(scale);
    for (uint32_t p = 0; p < view->pointer_count; p++)
    {
        const PlayerPointer* pointer = &view->pointers[p];
        retro_ui_player_cursor(scale, pointer->x, pointer->y, retro_ui_player_color(pointer->player));
    }
    retro_ui_cursor(scale, view->cursor_shown);   // the theme's cursor, on top of everything
}
