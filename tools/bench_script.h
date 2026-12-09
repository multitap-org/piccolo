#pragma once

// piccolo_bench's input script (tools/bench.cpp, docs/bench.md): what each
// console's pads do frame by frame, what happens between frames (a state
// loaded, a picture's hash checked) and which frames are measured. Plain
// text, one command a line (or several split by ';'), '#' starts a comment:
//
//   wait 300                 # 300 frames with the pads as they are
//   press start              # START held 6 frames, then let go (6 frames pass)
//   press a b 20             # A and B held 20 frames
//   hold right y             # held from now on (no frames pass)
//   release y                # let go (release all: everything)
//   analog left 0 -32767     # a stick (left / right), x y in -32768..32767
//   port 2                   # the commands above now play the console's port 2
//   console 2                # ...and the second console's (link cable)
//   repeat 10                # the lines up to `end`, 10 times
//     press a
//     wait 30
//   end
//   bench 3600 level1        # measure the next 3600 frames as "level1"
//   load-state boss.state    # between frames: the core's raw savestate
//   save-state here.state
//   reset
//   option gambatte_gb_colorization auto
//   hash title               # the picture's hash, kept in the report
//   hash-ram title           # the game's work RAM's hash (RETRO_MEMORY_SYSTEM_RAM)
//   expect-hash 9a3f...      # fail (exit 3) if the picture's hash differs
//   screenshot shot.png
//
// The script is compiled once into a timeline (no core needed): the pad
// changes and the between-frame actions by frame, and the measured stretches.
// Each console then plays it on its own thread, in lockstep when linked.
// Pure: no SDL, no host.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t BENCH_CONSOLES = 2;      // the game and the linked one
constexpr uint32_t BENCH_PORTS = 4;
constexpr uint32_t BENCH_PRESS_FRAMES = 6;  // `press` with no frame count
constexpr uint64_t BENCH_FRAMES_MAX = 100000000ull;   // ~19 days at 60 fps: a typo guard
constexpr uint32_t BENCH_REPEAT_DEPTH = 8;

enum class BenchActionKind : uint8_t
{
    load_state,    // text: the file
    save_state,    // text: the file
    reset,
    option,        // text: key, value: its value
    hash,          // text: a label (may be empty)
    hash_ram,      // text: a label (may be empty)
    expect_hash,   // number: the hash expected
    screenshot,    // text: the PNG file
};

// Something done to one console between frames: before frame `frame` runs
// (after `frame` frames ran). An action at the timeline's end runs after the
// last frame.
struct BenchAction
{
    uint64_t        frame = 0;
    uint32_t        console = 0;
    BenchActionKind kind = BenchActionKind::reset;
    std::string     text;
    std::string     value;
    uint64_t        number = 0;
    uint32_t        line = 0;   // the script's line, for messages
};

// A pad's whole state from `frame` on (until the next change of that pad).
struct BenchPadChange
{
    uint64_t frame = 0;
    uint32_t port = 0;
    uint16_t buttons = 0;          // bit N = RETRO_DEVICE_ID_JOYPAD_N
    int16_t  analog[2][2] = {};    // [left / right stick][x / y]
};

// A measured stretch: frames [start, start + frames).
struct BenchSegment
{
    std::string name;
    uint64_t    start = 0;
    uint64_t    frames = 0;
};

struct BenchScript
{
    uint64_t frames = 0;                                 // the timeline's length
    std::vector<BenchPadChange> pads[BENCH_CONSOLES];    // per console, in frame order
    std::vector<BenchAction>    actions;                 // in frame order (then script order)
    std::vector<BenchSegment>   segments;                // in frame order, never overlapping
    uint32_t consoles = 1;                               // 2 once a command addresses the second
};

// Compiles `text` into `script` (which it clears). False with `*error` (its
// line and why) on a bad command. A script with no `bench` measures nothing;
// the tool then measures the whole run (bench.cpp).
bool bench_script_parse(const std::string& text, BenchScript* script, std::string* error);

// A button's bit by its name ("a", "start", "l2"; any case), or false.
bool bench_button_bit(const std::string& name, uint16_t* bit);

// Plays a console's pads along the timeline: call with frame 0, 1, 2... in
// order; `buttons` / `analog` hold every port's state at that frame.
struct BenchPadCursor
{
    size_t   next = 0;
    uint16_t buttons[BENCH_PORTS] = {};
    int16_t  analog[BENCH_PORTS][2][2] = {};
};

void bench_pad_cursor_advance(BenchPadCursor* cursor, const std::vector<BenchPadChange>* changes, uint64_t frame);
