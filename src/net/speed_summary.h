#pragma once

// What a device's speed test found, with no GUI: the best rate each way that
// lost no more than NET_SPEED_SUMMARY_MAX_LOSS, kept by device key while
// piccolo runs. Each step the device reports (net_speed.h speed_result) is
// added here by app_net_remote.cpp; SETTINGS > NETWORK's cards read it.

#include <cstdint>
#include <vector>

#include "net_noise.h"
#include "net_speed.h"

constexpr uint16_t NET_SPEED_SUMMARY_MAX_LOSS = 20;   // per mille

struct NetSpeedSummary
{
    uint8_t  key[NET_KEY_SIZE] = {};
    uint32_t down_kbps = 0;   // 0 = none clean (or not tested)
    uint32_t up_kbps = 0;
    uint32_t down_last_asked = 0;   // a step asking less than the last starts a new test
    uint32_t up_last_asked = 0;
    bool     down_tested = false;
    bool     up_tested = false;
};

// One step of the device `key`'s test: its entry is made on the first step; a
// step asking no more than the last one of its direction starts a new test
// (the best goes back to none); a step within the loss limit that got more
// than the best becomes the best.
void speed_summary_add(std::vector<NetSpeedSummary>* results, const uint8_t* key, const NetSpeedResult* result);

// The device `key`'s entry, nullptr = none (`results` may be nullptr).
const NetSpeedSummary* speed_summary_find(const std::vector<NetSpeedSummary>* results, const uint8_t* key);
