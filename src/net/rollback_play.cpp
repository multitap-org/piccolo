#include "rollback_play.h"

#include <chrono>
#include <cstring>

#include "host_log.h"
#include "state_delta.h"

constexpr uint32_t MAX_DEPTH = 8;            // frames guessed at most: 133 ms at 60 Hz
constexpr uint32_t MAX_DELAY = 10;           // frames our own pad waits at most
constexpr uint32_t CHUNKS_PER_UPDATE = 4;    // of the state, at most (the window is NET_ROLLBACK_WINDOW)
constexpr uint32_t TUNE_FRAMES = 60;         // frames between two looks at the delay and the depth
constexpr uint32_t FIRST_TUNE_FRAME = 20;
constexpr uint32_t SETUP_CHECK_UPDATES = 30; // loops between two looks at the options and ports
constexpr uint64_t RESYNC_MS = 60 * 1000;    // drifts (or a core's failures) further apart than this are each the first
constexpr uint64_t ANSWER_MS = 30 * 1000;    // for the other side to load the state, or to send it
constexpr uint64_t SEARCHING_EVERY_MS = 3000; // between two words to a guest whose game is looked for
constexpr uint64_t INPUTS_EVERY_MS = 15;     // between two inputs packets while no frame runs
constexpr uint32_t MAX_PING_MS = 10 * 1000;
constexpr size_t   HOST_INBOX = 256 * 1024;  // a guest only sends small messages
constexpr size_t   GUEST_INBOX = NET_ROLLBACK_MAX_STATE + HOST_INBOX;

static_assert(ROLLBACK_MAX_PLAYERS == NET_ROLLBACK_MAX_PLAYERS, "the engine and the messages agree on the players");

// ---------------------------------------------------------------------------
// The network thread: packets into the inbox
// ---------------------------------------------------------------------------

static void sink_deliver(void* user, uint16_t from, const uint8_t* data, size_t size)
{
    RollbackPlay* play = static_cast<RollbackPlay*>(user);
    // The other player only: the host for a guest, seat 1 for the host.
    if (from != (play->is_host ? 1 : NET_GUEST_NETPLAY_HOST))
    {
        return;
    }
    play->lock.lock();
    size_t limit = play->is_host ? HOST_INBOX : GUEST_INBOX;
    if (play->inbox.size() + 4 + size > limit)
    {
        play->inbox_full = true;
    }
    else
    {
        uint32_t length = static_cast<uint32_t>(size);
        const uint8_t* length_bytes = reinterpret_cast<const uint8_t*>(&length);
        play->inbox.insert(play->inbox.end(), length_bytes, length_bytes + 4);
        play->inbox.insert(play->inbox.end(), data, data + size);
    }
    play->lock.unlock();
}

static void sink_peer(void* user, uint16_t seat, bool on)
{
    RollbackPlay* play = static_cast<RollbackPlay*>(user);
    if (seat != (play->is_host ? 1 : NET_GUEST_NETPLAY_HOST))
    {
        return;
    }
    play->lock.lock();
    // Off then on in one poll is a change too: what was there is another's.
    play->peer_changed = true;
    play->peer_on = on;
    play->inbox.clear();
    play->lock.unlock();
}

// ---------------------------------------------------------------------------
// Sending
// ---------------------------------------------------------------------------

static uint16_t other_seat(const RollbackPlay* play)
{
    return play->is_host ? 1 : NET_GUEST_NETPLAY_HOST;
}

static uint32_t own_player(const RollbackPlay* play)
{
    return play->is_host ? 0 : 1;
}

static uint32_t other_player(const RollbackPlay* play)
{
    return play->is_host ? 1 : 0;
}

static bool send_packet(RollbackPlay* play, size_t size)
{
    return size > 0 && net_link_pipe_send(play->pipe, other_seat(play), play->packet.data(), size);
}

static void send_end(RollbackPlay* play, NetRollbackEnd reason)
{
    send_packet(play, net_rollback_write_end(play->packet.data(), play->packet.size(), reason));
}

// Our pads the other side hasn't acknowledged, and what we have of its own.
static void send_inputs(RollbackPlay* play, uint64_t now_ms)
{
    NetRollbackInputs inputs;
    uint32_t own = own_player(play);
    inputs.epoch = play->epoch;
    inputs.player = static_cast<uint8_t>(own);
    inputs.frame = play->engine.frame;
    inputs.advantage = static_cast<int16_t>(play->sync.local_advantage);
    inputs.depth = static_cast<uint8_t>(play->info.depth);
    inputs.clock_ms = static_cast<uint32_t>(now_ms);
    if (play->clock_heard != 0)
    {
        uint64_t held = now_ms - play->clock_heard_ms;
        inputs.echo_ms = held <= UINT16_MAX ? play->clock_heard : 0;
        inputs.echo_held_ms = static_cast<uint16_t>(held);
    }
    inputs.players = 2;
    inputs.acks[0] = play->engine.confirmed_until[0];
    inputs.acks[1] = play->engine.confirmed_until[1];
    inputs.first = play->acked;
    RollbackInput input;
    while (inputs.count < NET_ROLLBACK_MAX_INPUTS &&
           libretro_rollback_input(&play->engine, own, inputs.first + inputs.count, &input))
    {
        NetRollbackInput* out = &inputs.inputs[inputs.count];
        out->buttons = input.buttons;
        std::memcpy(out->analog, input.analog, sizeof(out->analog));
        out->events = input.events;
        inputs.count++;
    }
    size_t size = net_rollback_write_inputs(play->packet.data(), play->packet.size(), &inputs);
    if (size > 0)
    {
        net_link_pipe_send_fast(play->pipe, other_seat(play), play->packet.data(), size);
    }
    play->sent_ms = now_ms;
    play->sent_frame = play->engine.frame;
}

// Guest: our game, and that we wait for the host's state.
static void send_ready(RollbackPlay* play)
{
    NetRollbackReady ready;
    ready.game = play->game;
    send_packet(play, net_rollback_write_ready(play->packet.data(), play->packet.size(), &ready));
}

// ---------------------------------------------------------------------------
// The core's options and ports
// ---------------------------------------------------------------------------

static void options_read(const LibretroHost* core, std::vector<NetRollbackOption>* out)
{
    out->clear();
    for (size_t i = 0; i < core->options.options.size(); i++)
    {
        const LibretroOption* option = &core->options.options[i];
        NetRollbackOption one;
        one.key = option->key;
        one.value = option->values[option->current_index];
        out->push_back(one);
    }
}

// A number that changes with any option's value or any port's device.
static uint64_t setup_hash(const LibretroHost* core)
{
    uint64_t hash = libretro_rollback_hash(reinterpret_cast<const uint8_t*>(core->port_devices), sizeof(core->port_devices));
    for (size_t i = 0; i < core->options.options.size(); i++)
    {
        hash = hash * 1099511628211ull + core->options.options[i].current_index + 1;
    }
    return hash;
}

static void setup_read(const LibretroHost* core, NetRollbackSetup* setup)
{
    setup->port_count = LIBRETRO_MAX_PORTS < NET_ROLLBACK_MAX_PORTS ? LIBRETRO_MAX_PORTS : NET_ROLLBACK_MAX_PORTS;
    for (uint32_t port = 0; port < setup->port_count; port++)
    {
        setup->port_devices[port] = core->port_devices[port];
    }
    options_read(core, &setup->options);
}

static void port_set(LibretroHost* core, uint32_t port, unsigned device)
{
    if (core->port_devices[port] != device)
    {
        libretro_host_set_port_device(core, port, device);
    }
}

// The other side's options and ports into the core that stands for it: ours, or
// in LINK CABLE its own console's. A value the core doesn't have is skipped
// (logged there): the desync check says if it mattered.
static void setup_apply(RollbackPlay* play, LibretroHost* core, const NetRollbackSetup* setup)
{
    uint64_t before = setup_hash(core);
    for (size_t i = 0; i < setup->options.size(); i++)
    {
        libretro_options_set(&core->options, setup->options[i].key.c_str(), setup->options[i].value.c_str());
    }
    for (uint32_t port = 0; port < setup->port_count && port < LIBRETRO_MAX_PORTS; port++)
    {
        port_set(core, port, setup->port_devices[port]);
    }
    if (setup_hash(core) != before)
    {
        // The core reads its options as a frame starts: that frame is run
        // here, unseen, and not after the state is loaded, where the host's
        // core reads nothing new. (The other player's console runs inside
        // ours.)
        libretro_host_set_hidden(play->core, true);
        libretro_host_run_frame(play->core);
        libretro_host_set_hidden(play->core, false);
    }
}

static bool send_setup(RollbackPlay* play)
{
    NetRollbackSetup setup;
    setup_read(play->core, &setup);
    play->setup_hash = setup_hash(play->core);
    return send_packet(play, net_rollback_write_setup(play->packet.data(), play->packet.size(), &setup));
}

// ---------------------------------------------------------------------------
// A round
// ---------------------------------------------------------------------------

static void go(RollbackPlay* play, RollbackPlayStep step, uint64_t now_ms)
{
    play->step = step;
    play->step_ms = now_ms;
    if (step != RollbackPlayStep::sending && step != RollbackPlayStep::receiving)
    {
        play->info.percent = 0;
    }
}

static void engine_destroy(RollbackPlay* play)
{
    if (play->engine_made)
    {
        libretro_rollback_destroy(&play->engine);
        play->engine_made = false;
    }
}

// snes9x's games' logic can need the picture (Donkey Kong Country's sprites):
// its replays are drawn and dropped.
static bool replay_needs_video(const LibretroHost* core)
{
    const char* name = core->system_info.library_name;
    return name != nullptr && std::strncmp(name, "Snes9x", 6) == 0;
}

// The engine at the state the core is in, as frame 0. Made anew each round: the
// options may have changed the state's size.
static bool engine_start(RollbackPlay* play)
{
    engine_destroy(play);
    RollbackConfig config;
    config.players = 2;
    config.depth = play->delay_mode ? 0 : MAX_DEPTH;
    config.hash_every = NET_ROLLBACK_HASH_EVERY;
    config.replay_video = !play->cable && replay_needs_video(play->core);
    RollbackGame linked = libretro_link_pair_game(&play->console.pair);
    if (play->cable ? !libretro_rollback_create_game(&play->engine, &linked, &config)
                    : !libretro_rollback_create(&play->engine, play->core, &config))
    {
        return false;
    }
    play->engine_made = true;
    play->failed = false;
    play->info.depth = config.depth;
    play->sync = RollbackSync{};
    play->acked = 0;
    play->heard_frame = 0;
    play->other_depth = static_cast<uint8_t>(config.depth);
    play->sent_ms = 0;
    play->sent_frame = 0;
    play->tuned_frame = 0;
    std::memset(play->hash_there, 0, sizeof(play->hash_there));
    return true;
}

// The other player's console goes, and ours plays on alone: from where it is,
// or from before the cable when no round was played.
static void cable_out(RollbackPlay* play)
{
    if (!play->cable)
    {
        return;
    }
    cable_console_stop(&play->console);
    if (!play->own_state.empty() && play->core->game_loaded)
    {
        libretro_rollback_load_snapshot(play->core, play->own_state.data(), play->own_state.size());
    }
    std::vector<uint8_t>().swap(play->own_state);
}

// The game goes on alone on the host; a guest's is over.
static void round_over(RollbackPlay* play, NetRollbackEnd reason, uint64_t now_ms)
{
    engine_destroy(play);
    cable_out(play);
    std::vector<uint8_t>().swap(play->packed);
    play->receive = NetRollbackReceive{};
    play->end = reason;
    play->host_paused = false;
    play->reset_asked = false;
    play->clock_heard = 0;
    play->ping_ms = 0.0;
    play->failed_ms = 0;
    play->info = RollbackPlayInfo{};
    go(play, play->is_host ? RollbackPlayStep::alone : RollbackPlayStep::ended, now_ms);
    host_log(LogLevel::info, "Rollback: over (%d)", static_cast<int>(reason));
}

// Ours to end: the other side is told.
static void round_end(RollbackPlay* play, NetRollbackEnd reason, uint64_t now_ms)
{
    send_end(play, reason);
    round_over(play, reason, now_ms);
}

// What goes to the other side, packed as the difference to nothing (mostly
// zeros in most states). False if it is more than the messages carry.
static bool pack_state(RollbackPlay* play, const std::vector<uint8_t>* state)
{
    if (state->empty() || state->size() > NET_ROLLBACK_MAX_STATE)
    {
        return false;
    }
    std::vector<uint8_t> zeros(state->size(), 0);
    play->packed.resize(state_delta_max_size(state->size()));
    play->packed.resize(state_delta_encode(zeros.data(), state->data(), state->size(), play->packed.data()));
    play->packed_sent = 0;
    play->packed_got = 0;
    play->state_size = static_cast<uint32_t>(state->size());
    return play->packed.size() <= NET_ROLLBACK_MAX_STATE;
}

// The game as it is, for the other side to go on from: one console, or the two.
static bool take_snapshot(RollbackPlay* play, std::vector<uint8_t>* state)
{
    return play->cable ? libretro_link_pair_snapshot(&play->console.pair, state) : libretro_rollback_snapshot(play->core, state);
}

static bool load_snapshot(RollbackPlay* play, const std::vector<uint8_t>* state)
{
    if (!play->cable)
    {
        return libretro_rollback_load_snapshot(play->core, state->data(), state->size());
    }
    // An option of our own may have changed a moment ago, and the core reads it
    // as a frame starts: one more unseen, as in setup_apply.
    libretro_host_set_hidden(play->core, true);
    bool ran = libretro_host_run_frame(play->core);
    libretro_host_set_hidden(play->core, false);
    return ran && libretro_link_pair_load_snapshot(&play->console.pair, state->data(), state->size());
}

// Host: its game as it stands goes to the guest, and both start from it.
static void round_begin(RollbackPlay* play, uint64_t now_ms)
{
    if (play->engine_made)
    {
        libretro_rollback_correct(&play->engine);   // (nothing half guessed in what is sent)
    }
    play->epoch++;
    std::vector<uint8_t> state;
    if (!send_setup(play) || !take_snapshot(play, &state) || !pack_state(play, &state))
    {
        host_log(LogLevel::error, "Rollback: the game's state can't be sent (%zu bytes)", state.size());
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }

    NetRollbackStart start;
    start.epoch = play->epoch;
    start.players = 2;
    start.player = 1;
    start.delay_mode = play->delay_mode;
    start.state_size = play->state_size;
    start.packed_size = static_cast<uint32_t>(play->packed.size());
    if (!engine_start(play) ||
        !send_packet(play, net_rollback_write_start(play->packet.data(), play->packet.size(), &start)))
    {
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }
    go(play, RollbackPlayStep::sending, now_ms);
    host_log(LogLevel::info, "Rollback: round %u, a state of %zu bytes (%zu packed) to the guest%s", play->epoch,
             state.size(), play->packed.size(), play->delay_mode ? ", in delay mode" : "");
}

static void send_chunks(RollbackPlay* play)
{
    for (uint32_t i = 0; i < CHUNKS_PER_UPDATE && play->packed_sent < play->packed.size() &&
                         play->packed_sent - play->packed_got < NET_ROLLBACK_WINDOW; i++)
    {
        size_t left = play->packed.size() - play->packed_sent;
        size_t count = left < NET_ROLLBACK_CHUNK ? left : NET_ROLLBACK_CHUNK;
        size_t size = net_rollback_write_chunk(play->packet.data(), play->packet.size(), play->epoch,
                                               static_cast<uint32_t>(play->packed_sent),
                                               play->packed.data() + play->packed_sent, count);
        if (!send_packet(play, size))
        {
            return;   // the outbox is full: again next loop
        }
        play->packed_sent += count;
    }
    if (!play->packed.empty())
    {
        play->info.percent = static_cast<uint32_t>(play->packed_got * 100 / play->packed.size());
    }
}

// What came is whole: unpacked, and nothing is arriving any more.
static bool unpack_state(RollbackPlay* play, std::vector<uint8_t>* state)
{
    state->assign(play->state_size, 0);
    bool whole = state_delta_apply(state->data(), state->size(), play->receive.packed.data(), play->receive.packed.size());
    play->receive = NetRollbackReceive{};
    return whole;
}

// Guest: the state is whole. Into the core, and it plays.
static void state_arrived(RollbackPlay* play, uint64_t now_ms)
{
    std::vector<uint8_t> state;
    bool loaded = unpack_state(play, &state) && load_snapshot(play, &state) && engine_start(play);
    if (!loaded)
    {
        host_log(LogLevel::error, "Rollback: the host's state doesn't load here");
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }
    send_packet(play, net_rollback_write_loaded(play->packet.data(), play->packet.size(), play->epoch));
    std::vector<uint8_t>().swap(play->own_state);   // (there is no going back now)
    go(play, RollbackPlayStep::playing, now_ms);
    host_log(LogLevel::info, "Rollback: round %u, playing from the host's state (%zu bytes)", play->epoch, state.size());
}

// ---------------------------------------------------------------------------
// LINK CABLE's start
// ---------------------------------------------------------------------------

// The other player's console beside ours, which goes on some frames and is
// loaded again after. False: it was told, and it is over.
static bool cable_in(RollbackPlay* play, uint64_t now_ms)
{
    if (play->console.running)
    {
        return true;
    }
    if (cable_console_start(&play->console, play->session, play->core, own_player(play)))
    {
        return true;
    }
    round_end(play, NetRollbackEnd::cable_failed, now_ms);
    return false;
}

// Guest: the host has our game. Our console stands from here, and goes to it
// with how its core is set.
static void console_leaves(RollbackPlay* play, uint64_t now_ms)
{
    play->epoch = 0;
    if (!libretro_rollback_snapshot(play->core, &play->own_state) || !pack_state(play, &play->own_state) || !send_setup(play) ||
        !send_packet(play, net_rollback_write_console(play->packet.data(), play->packet.size(), play->state_size,
                                                      static_cast<uint32_t>(play->packed.size()))))
    {
        host_log(LogLevel::error, "Link cable: this console can't be sent (%zu bytes)", play->own_state.size());
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }
    go(play, RollbackPlayStep::sending, now_ms);
    host_log(LogLevel::info, "Link cable: this console to the host, %zu bytes (%zu packed)", play->own_state.size(),
             play->packed.size());
}

// Host: the guest's console is whole. The two are joined here, each from its own
// player's state, and what they are goes to the guest as any round's state.
static void console_arrived(RollbackPlay* play, uint64_t now_ms)
{
    std::vector<uint8_t> theirs;
    if (!unpack_state(play, &theirs) || !libretro_rollback_snapshot(play->core, &play->own_state))
    {
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }
    if (!cable_in(play, now_ms))
    {
        return;
    }
    // Each player's state was saved with no cable, as this one's were.
    if (!libretro_rollback_load_snapshot_linked(play->core, play->own_state.data(), play->own_state.size()) ||
        !libretro_rollback_load_snapshot_linked(play->console.host, theirs.data(), theirs.size()) ||
        !libretro_link_pair_start(&play->console.pair))
    {
        host_log(LogLevel::error, "Link cable: the two consoles can't go on from their players' states");
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }
    host_log(LogLevel::info, "Link cable: the two consoles are joined");
    round_begin(play, now_ms);
}

static void on_console(RollbackPlay* play, const uint8_t* data, size_t size, uint64_t now_ms)
{
    NetRollbackStart start;
    if (!net_rollback_read_console(data, size, &start))
    {
        return;
    }
    play->epoch = start.epoch;
    play->state_size = start.state_size;
    net_rollback_receive_begin(&play->receive, &start);
    play->step_ms = now_ms;
}

// How the other player's core is set. Before its console is there, it is how it
// will start; the host's first one also says that it has our game.
static void on_cable_setup(RollbackPlay* play, const NetRollbackSetup* setup, uint64_t now_ms)
{
    play->console.setup = *setup;
    if (play->console.running)
    {
        setup_apply(play, play->console.host, setup);
        if (play->is_host && (play->step == RollbackPlayStep::playing || play->step == RollbackPlayStep::sending))
        {
            host_log(LogLevel::info, "Link cable: the guest changed its options or ports, or its core failed: a new round");
            round_begin(play, now_ms);
        }
    }
    else if (!play->is_host && play->step == RollbackPlayStep::waiting)
    {
        console_leaves(play, now_ms);
    }
}

const NetGuestGame* rollback_play_wanted_game(const RollbackPlay* play)
{
    return play->step == RollbackPlayStep::finding ? &play->wanted : nullptr;
}

void rollback_play_game_found(RollbackPlay* play, const char* path, uint64_t now_ms)
{
    if (play->step != RollbackPlayStep::finding)
    {
        return;
    }
    play->console.game_path = path;
    if (!send_setup(play))
    {
        round_end(play, NetRollbackEnd::state_refused, now_ms);
        return;
    }
    go(play, RollbackPlayStep::taking, now_ms);
}

void rollback_play_game_missing(RollbackPlay* play, uint64_t now_ms)
{
    if (play->step == RollbackPlayStep::finding)
    {
        host_log(LogLevel::warning, "Link cable: the guest's game isn't on this device");
        round_end(play, NetRollbackEnd::game_missing, now_ms);
    }
}

static void tell_searching(RollbackPlay* play, uint64_t now_ms)
{
    if (play->step == RollbackPlayStep::finding && now_ms - play->searching_ms >= SEARCHING_EVERY_MS)
    {
        play->searching_ms = now_ms;
        send_packet(play, net_rollback_write_event(play->packet.data(), play->packet.size(), NetRollbackEvent::searching));
    }
}

// ---------------------------------------------------------------------------
// The desync check
// ---------------------------------------------------------------------------

static void hash_put(RollbackPlay* play, uint32_t side, uint32_t frame, uint64_t hash)
{
    uint32_t slot = frame / NET_ROLLBACK_HASH_EVERY % ROLLBACK_PLAY_HASHES;
    play->hash_frames[side][slot] = frame;
    play->hashes[side][slot] = hash;
    play->hash_there[side][slot] = true;
}

// The first frame the two games differ at, or false.
static bool hash_differs(const RollbackPlay* play, uint32_t* frame)
{
    for (uint32_t slot = 0; slot < ROLLBACK_PLAY_HASHES; slot++)
    {
        if (play->hash_there[0][slot] && play->hash_there[1][slot] &&
            play->hash_frames[0][slot] == play->hash_frames[1][slot] && play->hashes[0][slot] != play->hashes[1][slot])
        {
            *frame = play->hash_frames[0][slot];
            return true;
        }
    }
    return false;
}

static bool lately(uint64_t last_ms, uint64_t now_ms)
{
    return last_ms != 0 && now_ms - last_ms <= RESYNC_MS;
}

// Host: the games drifted apart. Again from our state; soon after another, with
// nothing guessed; and then no more.
static void drifted(RollbackPlay* play, uint32_t frame, uint64_t now_ms)
{
    if (!lately(play->resynced_ms, now_ms))
    {
        play->drifts = 0;
    }
    play->drifts++;
    play->resynced_ms = now_ms;
    host_log(LogLevel::warning, "Rollback: the two games differ at frame %u (%u times lately)", frame, play->drifts);
    if (play->drifts > 2)
    {
        round_end(play, NetRollbackEnd::out_of_sync, now_ms);
        return;
    }
    play->delay_mode = play->delay_mode || play->drifts == 2;
    uint32_t resyncs = play->info.resyncs + 1;
    round_begin(play, now_ms);
    play->info.resyncs = resyncs;
}

// The core failed here (the engine logged why): waiting won't help. A new round's
// engine is made for the state as it is now, so that is tried once.
static void core_failed(RollbackPlay* play, uint64_t now_ms)
{
    if (lately(play->failed_ms, now_ms))
    {
        host_log(LogLevel::error, "Rollback: the core failed again, it ends");
        round_end(play, NetRollbackEnd::out_of_sync, now_ms);
        return;
    }
    play->failed_ms = now_ms;
    uint32_t resyncs = play->info.resyncs + 1;
    host_log(LogLevel::warning, "Rollback: the core failed at frame %u, a new round", play->engine.frame);
    if (play->is_host)
    {
        round_begin(play, now_ms);
    }
    else
    {
        // Each of these has the host start a round; our game stands until its state comes.
        if (play->cable)
        {
            send_setup(play);
        }
        else
        {
            send_ready(play);
        }
        go(play, RollbackPlayStep::receiving, now_ms);
    }
    play->info.resyncs = resyncs;
}

static void take_hashes(RollbackPlay* play)
{
    uint32_t frame = 0;
    uint64_t hash = 0;
    while (libretro_rollback_take_hash(&play->engine, &frame, &hash))
    {
        if (play->is_host)
        {
            hash_put(play, 0, frame, hash);
        }
        else
        {
            send_packet(play, net_rollback_write_hash(play->packet.data(), play->packet.size(), play->epoch, frame, hash));
        }
    }
}

// ---------------------------------------------------------------------------
// What arrives
// ---------------------------------------------------------------------------

static void on_ready(RollbackPlay* play, const uint8_t* data, size_t size, uint64_t now_ms)
{
    NetRollbackReady ready;
    if (!net_rollback_read_ready(data, size, &ready))
    {
        return;
    }
    if (ready.version != NET_ROLLBACK_VERSION)
    {
        host_log(LogLevel::warning, "Rollback: the guest speaks version %u of the messages, not %u", ready.version,
                 NET_ROLLBACK_VERSION);
        round_end(play, NetRollbackEnd::version, now_ms);
        return;
    }
    if (play->cable)
    {
        // Its own game: found here first. (Said again, its game started over:
        // from the beginning.)
        engine_destroy(play);
        cable_out(play);
        play->delay_mode = false;
        play->drifts = 0;
        play->resynced_ms = 0;
        play->searching_ms = now_ms;
        play->wanted = ready.game;
        go(play, RollbackPlayStep::finding, now_ms);
        return;
    }
    if (!net_guest_game_same(&ready.game, &play->game))
    {
        host_log(LogLevel::warning, "Rollback: the guest's game is another one");
        round_end(play, NetRollbackEnd::other_game, now_ms);
        return;
    }
    play->delay_mode = false;
    play->drifts = 0;
    play->resynced_ms = 0;
    round_begin(play, now_ms);
}

static void on_start(RollbackPlay* play, const uint8_t* data, size_t size, uint64_t now_ms)
{
    NetRollbackStart start;
    if (!net_rollback_read_start(data, size, &start) || start.players != 2 || start.player != 1)
    {
        host_log(LogLevel::error, "Rollback: a start this version can't play");
        round_end(play, NetRollbackEnd::version, now_ms);
        return;
    }
    if (play->epoch != 0 && play->step == RollbackPlayStep::playing)
    {
        play->info.resyncs++;
    }
    engine_destroy(play);
    if (play->cable && !cable_in(play, now_ms))
    {
        return;
    }
    std::vector<uint8_t>().swap(play->packed);   // (our console, all of it there)
    play->epoch = start.epoch;
    play->delay_mode = start.delay_mode;
    play->state_size = start.state_size;
    play->host_paused = false;   // (a paused host says it again once this round plays)
    net_rollback_receive_begin(&play->receive, &start);
    go(play, RollbackPlayStep::receiving, now_ms);
}

static void on_chunk(RollbackPlay* play, const uint8_t* data, size_t size, uint64_t now_ms)
{
    uint32_t epoch = 0;
    uint32_t offset = 0;
    const uint8_t* bytes = nullptr;
    size_t count = 0;
    if (!net_rollback_read_chunk(data, size, &epoch, &offset, &bytes, &count))
    {
        return;
    }
    NetRollbackReceived received = net_rollback_receive_chunk(&play->receive, epoch, offset, bytes, count);
    if (epoch == play->epoch && received != NetRollbackReceived::refused)
    {
        send_packet(play, net_rollback_write_got(play->packet.data(), play->packet.size(), epoch,
                                                 static_cast<uint32_t>(play->receive.received)));
        play->step_ms = now_ms;   // (still coming: the time-out is for silence)
    }
    if (received == NetRollbackReceived::done && play->is_host)
    {
        console_arrived(play, now_ms);
    }
    else if (received == NetRollbackReceived::done)
    {
        state_arrived(play, now_ms);
    }
    else if (received == NetRollbackReceived::refused)
    {
        host_log(LogLevel::error, "Rollback: the state came broken");
        round_end(play, NetRollbackEnd::state_refused, now_ms);
    }
    else if (play->receive.active && !play->receive.packed.empty())
    {
        play->info.percent = static_cast<uint32_t>(play->receive.received * 100 / play->receive.packed.size());
    }
}

static void on_inputs(RollbackPlay* play, const uint8_t* data, size_t size, uint64_t now_ms)
{
    NetRollbackInputs inputs;
    if (!net_rollback_read_inputs(data, size, &inputs) || inputs.epoch != play->epoch || inputs.players != 2 ||
        inputs.player != other_player(play) || !play->engine_made)
    {
        return;   // cut, or of another round
    }
    for (uint32_t i = 0; i < inputs.count; i++)
    {
        RollbackInput input;
        input.buttons = inputs.inputs[i].buttons;
        std::memcpy(input.analog, inputs.inputs[i].analog, sizeof(input.analog));
        // RESET is the host's: a guest's is dropped here, and it never sends
        // one. With a cable each player has a console to reset.
        bool resets = play->cable || !play->is_host;
        input.events = resets ? static_cast<uint8_t>(inputs.inputs[i].events & ROLLBACK_EVENT_RESET) : 0;
        if (!libretro_rollback_add_input(&play->engine, other_player(play), inputs.first + i, &input))
        {
            break;   // too far ahead: it comes again
        }
    }
    uint32_t own = own_player(play);
    if (inputs.acks[own] > play->acked && inputs.acks[own] <= play->engine.confirmed_until[own])
    {
        play->acked = inputs.acks[own];
    }
    if (inputs.frame < play->heard_frame)
    {
        return;   // overtaken by a later one: its times are old
    }
    play->heard_frame = inputs.frame;
    play->other_depth = inputs.depth;
    libretro_rollback_sync_heard(&play->sync, play->engine.frame, inputs.frame, inputs.advantage);
    play->clock_heard = inputs.clock_ms;
    play->clock_heard_ms = now_ms;
    uint32_t trip = static_cast<uint32_t>(now_ms) - inputs.echo_ms - inputs.echo_held_ms;
    if (inputs.echo_ms != 0 && trip <= MAX_PING_MS)
    {
        double ping = trip > 0 ? static_cast<double>(trip) : 0.5;
        play->ping_ms = play->ping_ms > 0.0 ? play->ping_ms + (ping - play->ping_ms) / 16.0 : ping;
        play->info.ping_ms = static_cast<uint32_t>(play->ping_ms + 0.5);
    }
}

static void take_packet(RollbackPlay* play, const uint8_t* data, size_t size, uint64_t now_ms)
{
    uint32_t epoch = 0;
    uint32_t frame = 0;
    uint64_t hash = 0;
    NetRollbackEvent event = NetRollbackEvent::resume;
    NetRollbackEnd reason = NetRollbackEnd::left;
    bool ended = play->step == RollbackPlayStep::ended;
    switch (net_rollback_kind(data, size))
    {
    case NetRollbackMessage::inputs:
        on_inputs(play, data, size, now_ms);
        break;
    case NetRollbackMessage::ready:
        if (play->is_host)
        {
            on_ready(play, data, size, now_ms);
        }
        break;
    case NetRollbackMessage::setup:
    {
        NetRollbackSetup setup;
        if (ended || (play->is_host && !play->cable) || !net_rollback_read_setup(data, size, &setup))
        {
            break;
        }
        if (play->cable)
        {
            on_cable_setup(play, &setup, now_ms);
        }
        else
        {
            setup_apply(play, play->core, &setup);
        }
        break;
    }
    case NetRollbackMessage::start:
        if (!play->is_host && !ended)
        {
            on_start(play, data, size, now_ms);
        }
        break;
    case NetRollbackMessage::console:
        if (play->is_host && play->step == RollbackPlayStep::taking)
        {
            on_console(play, data, size, now_ms);
        }
        break;
    case NetRollbackMessage::chunk:
        if (play->is_host ? play->step == RollbackPlayStep::taking : !ended)
        {
            on_chunk(play, data, size, now_ms);
        }
        break;
    case NetRollbackMessage::got:
        if (play->step == RollbackPlayStep::sending && net_rollback_read_got(data, size, &epoch, &frame) &&
            epoch == play->epoch && frame <= play->packed_sent && frame > play->packed_got)
        {
            play->packed_got = frame;   // (bytes)
            play->step_ms = now_ms;
        }
        break;
    case NetRollbackMessage::loaded:
        if (play->is_host && play->step == RollbackPlayStep::sending && net_rollback_read_loaded(data, size, &epoch) &&
            epoch == play->epoch)
        {
            std::vector<uint8_t>().swap(play->packed);
            std::vector<uint8_t>().swap(play->own_state);
            go(play, RollbackPlayStep::playing, now_ms);
            host_log(LogLevel::info, "Rollback: round %u, the guest plays", play->epoch);
        }
        break;
    case NetRollbackMessage::hash:
        if (play->is_host && play->step == RollbackPlayStep::playing &&
            net_rollback_read_hash(data, size, &epoch, &frame, &hash) && epoch == play->epoch)
        {
            hash_put(play, 1, frame, hash);
        }
        break;
    case NetRollbackMessage::event:
        if (play->is_host || !net_rollback_read_event(data, size, &event))
        {
            break;
        }
        if (event == NetRollbackEvent::searching)
        {
            play->step_ms = play->step == RollbackPlayStep::waiting ? now_ms : play->step_ms;   // (it does answer)
            break;
        }
        play->host_paused = event == NetRollbackEvent::pause;
        break;
    case NetRollbackMessage::end:
        if (!ended && net_rollback_read_end(data, size, &reason))
        {
            round_over(play, reason, now_ms);
        }
        break;
    case NetRollbackMessage::none:
        break;
    }
}

static void take_inbox(RollbackPlay* play, uint64_t now_ms)
{
    play->taken.clear();
    play->lock.lock();
    play->taken.swap(play->inbox);
    bool full = play->inbox_full;
    bool changed = play->peer_changed;
    bool on = play->peer_on;
    play->inbox_full = false;
    play->peer_changed = false;
    play->lock.unlock();

    if (changed)
    {
        bool in_round = play->step != RollbackPlayStep::alone && play->step != RollbackPlayStep::ended;
        if (play->connected && in_round)
        {
            round_over(play, NetRollbackEnd::left, now_ms);
        }
        play->connected = on;
        if (on && !play->is_host && play->step == RollbackPlayStep::waiting)
        {
            send_ready(play);
            play->step_ms = now_ms;
        }
    }
    if (full)
    {
        host_log(LogLevel::error, "Rollback: more packets than this device keeps");
        round_end(play, NetRollbackEnd::no_answer, now_ms);
        return;
    }
    size_t at = 0;
    while (play->taken.size() - at >= 4)
    {
        uint32_t size = 0;
        std::memcpy(&size, play->taken.data() + at, 4);
        take_packet(play, play->taken.data() + at + 4, size, now_ms);
        at += 4 + size;
    }
}

// ---------------------------------------------------------------------------
// The delay and the depth
// ---------------------------------------------------------------------------

static uint32_t clamp(double value, uint32_t low, uint32_t high)
{
    if (value <= low)
    {
        return low;
    }
    return value >= high ? high : static_cast<uint32_t>(value);
}

// Our pad waits long enough that the other side guesses few frames of it, or
// none when either side doesn't guess. We guess as many as our core can run
// again in a frame's time.
static void tune(RollbackPlay* play)
{
    uint32_t frame = play->engine.frame;
    uint32_t since = play->tuned_frame == 0 ? FIRST_TUNE_FRAME : TUNE_FRAMES;
    if (frame - play->tuned_frame < since)
    {
        return;
    }
    play->tuned_frame = frame;
    double fps = play->core->av_info.timing.fps > 1.0 ? play->core->av_info.timing.fps : 60.0;
    double frame_ms = 1000.0 / fps;
    if (!play->delay_mode && play->frame_cost_ns > 0.0)
    {
        uint32_t depth = clamp(frame_ms * 1000000.0 / play->frame_cost_ns - 1.0, 0, MAX_DEPTH);
        // Down at once, up only when it's clearly faster.
        if ((depth < play->info.depth || depth >= play->info.depth + 2) && libretro_rollback_set_depth(&play->engine, depth))
        {
            host_log(LogLevel::info, "Rollback: up to %u frames guessed (a frame takes %.1f ms)", depth,
                     play->frame_cost_ns / 1000000.0);
            play->info.depth = depth;
        }
    }
    if (play->ping_ms > 0.0)
    {
        double trip = play->ping_ms / 2.0 / frame_ms;   // frames a pad takes to get there
        bool guessed = play->info.depth > 0 && play->other_depth > 0;
        uint32_t delay = guessed ? clamp(trip - 2.0, 1, MAX_DELAY) : clamp(trip + 2.0, 1, MAX_DELAY);
        if (delay > play->info.delay || delay + 1 < play->info.delay)
        {
            host_log(LogLevel::info, "Rollback: our pad waits %u frames (ping %.0f ms)", delay, play->ping_ms);
            play->info.delay = delay;
        }
    }
}

// ---------------------------------------------------------------------------
// The app's calls
// ---------------------------------------------------------------------------

bool rollback_play_offered(LibretroHost* core)
{
    return core != nullptr && libretro_rollback_support(core) == RollbackSupport::rollback;
}

bool rollback_play_cable_offered(LibretroLinkSession* session, LibretroHost* core)
{
    return core != nullptr && libretro_link_pair_supported(session, core);
}

static bool turn_on(RollbackPlay* play, LibretroHost* core, NetLinkPipe* pipe, const NetGuestGame* game,
                    const RollbackPlayCable* cable, bool host, uint64_t now_ms)
{
    rollback_play_off(play, NetRollbackEnd::left);
    bool offered = cable != nullptr ? rollback_play_cable_offered(cable->session, core) : rollback_play_offered(core);
    if (!offered)
    {
        host_log(LogLevel::warning, "Rollback: this core's states can't be sent");
        return false;
    }
    play->is_host = host;
    play->cable = cable != nullptr;
    play->session = play->cable ? cable->session : nullptr;
    play->console.folder = play->cable ? cable->folder : std::string();
    play->console.game_path = play->cable ? cable->host_game : std::string();
    play->core = core;
    play->pipe = pipe;
    play->game = *game;
    play->end = NetRollbackEnd::left;
    play->info = RollbackPlayInfo{};
    play->packet.resize(NET_GUEST_NETPLAY_MAX_PACKET);
    play->connected = false;
    play->epoch = 0;
    play->delay_mode = false;
    play->drifts = 0;
    play->resynced_ms = 0;
    play->failed = false;
    play->failed_ms = 0;
    play->paused = false;
    play->host_paused = false;
    play->reset_asked = false;
    play->clock_heard = 0;
    play->ping_ms = 0.0;
    play->frame_cost_ns = 0.0;
    play->lock.lock();
    play->inbox.clear();
    play->inbox_full = false;
    play->peer_on = false;
    play->peer_changed = false;
    play->lock.unlock();
    go(play, host ? RollbackPlayStep::alone : RollbackPlayStep::waiting, now_ms);
    NetLinkSink sink;
    sink.deliver = sink_deliver;
    sink.peer = sink_peer;
    sink.user = play;
    net_link_pipe_set_sink(pipe, &sink);
    return true;
}

bool rollback_play_host_on(RollbackPlay* play, LibretroHost* core, NetLinkPipe* pipe, const NetGuestGame* game,
                           const RollbackPlayCable* cable, uint64_t now_ms)
{
    return turn_on(play, core, pipe, game, cable, true, now_ms);
}

bool rollback_play_guest_on(RollbackPlay* play, LibretroHost* core, NetLinkPipe* pipe, const NetGuestGame* game,
                            const RollbackPlayCable* cable, uint64_t now_ms)
{
    if (!turn_on(play, core, pipe, game, cable, false, now_ms))
    {
        return false;
    }
    if (play->cable)
    {
        return true;   // (its game stays its own)
    }
    options_read(core, &play->own_options);
    play->own_ports.assign(core->port_devices, core->port_devices + LIBRETRO_MAX_PORTS);
    libretro_host_save_memory(core);   // our own game's, before the host's takes its place (nothing if it already did)
    core->saves_off = true;
    return true;
}

void rollback_play_off(RollbackPlay* play, NetRollbackEnd reason)
{
    if (play->step == RollbackPlayStep::off)
    {
        return;
    }
    NetLinkSink none;
    net_link_pipe_set_sink(play->pipe, &none);   // waits for a call in flight
    if (play->connected && play->step != RollbackPlayStep::alone && play->step != RollbackPlayStep::ended)
    {
        send_end(play, reason);
    }
    engine_destroy(play);
    std::vector<uint8_t>().swap(play->packed);
    play->receive = NetRollbackReceive{};
    cable_out(play);
    // (A core that shut down by itself is gone already: nothing to put back.)
    if (!play->is_host && !play->cable && play->core->game_loaded)
    {
        for (size_t i = 0; i < play->own_options.size(); i++)
        {
            libretro_options_set(&play->core->options, play->own_options[i].key.c_str(), play->own_options[i].value.c_str());
        }
        for (uint32_t port = 0; port < play->own_ports.size(); port++)
        {
            port_set(play->core, port, play->own_ports[port]);
        }
    }
    play->own_options.clear();
    play->own_ports.clear();
    play->host_paused = false;
    play->step = RollbackPlayStep::off;
    play->core = nullptr;
    play->pipe = nullptr;
    play->connected = false;
}

// Our options or ports aren't the ones the other side was told, looked at now and then.
static bool setup_changed(RollbackPlay* play)
{
    play->setup_wait = play->setup_wait > 0 ? play->setup_wait - 1 : SETUP_CHECK_UPDATES;
    return play->setup_wait == 0 && setup_hash(play->core) != play->setup_hash;
}

void rollback_play_update(RollbackPlay* play, uint64_t now_ms)
{
    if (play->step == RollbackPlayStep::off)
    {
        return;
    }
    play->now_ms = now_ms;
    take_inbox(play, now_ms);
    tell_searching(play, now_ms);
    bool sending = play->step == RollbackPlayStep::sending;
    if (sending)
    {
        send_chunks(play);
    }
    if (sending && !play->is_host && play->packed_sent == play->packed.size() && !cable_in(play, now_ms))
    {
        return;   // (the host's console started here while the host starts ours)
    }
    if ((sending || play->step == RollbackPlayStep::receiving || play->step == RollbackPlayStep::taking ||
         (play->step == RollbackPlayStep::waiting && play->connected)) &&
        now_ms - play->step_ms > ANSWER_MS)
    {
        host_log(LogLevel::warning, "Rollback: no answer in %u seconds", static_cast<uint32_t>(ANSWER_MS / 1000));
        round_end(play, NetRollbackEnd::no_answer, now_ms);
    }
    if (play->step != RollbackPlayStep::playing)
    {
        return;
    }
    if (play->failed)
    {
        core_failed(play, now_ms);
        return;
    }
    take_hashes(play);
    if (play->is_host)
    {
        uint32_t frame = 0;
        if (hash_differs(play, &frame))
        {
            drifted(play, frame, now_ms);
            return;
        }
        if (setup_changed(play))
        {
            host_log(LogLevel::info, "Rollback: the options or the ports changed, a new round");
            round_begin(play, now_ms);
            return;
        }
    }
    else if (play->cable && setup_changed(play))
    {
        send_setup(play);   // the host puts it in our console there, and starts another round
    }
    tune(play);
    if (play->engine.frame != play->sent_frame || now_ms - play->sent_ms >= INPUTS_EVERY_MS)
    {
        send_inputs(play, now_ms);
    }
}

static uint64_t clock_ns()
{
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

int32_t rollback_play_port(const RollbackPlay* play)
{
    switch (play->step)
    {
    case RollbackPlayStep::off:
    case RollbackPlayStep::alone:
    case RollbackPlayStep::ended:
        return -1;
    case RollbackPlayStep::finding:
    case RollbackPlayStep::taking:
    case RollbackPlayStep::waiting:
    case RollbackPlayStep::sending:
    case RollbackPlayStep::receiving:
    case RollbackPlayStep::playing:
        break;
    }
    return play->cable ? 0 : static_cast<int32_t>(own_player(play));
}

RollbackPlayFrame rollback_play_frame(RollbackPlay* play, const LibretroInputState* pads)
{
    switch (play->step)
    {
    case RollbackPlayStep::off:
    case RollbackPlayStep::alone:
    case RollbackPlayStep::finding:
    case RollbackPlayStep::taking:
    case RollbackPlayStep::ended:
        return RollbackPlayFrame::own;
    case RollbackPlayStep::waiting:
        return play->cable ? RollbackPlayFrame::own : RollbackPlayFrame::waited;
    case RollbackPlayStep::sending:
    case RollbackPlayStep::receiving:
        return RollbackPlayFrame::waited;
    case RollbackPlayStep::playing:
        break;
    }
    if (play->failed)
    {
        return RollbackPlayFrame::waited;   // the next update sees to it
    }
    if (libretro_rollback_sync_wait(&play->sync))
    {
        return RollbackPlayFrame::waited;   // ahead of the other side: it catches up
    }
    RollbackInput input;
    uint32_t port = static_cast<uint32_t>(rollback_play_port(play));
    input.buttons = pads->joypad_buttons[port];
    std::memcpy(input.analog, pads->analog[port], sizeof(input.analog));
    input.events = play->reset_asked ? ROLLBACK_EVENT_RESET : 0;
    if (libretro_rollback_add_local_input(&play->engine, own_player(play), &input, play->info.delay))
    {
        play->reset_asked = false;
    }
    uint64_t replayed = play->engine.stats.frames_replayed;
    uint64_t began = clock_ns();
    switch (libretro_rollback_advance(&play->engine))
    {
    case RollbackAdvance::ran:
        break;
    case RollbackAdvance::waits:
        return RollbackPlayFrame::waited;
    case RollbackAdvance::failed:
        play->failed = true;
        return RollbackPlayFrame::waited;
    }
    uint64_t ran = play->engine.stats.frames_replayed - replayed + 1;
    double cost = static_cast<double>(clock_ns() - began) / static_cast<double>(ran);
    play->frame_cost_ns = play->frame_cost_ns > 0.0 ? play->frame_cost_ns + (cost - play->frame_cost_ns) / 32.0 : cost;
    send_inputs(play, play->now_ms);   // now, not at the next loop: a whole frame sooner
    return RollbackPlayFrame::ran;
}

void rollback_play_set_paused(RollbackPlay* play, bool paused)
{
    if (!play->is_host || play->step != RollbackPlayStep::playing)
    {
        play->paused = false;   // (said again once it plays)
        return;
    }
    if (paused != play->paused)
    {
        play->paused = paused;
        send_packet(play, net_rollback_write_event(play->packet.data(), play->packet.size(),
                                                   paused ? NetRollbackEvent::pause : NetRollbackEvent::resume));
    }
}

bool rollback_play_reset(RollbackPlay* play)
{
    if ((!play->is_host && !play->cable) || play->step != RollbackPlayStep::playing)
    {
        return false;
    }
    play->reset_asked = true;
    return true;
}

bool rollback_play_tied(const RollbackPlay* play)
{
    switch (play->step)
    {
    case RollbackPlayStep::off:
    case RollbackPlayStep::alone:
    case RollbackPlayStep::finding:
    case RollbackPlayStep::taking:
    case RollbackPlayStep::ended:
        return false;
    case RollbackPlayStep::waiting:
        return !play->cable;
    case RollbackPlayStep::sending:
    case RollbackPlayStep::receiving:
    case RollbackPlayStep::playing:
        break;
    }
    return true;
}
