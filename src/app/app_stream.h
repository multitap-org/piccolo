#pragma once

// Remote play: which console each connected device sees and plays, who joins
// where, its frames and sound, and what it asks for. Its state is in AppRemote
// (app_net_remote.h). (app_stream.cpp; a function with no comment here has it
// at its definition.)

#include <cstdint>

#include "net_access.h"

struct App;

// Every loop: who plays and who watches from another device (AppRemote::people).
void net_follow_people(App* app);
void net_follow_stream_tuning(App* app);
void net_stream_message(App* app, const NetAccessEvent* event, const char* device);
void net_follow_join(App* app);
// A device silent for NET_SESSION_SILENT_MS (multitap-net's net_timing.h;
// Andrés, 2026-12-17) keeps its session, pads and ports up to
// NET_SESSION_HOLD_MS; meanwhile its pads give neutral input. Each frame,
// under the service's lock.
void net_follow_silence(App* app);
void net_follow_stream_sources(App* app);
// Each loop, after this machine's own cursors: a device's finger or mouse on
// the picture it is streamed is the cursor of the port its pad plays on (the
// DS's touch screen), on the console that port plays. One with no port moves
// nothing.
void net_apply_pointers(App* app);
// Each streaming device's ▶ GBA N: the console it may start on its port (console_offer).
void net_follow_console_offers(App* app);
void net_stream_frame(App* app);
