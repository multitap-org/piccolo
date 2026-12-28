// The button guide's line (button_guide_bar.h): piccolo's items, words and
// holds into retroui's guide bar (guide_bar.h), which draws it (piccoletto
// uses the same one).

#include "button_guide_bar.h"

#include <cstdio>

#include "guide_bar.h"
#include "key_text.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // the hold ring

static_assert(BUTTON_GUIDE_ITEMS_MAX <= GUIDE_BAR_ITEMS_MAX, "every item has a place on the bar");

static const char* word_text(const Localization* strings, ButtonGuideWord word)
{
    switch (word)
    {
    case ButtonGuideWord::ok:         return piccolo_text(strings, Str::guide_ok);
    case ButtonGuideWord::pick:       return piccolo_text(strings, Str::guide_pick);
    case ButtonGuideWord::open:       return piccolo_text(strings, Str::guide_open);
    case ButtonGuideWord::back:       return piccolo_text(strings, Str::guide_back);
    case ButtonGuideWord::close:      return piccolo_text(strings, Str::guide_close);
    case ButtonGuideWord::close_list: return piccolo_text(strings, Str::guide_close_list);
    case ButtonGuideWord::game:       return piccolo_text(strings, Str::guide_game);
    case ButtonGuideWord::tabs:       return piccolo_text(strings, Str::guide_tabs);
    case ButtonGuideWord::select:     return piccolo_text(strings, Str::guide_select);
    case ButtonGuideWord::scroll:     return piccolo_text(strings, Str::guide_scroll);
    case ButtonGuideWord::preview:   return piccolo_text(strings, Str::guide_preview);
    case ButtonGuideWord::no_shader:  return piccolo_text(strings, Str::guide_no_shader);
    case ButtonGuideWord::reset:      return piccolo_text(strings, Str::guide_reset);
    case ButtonGuideWord::defaults:   return piccolo_text(strings, Str::guide_defaults);
    case ButtonGuideWord::share:      return piccolo_text(strings, Str::guide_share);
    case ButtonGuideWord::copy:       return piccolo_text(strings, Str::guide_copy);
    case ButtonGuideWord::mark:       return piccolo_text(strings, Str::guide_mark);
    case ButtonGuideWord::menu:       return piccolo_text(strings, Str::guide_menu);
    case ButtonGuideWord::actions:    return piccolo_text(strings, Str::guide_actions);
    case ButtonGuideWord::filter:     return piccolo_text(strings, Str::guide_filter);
    case ButtonGuideWord::remap:      return piccolo_text(strings, Str::guide_remap);
    case ButtonGuideWord::restart:    return piccolo_text(strings, Str::guide_restart);
    case ButtonGuideWord::test:       return piccolo_text(strings, Str::guide_test);
    case ButtonGuideWord::reset_all:  return piccolo_text(strings, Str::guide_reset_all);
    case ButtonGuideWord::start_now:  return piccolo_text(strings, Str::guide_start_now);
    case ButtonGuideWord::skip:       return piccolo_text(strings, Str::guide_skip);
    case ButtonGuideWord::restore:    return piccolo_text(strings, Str::guide_restore);
    case ButtonGuideWord::move_port:  return piccolo_text(strings, Str::guide_move_port);
    case ButtonGuideWord::quick_switch: return piccolo_text(strings, Str::input_action_hotkey_quick_switch_next);
    case ButtonGuideWord::link:       return piccolo_text(strings, Str::guide_link);
    case ButtonGuideWord::cycle_linked_port: return piccolo_text(strings, Str::guide_cycle_linked_port);
    case ButtonGuideWord::split: return piccolo_text(strings, Str::guide_split);
    case ButtonGuideWord::gui:   return piccolo_text(strings, Str::guide_gui);
    case ButtonGuideWord::grab:  return piccolo_text(strings, Str::guide_grab);
    case ButtonGuideWord::drop:  return piccolo_text(strings, Str::guide_drop);
    case ButtonGuideWord::start_console: return piccolo_text(strings, Str::ports_start);
    case ButtonGuideWord::slot:       return piccolo_text(strings, Str::quick_menu_slot);
    case ButtonGuideWord::save_state: return piccolo_text(strings, Str::quick_menu_save);
    case ButtonGuideWord::load_state: return piccolo_text(strings, Str::quick_menu_load);
    case ButtonGuideWord::section:    return piccolo_text(strings, Str::guide_section);
    case ButtonGuideWord::next:       return piccolo_text(strings, Str::guide_next);
    case ButtonGuideWord::stop_console:  return piccolo_text(strings, Str::ports_stop);
    }
    return "";
}

// How far this item's own button is held (0: not): REMAP's and LINK's their
// own holds, the others BACK's (never a compare: it acts while held).
static float item_held(const ButtonGuideBarState* state, const ButtonGuideItem* item)
{
    if (item->hold && (item->word == ButtonGuideWord::link || item->word == ButtonGuideWord::split))
    {
        return state->link_held;
    }
    if (item->hold && item->word == ButtonGuideWord::gui)
    {
        return state->gui_held;
    }
    if (!item->hold || item->word == ButtonGuideWord::preview || item->word == ButtonGuideWord::defaults ||
        item->word == ButtonGuideWord::save_state ||   // (its ring fills on the button)
        item->word == ButtonGuideWord::reset || item->word == ButtonGuideWord::reset_all)
    {
        return 0.0f;
    }
    return item->word == ButtonGuideWord::remap ? state->remap_held : state->held;
}

static RetroUiFace bar_face(ButtonGuideFace face)
{
    switch (face)
    {
    case ButtonGuideFace::none: return RetroUiFace::none;
    case ButtonGuideFace::a:    return RetroUiFace::a;
    case ButtonGuideFace::b:    return RetroUiFace::b;
    case ButtonGuideFace::x:    return RetroUiFace::x;
    case ButtonGuideFace::y:    return RetroUiFace::y;
    }
    return RetroUiFace::none;
}

static GuideBarGlyph bar_glyph(ButtonGuideGlyph glyph)
{
    switch (glyph)
    {
    case ButtonGuideGlyph::none:        return GuideBarGlyph::none;
    case ButtonGuideGlyph::mouse_left:  return GuideBarGlyph::mouse_left;
    case ButtonGuideGlyph::mouse_wheel: return GuideBarGlyph::mouse_wheel;
    case ButtonGuideGlyph::mouse_right: return GuideBarGlyph::mouse_right;
    }
    return GuideBarGlyph::none;
}

// PRESS ENTER OR START TO PLAY (or RESUME's): both keys in `long_text`
// ("" with one only), the gamepad's alone (else the keyboard's) in
// `short_text`, for where both don't fit.
static void play_texts(const ButtonGuideBarState* state, char* long_text, char* short_text, size_t size)
{
    bool keyboard = state->play_keyboard[0] != '\0';
    bool gamepad = state->play_gamepad[0] != '\0';
    // RESUME: the keyboard's key is pressed, the gamepad's back held (as the line's GAME): "o B", its
    // hold ring before it, filling while held (no "HOLD" word; Andrés, 2026-12-16; before, 2026-12-17).
    // Formats without the ring's %s leave it out.
    char ring[4] = {};
    pixel_font_imgui_hold_ring(state->held, ring);
    char keyboard_key[BUTTON_GUIDE_NAME_MAX + 2] = {};
    char gamepad_key[BUTTON_GUIDE_NAME_MAX + 2] = {};
    key_text_mark(keyboard_key, sizeof(keyboard_key), state->play_keyboard);
    key_text_mark(gamepad_key, sizeof(gamepad_key), state->play_gamepad);
    Str both = state->resume ? Str::guide_resume_both : Str::guide_play_both;
    long_text[0] = '\0';
    if (keyboard && gamepad)
    {
        if (state->resume)
        {
            std::snprintf(long_text, size, piccolo_text(state->strings, both), keyboard_key, ring, gamepad_key);
        }
        else
        {
            std::snprintf(long_text, size, piccolo_text(state->strings, both), keyboard_key, gamepad_key);
        }
    }
    if (state->resume)
    {
        if (gamepad)
        {
            std::snprintf(short_text, size, piccolo_text(state->strings, Str::guide_resume_hold), ring, gamepad_key);
        }
        else
        {
            std::snprintf(short_text, size, piccolo_text(state->strings, Str::guide_resume), keyboard_key);
        }
    }
    else
    {
        std::snprintf(short_text, size, piccolo_text(state->strings, Str::guide_play), gamepad ? gamepad_key : keyboard_key);
    }
}

float button_guide_bar_draw(const ButtonGuideBarState* state, RetroUiFont* pixel_font, int32_t scale, float left,
                            float right, float screen_height, bool row)
{
    GuideBar bar;
    bar.shown = state->shown;
    bar.strip = state->strip;
    char long_text[128] = {};
    char short_text[128] = {};
    if (state->shown && state->play)
    {
        play_texts(state, long_text, short_text, sizeof(long_text));
        bar.text = long_text;
        bar.text_short = short_text;
    }
    else if (state->shown)
    {
        ButtonGuideItem items[BUTTON_GUIDE_ITEMS_MAX];
        uint32_t count = button_guide_items(state->driver, &state->names, state->place, &state->facts, items);
        for (uint32_t i = 0; i < count && i < GUIDE_BAR_ITEMS_MAX; i++)
        {
            GuideBarItem* item = &bar.items[bar.count++];
            item->glyph = bar_glyph(items[i].glyph);
            item->key_count = items[i].key_count;
            for (uint32_t k = 0; k < 2; k++)
            {
                item->keys[k] = items[i].keys[k];
                item->faces[k] = bar_face(items[i].faces[k]);
            }
            item->word = word_text(state->strings, items[i].word);
            item->hold = items[i].hold;
            item->held = item_held(state, &items[i]);
            item->extra = items[i].extra;
        }
        // Whose letters these are: a pad with no layout yet (Andrés, 2026-12-04).
        bar.tail = state->retropad ? piccolo_text(state->strings, Str::guide_retropad) : "";
        bar.note = state->note;
        bar.note_ring = state->note_ring;
    }
    return guide_bar_draw(&bar, pixel_font, scale, left, right, screen_height, row);
}
