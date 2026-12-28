#pragma once

// The remapper's PRESETS (Andrés, 2026-12-27): ready-made mappings, applied
// with one press over the remap being edited ("que sea básico, se aplica
// encima"). Nothing is kept of what was there: what's left over is the
// player's to clean, in EDIT MAPPING. They come from a file, never from the
// code ("no quiero que vengan hardcoded"): layouts/remap_presets.cfg, or the
// one in piccolo's folder. No GUI.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "input_bindings.h"
#include "text_by_language.h"

struct RemapPreset
{
    TextByLanguage                    name;
    TextByLanguage                    help;      // one short line
    std::vector<InputBindingOverride> changes;   // what it writes, only this
};

// In the file's order, the one they're shown in.
struct RemapPresets
{
    std::vector<RemapPreset> list;
};

// Fills `presets` from the text of a remap_presets.cfg: a section per preset,
// name, help and a line per action as input.cfg writes them ("pad.up =
// button:dpad_up axis:left_y-", "none" unbinds). One with a line not
// understood, or that writes nothing, is skipped (logged). Returns the ones kept.
size_t remap_presets_parse(RemapPresets* presets, const char* text, size_t size, const char* source_name);

// Reads `path`. False if it can't be read or has none: `presets` is then left as it was.
bool remap_presets_load(RemapPresets* presets, const char* path);

// The core's device has every control it gives an input to (`actions`: the
// device's; what it only unbinds may be missing).
bool remap_preset_fits(const RemapPreset* preset, const std::vector<InputAction>* actions);

// What plays now is already what it writes.
bool remap_preset_in_use(const RemapPreset* preset, const InputBindingSet* effective);

// Writes it over the remap being edited (remap_edit.h); every other control stays as it was.
void remap_preset_apply(const RemapPreset* preset, InputSystem* input, uint32_t controller, uint32_t port);
