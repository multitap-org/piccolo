// piccolo_bench: instrumented runs of a core and game with no window, for
// benchmarks and regression tests. An input script
// (bench_script.h) takes the game where it should be, then measures stretches
// of frames: frame times, speed, CPU, what each frontend feature costs.
//
//   piccolo_bench [options] <core> <game or zip>
//
//   --script FILE      the input script ("-" = stdin)
//   -e "COMMANDS"      script commands on the command line (';' between them),
//                      after the file's; repeatable
//   --json FILE        the report as JSON ("-" = stdout, the table goes to stderr)
//   --run-ahead N      piccolo's RUN-AHEAD (cores with Multitap's run-ahead only)
//   --rewind MODE      off | auto | scrub | snapshots (default off)
//   --matrix           one run per configuration: baseline, each feature on
//                      its own, all of them; the core reloaded for each
//   --matrix-run-ahead N   the run-ahead the matrix tries (default 1)
//   --link             two consoles joined by the link cable (the script's
//                      `console 2` plays the second)
//   --paced            run at the core's speed (sleeping), not as fast as it goes
//   --option KEY=VALUE a core option, before the game starts; repeatable
//   --system DIR       the core's system folder (BIOS); default the scratch folder
//   --scratch DIR      work files: a zip's game, the link copy of the core
//                      (default ./bench-scratch)
//   --quiet            only the report
//
// Exit code: 0 ran, 1 something didn't load or the core stopped, 2 usage,
// 3 an expect-hash failed.
//
// Reading the numbers:
//   - a frame's time is retro_run (+ rewind's recording when on); linked, the
//     first console's also waits for the second (the lockstep).
//   - headroom = a frame's budget minus the p99: the FRAME DELAY that fits.
//     Frame delay itself costs no CPU, so it isn't run; latency and the GPU's
//     work (shaders, present) need the real app.
//   - run-ahead is only applied by cores with Multitap's run-ahead extension
//     (libretro_extensions.h); the report says what was applied (0 = none).
//   - rewind unpaced: its worker falls behind and skips states (reported),
//     so it looks cheaper than it is. Measure it with --paced.
//   - the matrix compares each run's final work RAM with the baseline's. A
//     core with random power-on RAM (SameBoy, linked) differs on its own.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "bench_script.h"
#include "core_rewind.h"
#include "host_fs.h"
#include "host_log.h"
#include "libretro_host.h"
#include "libretro_link_session.h"
#include "measure_common.h"
#include "screenshot_writer.h"

namespace
{

// --- Options ----------------------------------------------------------------

struct BenchConfig
{
    std::string name;
    uint32_t    run_ahead = 0;
    RewindMode  rewind = RewindMode::off;
};

struct Options
{
    const char* core = nullptr;
    const char* game = nullptr;
    std::string script_text;
    const char* json_path = nullptr;
    std::string scratch = "bench-scratch";
    std::string system;
    std::vector<std::string> option_keys;     // --option KEY=VALUE
    std::vector<std::string> option_values;
    BenchConfig single = {"run", 0, RewindMode::off};
    bool     matrix = false;
    uint32_t matrix_run_ahead = 1;
    bool     link = false;
    bool     link_alone = false;   // --link-alone: the game alone in a link session, its tries of the cable logged
    bool     paced = false;
    bool     quiet = false;
};

void usage()
{
    std::fprintf(stderr,
                 "usage: piccolo_bench [--script FILE|-] [-e COMMANDS]... [--json FILE|-] [--run-ahead N]\n"
                 "                     [--rewind off|auto|scrub|snapshots] [--matrix] [--matrix-run-ahead N]\n"
                 "                     [--link | --link-alone] [--paced] [--option KEY=VALUE]... [--system DIR] [--scratch DIR]\n"
                 "                     [--quiet] <core> <game or zip>\n"
                 "the script: tools/bench_script.h\n");
}

bool read_all(const char* path, std::string* out)
{
    if (std::strcmp(path, "-") == 0)
    {
        std::ostringstream text;
        text << std::cin.rdbuf();
        *out = text.str();
        return true;
    }
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path, &data, &size))
    {
        return false;
    }
    out->assign(reinterpret_cast<const char*>(data), size);
    delete[] data;
    return true;
}

bool parse_rewind(const char* text, RewindMode* mode)
{
    if (std::strcmp(text, "off") == 0)
    {
        *mode = RewindMode::off;
    }
    else if (std::strcmp(text, "auto") == 0)
    {
        *mode = RewindMode::automatic;
    }
    else if (std::strcmp(text, "scrub") == 0)
    {
        *mode = RewindMode::scrub;
    }
    else if (std::strcmp(text, "snapshots") == 0)
    {
        *mode = RewindMode::snapshots;
    }
    else
    {
        return false;
    }
    return true;
}

const char* rewind_name(RewindMode mode)
{
    switch (mode)
    {
        case RewindMode::off:       return "off";
        case RewindMode::automatic: return "auto";
        case RewindMode::scrub:     return "scrub";
        case RewindMode::snapshots: return "snapshots";
    }
    return "?";
}

const char* rewind_state_name(CoreRewindState state)
{
    switch (state)
    {
        case CoreRewindState::off:         return "off";
        case CoreRewindState::unsupported: return "unsupported";
        case CoreRewindState::measuring:   return "measuring";
        case CoreRewindState::scrub:       return "scrub";
        case CoreRewindState::snapshots:   return "snapshots";
    }
    return "?";
}

// False on a usage error (printed).
bool parse_options(int argc, char** argv, Options* options)
{
    std::string file_text;
    std::string inline_text;
    bool have_script = false;
    for (int i = 1; i < argc; i++)
    {
        const char* arg = argv[i];
        bool has_value = i + 1 < argc;
        if (std::strcmp(arg, "--script") == 0 && has_value)
        {
            if (!read_all(argv[++i], &file_text))
            {
                std::fprintf(stderr, "can't read the script %s\n", argv[i]);
                return false;
            }
            have_script = true;
        }
        else if (std::strcmp(arg, "-e") == 0 && has_value)
        {
            inline_text += argv[++i];
            inline_text += "\n";
            have_script = true;
        }
        else if (std::strcmp(arg, "--json") == 0 && has_value)
        {
            options->json_path = argv[++i];
        }
        else if (std::strcmp(arg, "--run-ahead") == 0 && has_value)
        {
            options->single.run_ahead = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        }
        else if (std::strcmp(arg, "--rewind") == 0 && has_value)
        {
            if (!parse_rewind(argv[++i], &options->single.rewind))
            {
                std::fprintf(stderr, "--rewind: off, auto, scrub or snapshots\n");
                return false;
            }
        }
        else if (std::strcmp(arg, "--matrix") == 0)
        {
            options->matrix = true;
        }
        else if (std::strcmp(arg, "--matrix-run-ahead") == 0 && has_value)
        {
            options->matrix_run_ahead = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        }
        else if (std::strcmp(arg, "--link-alone") == 0)
        {
            options->link_alone = true;
        }
        else if (std::strcmp(arg, "--link") == 0)
        {
            options->link = true;
        }
        else if (std::strcmp(arg, "--paced") == 0)
        {
            options->paced = true;
        }
        else if (std::strcmp(arg, "--option") == 0 && has_value)
        {
            std::string pair = argv[++i];
            if (pair.find('=') == std::string::npos)
            {
                std::fprintf(stderr, "--option KEY=VALUE\n");
                return false;
            }
            options->option_keys.push_back(pair.substr(0, pair.find('=')));
            options->option_values.push_back(pair.substr(pair.find('=') + 1));
        }
        else if (std::strcmp(arg, "--system") == 0 && has_value)
        {
            options->system = argv[++i];
        }
        else if (std::strcmp(arg, "--scratch") == 0 && has_value)
        {
            options->scratch = argv[++i];
        }
        else if (std::strcmp(arg, "--quiet") == 0)
        {
            options->quiet = true;
        }
        else if (arg[0] == '-' && arg[1] != '\0')
        {
            std::fprintf(stderr, "unknown option %s\n", arg);
            return false;
        }
        else if (options->core == nullptr)
        {
            options->core = arg;
        }
        else if (options->game == nullptr)
        {
            options->game = arg;
        }
        else
        {
            return false;
        }
    }
    if (options->core == nullptr || options->game == nullptr)
    {
        return false;
    }
    // No script: a minute measured from the start.
    options->script_text = have_script ? file_text + "\n" + inline_text : "bench 3600";
    if (options->system.empty())
    {
        options->system = options->scratch;
    }
    return true;
}

// --- Measuring ----------------------------------------------------------------

uint64_t now_ns()
{
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// CPU time of the whole process (every thread: the rewind worker, the second console).
uint64_t process_cpu_ns()
{
    timespec time = {};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &time);
    return static_cast<uint64_t>(time.tv_sec) * 1000000000ull + static_cast<uint64_t>(time.tv_nsec);
}

uint64_t fnv1a(uint64_t hash, const uint8_t* data, size_t size)
{
    for (size_t i = 0; i < size; i++)
    {
        hash ^= data[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

constexpr uint64_t FNV_OFFSET = 14695981039346656037ull;

// The picture the core showed last: its size, format and pixels.
uint64_t picture_hash(const LibretroHost* host)
{
    const LibretroVideoFrame* video = &host->video;
    if (video->pixels == nullptr || video->width == 0)
    {
        return 0;
    }
    uint32_t header[3] = {video->width, video->height, static_cast<uint32_t>(video->format)};
    uint64_t hash = fnv1a(FNV_OFFSET, reinterpret_cast<const uint8_t*>(header), sizeof(header));
    return fnv1a(hash, video->pixels, static_cast<size_t>(video->width) * video->height * video->bytes_per_pixel);
}

// The game's work RAM (RETRO_MEMORY_SYSTEM_RAM), 0 when the core shows none.
uint64_t ram_hash(LibretroHost* host)
{
    const uint8_t* ram = nullptr;
    size_t size = 0;
    if (!libretro_host_memory(host, RETRO_MEMORY_SYSTEM_RAM, &ram, &size) || size == 0)
    {
        return 0;
    }
    return fnv1a(FNV_OFFSET, ram, size);
}

// What the frame times of a stretch say. Times in ms.
struct FrameStats
{
    uint64_t frames = 0;
    double mean = 0.0;
    double stddev = 0.0;
    double min = 0.0;
    double p50 = 0.0;
    double p95 = 0.0;
    double p99 = 0.0;
    double max = 0.0;
};

FrameStats frame_stats(const std::vector<uint64_t>* frame_ns, uint64_t start, uint64_t count)
{
    FrameStats stats;
    if (start >= frame_ns->size())
    {
        return stats;
    }
    count = std::min<uint64_t>(count, frame_ns->size() - start);
    if (count == 0)
    {
        return stats;
    }
    std::vector<double> ms;
    ms.reserve(count);
    double sum = 0.0;
    for (uint64_t i = start; i < start + count; i++)
    {
        double value = static_cast<double>((*frame_ns)[i]) / 1e6;
        ms.push_back(value);
        sum += value;
    }
    measure_sort(&ms);
    stats.frames = count;
    stats.mean = sum / static_cast<double>(count);
    double squares = 0.0;
    for (size_t i = 0; i < ms.size(); i++)
    {
        squares += (ms[i] - stats.mean) * (ms[i] - stats.mean);
    }
    stats.stddev = std::sqrt(squares / static_cast<double>(count));
    stats.min = ms.front();
    stats.p50 = measure_percentile(&ms, 0.50);
    stats.p95 = measure_percentile(&ms, 0.95);
    stats.p99 = measure_percentile(&ms, 0.99);
    stats.max = ms.back();
    return stats;
}

// --- One run ----------------------------------------------------------------

struct HashRecord
{
    std::string label;
    uint32_t    console = 0;
    uint64_t    frame = 0;
    uint64_t    hash = 0;
    bool        ram = false;        // hash-ram: the work RAM's, not the picture's
    bool        expected = false;   // an expect-hash
    bool        matched = true;
};

// One console's run along the timeline.
struct ConsoleRun
{
    uint32_t      index = 0;
    LibretroHost* host = nullptr;
    CoreRewind*   rewind = nullptr;      // the first console only, when on
    std::vector<uint64_t> frame_ns;      // per frame run: retro_run (+ rewind's recording)
    std::vector<uint32_t> audio_frames;  // per frame: stereo frames the core made
    std::vector<uint8_t>  new_picture;   // per frame: 1 = a new picture, 0 = a repeat
    std::vector<HashRecord> hashes;
    std::vector<std::string> errors;
    uint64_t frames_run = 0;
    bool     stopped_early = false;     // the core shut down, or a frame couldn't run
    uint64_t final_picture = 0;
    uint64_t final_state = 0;            // the hash of its work RAM (RETRO_MEMORY_SYSTEM_RAM)
    bool     has_final_state = false;
};

// Where each measured stretch began and ended (the first console's thread).
struct SegmentClock
{
    uint64_t wall_start = 0;
    uint64_t wall_end = 0;
    uint64_t cpu_start = 0;
    uint64_t cpu_end = 0;
};

struct Run
{
    const Options*     options = nullptr;
    const BenchScript* script = nullptr;
    BenchConfig        config;
    uint64_t           wanted_seen = 0;   // --link-alone: the tries counted so far
    std::string        content;
    std::string        core_copy;   // the second console's copy of the core
    ConsoleRun         consoles[BENCH_CONSOLES];
    uint32_t           console_count = 1;
    std::vector<SegmentClock> clocks;
    LibretroLinkSession* link = nullptr;
    std::atomic<int>   follower_ready{0};   // 1 loaded and joined, -1 failed
    uint32_t           run_ahead_applied = 0;
    double             fps = 60.0;
    double             sample_rate = 0.0;
    unsigned           width = 0;
    unsigned           height = 0;
    char               core_name[LIBRETRO_INFO_TEXT_MAX] = {};
    char               core_version[LIBRETRO_INFO_TEXT_MAX] = {};
    RewindRecorderStats rewind_stats = {};
    CoreRewindState    rewind_state = CoreRewindState::off;
    LibretroLinkStats  link_stats = {};
    bool               loaded = false;
};

void console_error(ConsoleRun* console, const char* format, ...)
{
    char text[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    console->errors.push_back(text);
}

void do_action(Run* run, ConsoleRun* console, const BenchAction* action)
{
    LibretroHost* host = console->host;
    switch (action->kind)
    {
        case BenchActionKind::load_state:
        {
            uint8_t* data = nullptr;
            size_t size = 0;
            if (!host_fs_read_file(action->text.c_str(), &data, &size))
            {
                console_error(console, "line %u: can't read %s", action->line, action->text.c_str());
                return;
            }
            if (!libretro_host_load_state_memory(host, data, size))
            {
                console_error(console, "line %u: the core refused the state %s", action->line, action->text.c_str());
            }
            delete[] data;
            return;
        }
        case BenchActionKind::save_state:
        {
            std::vector<uint8_t> state;
            if (!libretro_host_serialize(host, &state) ||
                !host_fs_write_file(action->text.c_str(), state.data(), state.size()))
            {
                console_error(console, "line %u: couldn't save the state to %s", action->line, action->text.c_str());
            }
            return;
        }
        case BenchActionKind::reset:
            libretro_host_reset(host);
            return;
        case BenchActionKind::option:
            if (!libretro_host_set_option(host, action->text.c_str(), action->value.c_str()))
            {
                console_error(console, "line %u: the core has no option %s = %s", action->line, action->text.c_str(),
                              action->value.c_str());
            }
            return;
        case BenchActionKind::hash:
        case BenchActionKind::hash_ram:
        case BenchActionKind::expect_hash:
        {
            HashRecord record;
            record.label = action->text;
            record.console = console->index;
            record.frame = action->frame;
            record.hash = action->kind == BenchActionKind::hash_ram ? ram_hash(host) : picture_hash(host);
            record.ram = action->kind == BenchActionKind::hash_ram;
            if (action->kind == BenchActionKind::expect_hash)
            {
                record.expected = true;
                record.matched = record.hash == action->number;
                if (!record.matched)
                {
                    console_error(console, "line %u: expect-hash %016llx, the picture is %016llx", action->line,
                                  static_cast<unsigned long long>(action->number),
                                  static_cast<unsigned long long>(record.hash));
                }
            }
            console->hashes.push_back(record);
            return;
        }
        case BenchActionKind::screenshot:
        {
            const LibretroVideoFrame* video = &host->video;
            if (video->pixels == nullptr || video->width == 0)
            {
                console_error(console, "line %u: no picture yet for %s", action->line, action->text.c_str());
                return;
            }
            ScreenshotImage image;
            size_t bytes = static_cast<size_t>(video->width) * video->height * video->bytes_per_pixel;
            image.pixels = new uint8_t[bytes];
            std::memcpy(image.pixels, video->pixels, bytes);
            image.width = video->width;
            image.height = video->height;
            image.pitch = video->width * video->bytes_per_pixel;
            image.format = video->format == RETRO_PIXEL_FORMAT_RGB565      ? ScreenshotPixels::rgb565
                         : video->format == RETRO_PIXEL_FORMAT_0RGB1555    ? ScreenshotPixels::xrgb1555
                                                                           : ScreenshotPixels::xrgb8888;
            image.path = action->text;
            if (!screenshot_write_png(&image))
            {
                console_error(console, "line %u: couldn't write %s", action->line, action->text.c_str());
            }
            delete[] image.pixels;
            return;
        }
    }
    (void)run;
}

// Plays the timeline on one console. The first console also keeps the
// stretches' clocks and the pace.
void play(Run* run, ConsoleRun* console)
{
    const BenchScript* script = run->script;
    LibretroHost* host = console->host;
    bool leader = console->index == 0;
    BenchPadCursor cursor;
    size_t action = 0;
    size_t segment = 0;
    uint64_t began = now_ns();
    double period_ns = 1e9 / run->fps;
    console->frame_ns.reserve(script->frames);
    console->audio_frames.reserve(script->frames);
    console->new_picture.reserve(script->frames);
    uint64_t last_serial = host->video.serial;

    for (uint64_t frame = 0; frame <= script->frames; frame++)
    {
        while (action < script->actions.size() && script->actions[action].frame <= frame)
        {
            if (script->actions[action].console == console->index)
            {
                do_action(run, console, &script->actions[action]);
            }
            action++;
        }
        if (leader)
        {
            // A stretch ends, or one begins, before this frame.
            for (size_t i = 0; i < script->segments.size(); i++)
            {
                const BenchSegment* stretch = &script->segments[i];
                if (stretch->start + stretch->frames == frame && run->clocks[i].wall_end == 0)
                {
                    run->clocks[i].wall_end = now_ns();
                    run->clocks[i].cpu_end = process_cpu_ns();
                }
            }
            while (segment < script->segments.size() && script->segments[segment].start == frame)
            {
                run->clocks[segment].wall_start = now_ns();
                run->clocks[segment].cpu_start = process_cpu_ns();
                segment++;
            }
        }
        if (frame == script->frames)
        {
            break;
        }

        bench_pad_cursor_advance(&cursor, &script->pads[console->index], frame);
        LibretroInputState input;
        for (uint32_t port = 0; port < BENCH_PORTS && port < LIBRETRO_MAX_PORTS; port++)
        {
            input.joypad_buttons[port] = cursor.buttons[port];
            std::memcpy(input.analog[port], cursor.analog[port], sizeof(input.analog[port]));
        }
        libretro_host_set_input(host, &input);

        if (leader && run->options->paced)
        {
            uint64_t due = began + static_cast<uint64_t>(period_ns * static_cast<double>(frame));
            uint64_t now = now_ns();
            if (due > now)
            {
                std::this_thread::sleep_for(std::chrono::nanoseconds(due - now));
            }
        }
        if (!leader && run->options->paced)
        {
            // Paced, the second console would spend most of its frame time
            // waiting (inside run_frame) for the first to start the frame:
            // it waits here instead, so its frame times are its own work.
            libretro_link_session_wait_leader(run->link, host->link_console);
        }
        uint64_t start = now_ns();
        if (console->rewind != nullptr)
        {
            core_rewind_before_frame(console->rewind, &input);
        }
        uint64_t run_start = now_ns();
        bool ran = libretro_host_run_frame(host);
        uint64_t run_end = now_ns();
        if (console->rewind != nullptr && ran)
        {
            core_rewind_after_frame(console->rewind, run_end - run_start);
        }
        uint64_t end = now_ns();
        if (!ran || host->shutdown_requested)
        {
            console->stopped_early = true;
            console_error(console, "the core stopped at frame %llu", static_cast<unsigned long long>(frame));
            break;
        }
        if (run->options->link_alone && leader)
        {
            // EXT_LINK_WANTED: the frames where the game tried the cable.
            uint64_t wanted = libretro_link_session_wanted(run->link);
            if (wanted != run->wanted_seen)
            {
                std::fprintf(stderr, "link wanted: frame %llu, %llu tries (%llu in all)\n", static_cast<unsigned long long>(frame),
                             static_cast<unsigned long long>(wanted - run->wanted_seen), static_cast<unsigned long long>(wanted));
                run->wanted_seen = wanted;
            }
        }
        console->frame_ns.push_back(end - start);
        console->audio_frames.push_back(static_cast<uint32_t>(host->audio.frames));
        console->new_picture.push_back(host->video.serial != last_serial ? 1 : 0);
        last_serial = host->video.serial;
        console->frames_run++;
    }
    // The game's own memory at the end: what the matrix compares to tell a
    // feature changed the emulation. Not the savestate: cores keep the
    // wall-clock time in theirs (an RTC), so two identical runs differ.
    console->final_picture = picture_hash(host);
    console->final_state = ram_hash(host);
    console->has_final_state = console->final_state != 0;
}

LibretroHostConfig host_config(const Run* run, std::vector<LibretroOptionValue>* values)
{
    LibretroHostConfig config;
    config.system_directory = run->options->system.c_str();
    config.save_directory = run->options->scratch.c_str();   // the core's own files; the host keeps none
    config.native_pixel_formats = true;                       // as piccolo on a GPU that takes them
    values->clear();
    for (size_t i = 0; i < run->options->option_keys.size(); i++)
    {
        LibretroOptionValue value;
        value.key = run->options->option_keys[i].c_str();
        value.value = run->options->option_values[i].c_str();
        values->push_back(value);
    }
    config.saved_options = values->empty() ? nullptr : values->data();
    config.saved_option_count = static_cast<uint32_t>(values->size());
    return config;
}

// The second console's thread: loads its copy of the core, joins the link,
// plays the timeline, leaves.
void follower_thread(void* user)
{
    Run* run = static_cast<Run*>(user);
    ConsoleRun* console = &run->consoles[1];
    std::vector<LibretroOptionValue> values;
    LibretroHostConfig config = host_config(run, &values);
    if (!libretro_host_load_core(console->host, run->core_copy.c_str(), &config) ||
        !libretro_host_load_game(console->host, run->content.c_str()))
    {
        console_error(console, "the second console couldn't load the core or the game");
        libretro_host_unload_core(console->host);
        run->follower_ready = -1;
        return;
    }
    libretro_link_session_join(run->link, console->host->link_console);
    run->follower_ready = 1;
    play(run, console);
    libretro_host_unload_game(console->host);
    libretro_link_session_leave(run->link, console->host->link_console);
}

void run_once(Run* run)
{
    const Options* options = run->options;
    run->console_count = options->link ? 2 : 1;
    run->clocks.assign(run->script->segments.size(), SegmentClock{});
    for (uint32_t i = 0; i < BENCH_CONSOLES; i++)
    {
        run->consoles[i].index = i;
        run->consoles[i].host = new LibretroHost{};
    }
    ConsoleRun* leader = &run->consoles[0];
    if (options->link)
    {
        run->link = new LibretroLinkSession{};
        if (!libretro_link_session_create(run->link))
        {
            console_error(leader, "couldn't make the link session");
            return;
        }
        leader->host->link = run->link;
        leader->host->link_console = 0;
    }
    if (options->link_alone)
    {
        run->link = new LibretroLinkSession{};
        libretro_link_session_create(run->link);
        leader->host->link = run->link;
        leader->host->link_console = 0;
    }

    std::vector<LibretroOptionValue> values;
    LibretroHostConfig config = host_config(run, &values);
    if (!libretro_host_load_core(leader->host, options->core, &config) ||
        !libretro_host_load_game(leader->host, run->content.c_str()))
    {
        console_error(leader, "the core or the game didn't load");
        libretro_host_unload_core(leader->host);
        return;
    }
    run->loaded = true;
    LibretroHost* host = leader->host;
    run->fps = host->av_info.timing.fps > 1.0 ? host->av_info.timing.fps : 60.0;
    run->sample_rate = host->av_info.timing.sample_rate;
    run->width = host->av_info.geometry.base_width;
    run->height = host->av_info.geometry.base_height;
    std::snprintf(run->core_name, sizeof(run->core_name), "%s",
                  host->system_info.library_name != nullptr ? host->system_info.library_name : "");
    std::snprintf(run->core_version, sizeof(run->core_version), "%s",
                  host->system_info.library_version != nullptr ? host->system_info.library_version : "");

    libretro_host_set_run_ahead(host, run->config.run_ahead);
    run->run_ahead_applied = libretro_host_run_ahead_applied(host);
    if (run->config.rewind != RewindMode::off)
    {
        leader->rewind = new CoreRewind{};
        leader->rewind->settings.mode = run->config.rewind;
        if (!core_rewind_start(leader->rewind, host, run->fps))
        {
            console_error(leader, "rewind didn't start");
        }
    }

    if (options->link)
    {
        ConsoleRun* second = &run->consoles[1];
        second->host->link = run->link;
        second->host->link_console = libretro_link_session_new_follower(run->link);
        if (!libretro_link_session_start_console(run->link, second->host->link_console, LibretroLinkRun::thread,
                                                 follower_thread, run))
        {
            run->follower_ready = -1;
        }
        // Both consoles start at frame 0: the leader waits for the follower to join.
        while (run->follower_ready == 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    play(run, leader);

    if (options->link)
    {
        libretro_link_session_finish_console(run->link, run->consoles[1].host->link_console);
        run->link_stats = run->link->stats;
    }
    if (leader->rewind != nullptr)
    {
        run->rewind_state = leader->rewind->state;
        if (leader->rewind->has_recorder)
        {
            rewind_recorder_stats(&leader->rewind->recorder, &run->rewind_stats);
        }
        core_rewind_stop(leader->rewind);
    }
    // The follower's run_ahead applied is read after a frame (a core announces it at init).
    run->run_ahead_applied = libretro_host_run_ahead_applied(host);
    if (options->link)
    {
        libretro_host_unload_core(run->consoles[1].host);
    }
    libretro_host_unload_game(host);
    libretro_host_unload_core(host);
    if (run->link != nullptr)
    {
        libretro_link_session_destroy(run->link);
    }
}

void free_run(Run* run)
{
    for (uint32_t i = 0; i < BENCH_CONSOLES; i++)
    {
        delete run->consoles[i].rewind;
        delete run->consoles[i].host;
        run->consoles[i].rewind = nullptr;
        run->consoles[i].host = nullptr;
    }
    delete run->link;
    run->link = nullptr;
}

// --- The report ---------------------------------------------------------------

struct SegmentReport
{
    std::string name;
    uint64_t    start = 0;
    uint64_t    frames = 0;           // asked for
    uint64_t    frames_run = 0;       // run (less if the core stopped)
    double      wall_s = 0.0;
    double      cpu_s = 0.0;
    double      fps = 0.0;
    double      speed = 0.0;          // times the core's own speed
    double      headroom_ms = 0.0;    // a frame's budget minus the 99th percentile: the frame delay that fits
    uint64_t    slow_frames = 0;      // over a frame's budget
    uint64_t    new_pictures = 0;
    uint64_t    audio_frames = 0;
    double      audio_ratio = 0.0;    // audio made / what the core's rate says
    FrameStats  frame[BENCH_CONSOLES];
};

SegmentReport segment_report(const Run* run, const BenchSegment* segment, const SegmentClock* clock)
{
    SegmentReport report;
    report.name = segment->name;
    report.start = segment->start;
    report.frames = segment->frames;
    const ConsoleRun* leader = &run->consoles[0];
    for (uint32_t i = 0; i < run->console_count; i++)
    {
        report.frame[i] = frame_stats(&run->consoles[i].frame_ns, segment->start, segment->frames);
    }
    report.frames_run = report.frame[0].frames;
    if (clock->wall_end > clock->wall_start)
    {
        report.wall_s = static_cast<double>(clock->wall_end - clock->wall_start) / 1e9;
        report.cpu_s = static_cast<double>(clock->cpu_end - clock->cpu_start) / 1e9;
    }
    report.fps = report.wall_s > 0.0 ? static_cast<double>(report.frames_run) / report.wall_s : 0.0;
    report.speed = report.fps / run->fps;
    double budget_ms = 1000.0 / run->fps;
    report.headroom_ms = budget_ms - report.frame[0].p99;
    uint64_t end = std::min<uint64_t>(segment->start + report.frames_run, leader->frame_ns.size());
    for (uint64_t i = segment->start; i < end; i++)
    {
        if (static_cast<double>(leader->frame_ns[i]) / 1e6 > budget_ms)
        {
            report.slow_frames++;
        }
        report.new_pictures += leader->new_picture[i];
        report.audio_frames += leader->audio_frames[i];
    }
    double expected = static_cast<double>(report.frames_run) * run->sample_rate / run->fps;
    report.audio_ratio = expected > 0.0 ? static_cast<double>(report.audio_frames) / expected : 0.0;
    return report;
}

struct RunReport
{
    BenchConfig config;
    std::vector<SegmentReport> segments;
};

std::string json_escape(const std::string& text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); i++)
    {
        char c = text[i];
        unsigned char byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += c;
        }
        else if (byte < 0x20)
        {
            char escaped[8];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", byte);
            out += escaped;
        }
        else
        {
            out += c;
        }
    }
    return out;
}

void json_frame_stats(std::string* out, const FrameStats* stats)
{
    char text[320];
    std::snprintf(text, sizeof(text),
                  "{\"frames\": %llu, \"mean\": %.4f, \"stddev\": %.4f, \"min\": %.4f, \"p50\": %.4f, \"p95\": %.4f, "
                  "\"p99\": %.4f, \"max\": %.4f}",
                  static_cast<unsigned long long>(stats->frames), stats->mean, stats->stddev, stats->min, stats->p50,
                  stats->p95, stats->p99, stats->max);
    *out += text;
}

std::string hex64(uint64_t value)
{
    char text[24];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
    return text;
}

void json_run(std::string* out, const Run* run, const RunReport* report, const Run* baseline)
{
    char text[512];
    *out += "    {\n";
    *out += "      \"config\": \"" + json_escape(report->config.name) + "\",\n";
    std::snprintf(text, sizeof(text),
                  "      \"run_ahead\": {\"requested\": %u, \"applied\": %u},\n"
                  "      \"rewind\": {\"requested\": \"%s\", \"state\": \"%s\", \"states\": %llu, \"skipped\": %llu, "
                  "\"restarts\": %llu, \"encode_ms_mean\": %.4f, \"encode_ms_max\": %.4f},\n",
                  report->config.run_ahead, run->run_ahead_applied, rewind_name(report->config.rewind),
                  rewind_state_name(run->rewind_state), static_cast<unsigned long long>(run->rewind_stats.states),
                  static_cast<unsigned long long>(run->rewind_stats.skipped),
                  static_cast<unsigned long long>(run->rewind_stats.restarts),
                  run->rewind_stats.states > 0
                      ? static_cast<double>(run->rewind_stats.encode_ns_sum) / static_cast<double>(run->rewind_stats.states) / 1e6
                      : 0.0,
                  static_cast<double>(run->rewind_stats.encode_ns_max) / 1e6);
    *out += text;
    if (run->console_count > 1)
    {
        std::snprintf(text, sizeof(text),
                      "      \"link\": {\"advances\": %llu, \"waits\": %llu, \"sends\": %llu, \"steps\": %llu},\n",
                      static_cast<unsigned long long>(run->link_stats.advances),
                      static_cast<unsigned long long>(run->link_stats.waits),
                      static_cast<unsigned long long>(run->link_stats.sends),
                      static_cast<unsigned long long>(run->link_stats.steps));
        *out += text;
    }
    *out += "      \"segments\": [\n";
    for (size_t i = 0; i < report->segments.size(); i++)
    {
        const SegmentReport* segment = &report->segments[i];
        std::snprintf(text, sizeof(text),
                      "        {\"name\": \"%s\", \"start\": %llu, \"frames\": %llu, \"frames_run\": %llu, "
                      "\"wall_s\": %.4f, \"cpu_s\": %.4f, \"fps\": %.2f, \"speed\": %.3f, \"headroom_ms\": %.4f, "
                      "\"slow_frames\": %llu, \"new_pictures\": %llu, \"audio_frames\": %llu, \"audio_ratio\": %.4f,\n"
                      "         \"frame_ms\": ",
                      json_escape(segment->name).c_str(), static_cast<unsigned long long>(segment->start),
                      static_cast<unsigned long long>(segment->frames), static_cast<unsigned long long>(segment->frames_run),
                      segment->wall_s, segment->cpu_s, segment->fps, segment->speed, segment->headroom_ms,
                      static_cast<unsigned long long>(segment->slow_frames),
                      static_cast<unsigned long long>(segment->new_pictures),
                      static_cast<unsigned long long>(segment->audio_frames), segment->audio_ratio);
        *out += text;
        json_frame_stats(out, &segment->frame[0]);
        if (run->console_count > 1)
        {
            *out += ",\n         \"second_console_frame_ms\": ";
            json_frame_stats(out, &segment->frame[1]);
        }
        *out += i + 1 < report->segments.size() ? "},\n" : "}\n";
    }
    *out += "      ],\n";
    *out += "      \"hashes\": [";
    bool first = true;
    for (uint32_t c = 0; c < run->console_count; c++)
    {
        for (size_t h = 0; h < run->consoles[c].hashes.size(); h++)
        {
            const HashRecord* record = &run->consoles[c].hashes[h];
            std::snprintf(text, sizeof(text),
                          "%s\n        {\"label\": \"%s\", \"console\": %u, \"frame\": %llu, \"hash\": \"%s\", "
                          "\"of\": \"%s\", \"expected\": %s, \"matched\": %s}",
                          first ? "" : ",", json_escape(record->label).c_str(), record->console + 1,
                          static_cast<unsigned long long>(record->frame), hex64(record->hash).c_str(),
                          record->ram ? "ram" : "picture",
                          record->expected ? "true" : "false", record->matched ? "true" : "false");
            *out += text;
            first = false;
        }
    }
    *out += first ? "],\n" : "\n      ],\n";
    *out += "      \"consoles\": [";
    for (uint32_t c = 0; c < run->console_count; c++)
    {
        const ConsoleRun* console = &run->consoles[c];
        std::string same = "null";
        if (baseline != nullptr && baseline != run && console->has_final_state &&
            baseline->consoles[c].has_final_state)
        {
            same = console->final_state == baseline->consoles[c].final_state ? "true" : "false";
        }
        std::snprintf(text, sizeof(text),
                      "%s\n        {\"console\": %u, \"frames_run\": %llu, \"stopped_early\": %s, "
                      "\"final_picture\": \"%s\", \"final_ram\": %s%s%s, \"same_ram_as_baseline\": %s, \"errors\": [",
                      c == 0 ? "" : ",", c + 1, static_cast<unsigned long long>(console->frames_run),
                      console->stopped_early ? "true" : "false", hex64(console->final_picture).c_str(),
                      console->has_final_state ? "\"" : "", console->has_final_state ? hex64(console->final_state).c_str() : "null",
                      console->has_final_state ? "\"" : "", same.c_str());
        *out += text;
        for (size_t e = 0; e < console->errors.size(); e++)
        {
            *out += (e == 0 ? "\"" : ", \"") + json_escape(console->errors[e]) + "\"";
        }
        *out += "]}";
    }
    *out += "\n      ]\n    }";
}

double percent(double value, double base)
{
    return base != 0.0 ? (value - base) / base * 100.0 : 0.0;
}

void print_table(FILE* out, const std::vector<Run*>* runs, const std::vector<RunReport>* reports)
{
    const Run* first = (*runs)[0];
    std::fprintf(out, "%s %s, %s: %.4f fps, %u x %u, audio %.0f Hz%s%s\n", first->core_name, first->core_version,
                 first->options->game, first->fps, first->width, first->height, first->sample_rate,
                 first->options->link ? ", LINK CABLE (2 consoles)" : "", first->options->paced ? ", paced" : ", unpaced");
    double budget = 1000.0 / first->fps;
    const BenchScript* script = first->script;
    for (size_t s = 0; s < script->segments.size(); s++)
    {
        std::fprintf(out, "\n%s: %llu frames from frame %llu (budget %.3f ms a frame)\n", script->segments[s].name.c_str(),
                     static_cast<unsigned long long>(script->segments[s].frames),
                     static_cast<unsigned long long>(script->segments[s].start), budget);
        std::fprintf(out, "  %-18s %9s %8s %8s %8s %8s %8s %7s %9s %6s %s\n", "config", "fps", "speed", "mean ms", "p99 ms",
                     "max ms", "vs base", "cpu %", "headroom", "slow", first->console_count > 1 ? "2nd p99" : "");
        const SegmentReport* base = &(*reports)[0].segments[s];
        for (size_t r = 0; r < reports->size(); r++)
        {
            const Run* run = (*runs)[r];
            const SegmentReport* segment = &(*reports)[r].segments[s];
            char second[32] = "";
            if (run->console_count > 1)
            {
                std::snprintf(second, sizeof(second), "%.3f", segment->frame[1].p99);
            }
            char versus[16] = "";
            if (r > 0)
            {
                std::snprintf(versus, sizeof(versus), "%+.1f%%", percent(segment->frame[0].mean, base->frame[0].mean));
            }
            std::fprintf(out, "  %-18s %9.1f %7.2fx %8.3f %8.3f %8.3f %8s %6.0f%% %8.3f %6llu %s\n",
                         (*reports)[r].config.name.c_str(), segment->fps, segment->speed, segment->frame[0].mean,
                         segment->frame[0].p99, segment->frame[0].max, versus,
                         segment->wall_s > 0.0 ? segment->cpu_s / segment->wall_s * 100.0 : 0.0, segment->headroom_ms,
                         static_cast<unsigned long long>(segment->slow_frames), second);
        }
    }
    std::fprintf(out, "\n");
    for (size_t r = 0; r < runs->size(); r++)
    {
        const Run* run = (*runs)[r];
        const BenchConfig* config = &(*reports)[r].config;
        std::fprintf(out, "%s:", config->name.c_str());
        if (config->run_ahead > 0)
        {
            std::fprintf(out, " run-ahead %u asked, %u applied%s;", config->run_ahead, run->run_ahead_applied,
                         run->run_ahead_applied == 0 ? " (the core has no Multitap run-ahead)" : "");
        }
        if (config->rewind != RewindMode::off)
        {
            std::fprintf(out, " rewind %s -> %s, %llu states, %llu skipped;", rewind_name(config->rewind),
                         rewind_state_name(run->rewind_state), static_cast<unsigned long long>(run->rewind_stats.states),
                         static_cast<unsigned long long>(run->rewind_stats.skipped));
        }
        if (run->console_count > 1)
        {
            std::fprintf(out, " link %llu advances (%llu waited), %llu sends;",
                         static_cast<unsigned long long>(run->link_stats.advances),
                         static_cast<unsigned long long>(run->link_stats.waits),
                         static_cast<unsigned long long>(run->link_stats.sends));
        }
        for (uint32_t c = 0; c < run->console_count; c++)
        {
            const ConsoleRun* console = &run->consoles[c];
            std::fprintf(out, " console %u RAM %s", c + 1,
                         console->has_final_state ? hex64(console->final_state).c_str() : "(none)");
            if (r > 0 && console->has_final_state && (*runs)[0]->consoles[c].has_final_state)
            {
                std::fprintf(out, "%s", console->final_state == (*runs)[0]->consoles[c].final_state ? " (= baseline)"
                                                                                                  : " (DIFFERS from baseline)");
            }
            std::fprintf(out, ";");
        }
        std::fprintf(out, "\n");
        for (uint32_t c = 0; c < run->console_count; c++)
        {
            for (size_t h = 0; h < run->consoles[c].hashes.size(); h++)
            {
                const HashRecord* record = &run->consoles[c].hashes[h];
                std::fprintf(out, "  %s %s console %u frame %llu: %s%s\n", record->ram ? "hash-ram" : "hash", record->label.c_str(), c + 1,
                             static_cast<unsigned long long>(record->frame), hex64(record->hash).c_str(),
                             record->expected ? (record->matched ? " (as expected)" : " (EXPECTED OTHER)") : "");
            }
            for (size_t e = 0; e < run->consoles[c].errors.size(); e++)
            {
                std::fprintf(out, "  console %u: %s\n", c + 1, run->consoles[c].errors[e].c_str());
            }
        }
    }
}

}   // namespace

int main(int argc, char** argv)
{
    Options options;
    if (!parse_options(argc, argv, &options))
    {
        usage();
        return 2;
    }
    BenchScript script;
    std::string error;
    if (!bench_script_parse(options.script_text, &script, &error))
    {
        std::fprintf(stderr, "script: %s\n", error.c_str());
        return 2;
    }
    if (script.consoles > 1 && !options.link)
    {
        std::fprintf(stderr, "script: 'console 2' needs --link\n");
        return 2;
    }
    if (script.segments.empty())
    {
        BenchSegment whole;
        whole.name = "run";
        whole.frames = script.frames;
        if (whole.frames > 0)
        {
            script.segments.push_back(whole);
        }
    }
    if (script.frames == 0)
    {
        std::fprintf(stderr, "script: no frames to run\n");
        return 2;
    }
    host_log_set_min_level(options.quiet ? LogLevel::error : LogLevel::warning);
    if (!host_fs_make_directories(options.scratch.c_str()))
    {
        std::fprintf(stderr, "can't make %s\n", options.scratch.c_str());
        return 1;
    }
    std::string content;
    if (!measure_content(options.game, &options.scratch, &content))
    {
        return 1;
    }
    std::string core_copy;
    if (options.link)
    {
        // Two dlopens of one file share the core's globals: the second console loads a copy.
        core_copy = options.scratch + "/second-console-core" + std::string(std::strrchr(options.core, '.') != nullptr ? std::strrchr(options.core, '.') : "");
        if (!host_fs_copy(options.core, core_copy.c_str()))
        {
            std::fprintf(stderr, "can't copy the core to %s\n", core_copy.c_str());
            return 1;
        }
    }

    std::vector<BenchConfig> configs;
    if (options.matrix)
    {
        uint32_t ahead = options.matrix_run_ahead > 0 ? options.matrix_run_ahead : 1;
        char name[32];
        std::snprintf(name, sizeof(name), "run-ahead %u", ahead);
        configs.push_back({"baseline", 0, RewindMode::off});
        configs.push_back({name, ahead, RewindMode::off});
        configs.push_back({"rewind scrub", 0, RewindMode::scrub});
        configs.push_back({"rewind snapshots", 0, RewindMode::snapshots});
        configs.push_back({"all", ahead, RewindMode::scrub});
    }
    else
    {
        configs.push_back(options.single);
    }

    FILE* table = options.json_path != nullptr && std::strcmp(options.json_path, "-") == 0 ? stderr : stdout;
    std::vector<Run*> runs;
    std::vector<RunReport> reports;
    int exit_code = 0;
    for (size_t n = 0; n < configs.size(); n++)
    {
        const BenchConfig* config = &configs[n];
        if (!options.quiet)
        {
            std::fprintf(stderr, "running %s...\n", config->name.c_str());
        }
        Run* run = new Run{};
        run->options = &options;
        run->script = &script;
        run->config = *config;
        run->content = content;
        run->core_copy = core_copy;
        run_once(run);
        RunReport report;
        report.config = *config;
        for (size_t s = 0; s < script.segments.size(); s++)
        {
            report.segments.push_back(segment_report(run, &script.segments[s], &run->clocks[s]));
        }
        for (uint32_t c = 0; c < run->console_count; c++)
        {
            for (size_t h = 0; h < run->consoles[c].hashes.size(); h++)
            {
                const HashRecord* record = &run->consoles[c].hashes[h];
                if (!record->matched)
                {
                    exit_code = 3;
                }
            }
            if (run->consoles[c].stopped_early || (!run->loaded && c == 0))
            {
                exit_code = exit_code == 0 ? 1 : exit_code;
            }
        }
        runs.push_back(run);
        reports.push_back(report);
        if (!run->loaded)
        {
            break;   // the core or the game won't load: the other configurations won't either
        }
    }

    print_table(table, &runs, &reports);

    if (options.json_path != nullptr)
    {
        std::string json = "{\n";
        const Run* first = runs[0];
        char text[1024];
        std::snprintf(text, sizeof(text),
                      "  \"tool\": \"piccolo_bench\",\n  \"core\": {\"path\": \"%s\", \"name\": \"%s\", \"version\": \"%s\"},\n"
                      "  \"content\": \"%s\",\n  \"fps\": %.6f,\n  \"sample_rate\": %.2f,\n  \"base_size\": [%u, %u],\n"
                      "  \"link\": %s,\n  \"paced\": %s,\n  \"frames\": %llu,\n  \"exit_code\": %d,\n  \"runs\": [\n",
                      json_escape(options.core).c_str(), json_escape(first->core_name).c_str(),
                      json_escape(first->core_version).c_str(), json_escape(options.game).c_str(), first->fps,
                      first->sample_rate, first->width, first->height, options.link ? "true" : "false",
                      options.paced ? "true" : "false", static_cast<unsigned long long>(script.frames), exit_code);
        json += text;
        for (size_t r = 0; r < runs.size(); r++)
        {
            json_run(&json, runs[r], &reports[r], runs[0]);
            json += r + 1 < runs.size() ? ",\n" : "\n";
        }
        json += "  ]\n}\n";
        if (std::strcmp(options.json_path, "-") == 0)
        {
            std::fputs(json.c_str(), stdout);
        }
        else if (!host_fs_write_file(options.json_path, json.data(), json.size()))
        {
            std::fprintf(stderr, "can't write %s\n", options.json_path);
            exit_code = exit_code == 0 ? 1 : exit_code;
        }
    }

    for (size_t i = 0; i < runs.size(); i++)
    {
        free_run(runs[i]);
        delete runs[i];
    }
    if (!core_copy.empty())
    {
        host_fs_remove_file(core_copy.c_str());
    }
    return exit_code;
}
