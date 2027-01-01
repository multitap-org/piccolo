#pragma once

// What the pairing window and TOOLS > DEVICES show about
// capabilities (multitap-net's NetCaps; labels as Andrés set them on the
// pairing v3 page, 2026-11-25): their names (STREAM shows as REMOTE PLAY,
// SHARE as FILE TRANSFER), the kind chips, the PERMISSIONS checkboxes, and
// the red UNSIGNED BUILD question asked before FILE TRANSFER or SETTINGS is
// granted to a device whose build Multitap didn't sign.

#include <cstddef>
#include <cstdint>
#include <string>

#include "localization.h"
#include "net_trust.h"

#include "retro_ui_controls.h"   // RetroUiAnswer

// One capability's label (a single bit), or "-" for none.
const char* net_caps_ui_label(const Localization* strings, NetCaps cap);
// "FILE TRANSFER, SETTINGS", or "-" for nothing.
void net_caps_ui_list(const Localization* strings, NetCaps caps, char* out, size_t size);
// PICCOLO / PICCOLETTO / PICCOLINO.
const char* net_caps_ui_kind(const Localization* strings, NetAppKind kind);
// A device's chips at the cursor: its kind, dim, and UNSIGNED BUILD in red.
void net_caps_ui_draw_chips(const Localization* strings, NetAppKind kind, bool signed_build);
constexpr uint32_t NET_CAPS_UI_UNSIGNED_TEXT = 0xFFF0A8B4u;   // UNSIGNED BUILD's text (ARGB)
// (What a kind of device offers and uses: multitap-net's net_app_kind_offers
// and net_app_kind_uses, net_trust.h.)

// The PERMISSIONS checkboxes: one per capability in `choices`, `per_row` (1
// or 2) to a row, in bit order. Unticking applies at once (`*value` changes, true is
// returned). Ticking FILE TRANSFER or SETTINGS for an unsigned device
// (`signed_build` false) doesn't: `*asked` gets that bit, for the caller to
// ask with net_caps_ui_unsigned (and tick it only on GRANT ANYWAY).
// `shown` (0: `choices`): every one drawn; those outside `choices` greyed,
// with `greyed_help` as their tooltip (why they can't be ticked: TOOLS >
// DEVICES shows all four, Andrés 2026-12-17: "no se ven todos los
// settings posibles").
bool net_caps_ui_checkboxes(const char* id, const Localization* strings, NetCaps choices, bool signed_build,
                            NetCaps* value, NetCaps* asked, NetCaps shown = 0, const char* greyed_help = nullptr, uint32_t per_row = 2);

// What it asks, for `cap` on the device `name` (the window and the web page).
void net_caps_ui_unsigned_text(const Localization* strings, const char* name, NetCaps cap, char* out, size_t size);

// The red question (retro_ui_danger_palette): UNSIGNED BUILD, "<NAME> RUNS AN
// UNSIGNED BUILD.", what `cap` allows, ONLY GRANT THIS PERMISSION TO PEOPLE
// YOU TRUST; GRANT ANYWAY / CANCEL. Call every frame while `ask->cap` isn't
// 0; it returns the bit on GRANT ANYWAY (and clears the ask on either answer).
struct NetCapsUnsignedAsk
{
    NetCaps     cap = 0;    // 0: nothing asked
    std::string name;       // the device's
    uint32_t    target = 0; // the caller's own note (whose ticks: a request, a card...)
    uint8_t     key[NET_KEY_SIZE] = {};   // the caller's own note (the device, by key)
};
NetCaps net_caps_ui_unsigned(NetCapsUnsignedAsk* ask, const Localization* strings);

// The lights of STATUS and of the devices' cards (0xAARRGGBB): our own, the
// same in every theme, as the settings' markers.
constexpr uint32_t NET_LIGHT_GOOD = 0xFF50D060u;   // green: ready, connected, online
constexpr uint32_t NET_LIGHT_WAIT = 0xFFE0B040u;   // amber: connecting, or ready with a doubt
constexpr uint32_t NET_LIGHT_BAD  = 0xFFE05050u;   // red: the beacon doesn't answer
constexpr uint32_t NET_LIGHT_OFF  = 0xFF707070u;   // grey: off, offline
// A paired device's (`online`: NetWindowDevice's): green when it can be reached, connected or not; 0 (none) when it can't.
uint32_t net_caps_ui_device_light(bool connected, int32_t online);
// One of them, a square in a line `height` tall; the next item goes on the same line.
void net_caps_ui_light(uint32_t argb, float height);

// A question answered YES or NO, NO picked: a stray ACCEPT changes nothing.
RetroUiAnswer net_caps_ui_question(const Localization* strings, const char* id, const char* title, const char* text,
                                   bool asking);
