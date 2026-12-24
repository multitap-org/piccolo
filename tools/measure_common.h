#pragma once

// What the measuring tools (stream_measure, netplay_measure, rewind_measure,
// rewind_dvr_check, bench) share: the scripted pad they play with, getting a
// game out of a zip / 7z, and what their times say.

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

// The scripted pad (RETRO_DEVICE_ID_JOYPAD_* bits) at a frame: START and A
// every 1.5 s for the first 20 s (menus, file select), then RIGHT and Y held
// (run) with B (jump) every half second.
uint16_t measure_script(uint32_t frame);

// The file to load: `game` itself, or for a zip / 7z its first file,
// extracted into `scratch`. False (printed) if there's nothing to load.
bool measure_content(const char* game, const std::string* scratch, std::string* content);

// Milliseconds since `start`.
double measure_ms_since(std::chrono::steady_clock::time_point start);

// 0 without values.
double measure_average(const std::vector<double>* values);

// The value `share` (0..1) of them are at or under: 0.95 the 95th percentile,
// 0 the least, 1 the most. `sorted`: in ascending order (measure_sort). 0
// without values.
double measure_percentile(const std::vector<double>* sorted, double share);
void measure_sort(std::vector<double>* values);
