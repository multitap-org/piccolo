#pragma once

// LOAD GAME and CHOOSE FOLDER on a page (phones and consoles): big rows over the
// dark screen. LOAD GAME asks for the core after the file (load_game_rules.h);
// CHOOSE FOLDER has only folders and USE THIS FOLDER low on the screen. file_picker_draw calls it.

#include <cstdint>

#include "file_picker.h"
#include "retro_ui_font.h"

void load_game_page_draw(FilePicker* picker, const FilePickerState* state, RetroUiFont* pixel_font, int32_t scale,
                         FilePickerAction* action);
