#include "bench_script.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{

struct Command
{
    std::vector<std::string> words;
    uint32_t                 line = 0;
};

struct Pad
{
    uint16_t buttons = 0;
    int16_t  analog[2][2] = {};
};

struct Compiler
{
    BenchScript* script = nullptr;
    std::string* error = nullptr;
    uint64_t     frame = 0;
    uint32_t     console = 0;
    uint32_t     port = 0;
    Pad          pads[BENCH_CONSOLES][BENCH_PORTS] = {};
    bool         stopped = false;   // `quit`
};

struct ButtonName
{
    const char* name;
    uint16_t    id;   // RETRO_DEVICE_ID_JOYPAD_*
};

const ButtonName BUTTONS[] = {
    {"b", 0},  {"y", 1},  {"select", 2}, {"start", 3}, {"up", 4},  {"down", 5},  {"left", 6},  {"right", 7},
    {"a", 8},  {"x", 9},  {"l", 10},     {"r", 11},    {"l2", 12}, {"r2", 13},   {"l3", 14},   {"r3", 15},
};

std::string lower(const std::string& text)
{
    std::string out = text;
    for (size_t i = 0; i < out.size(); i++)
    {
        if (out[i] >= 'A' && out[i] <= 'Z')
        {
            out[i] = static_cast<char>(out[i] - 'A' + 'a');
        }
    }
    return out;
}

bool fail(Compiler* compiler, uint32_t line, const std::string& why)
{
    char where[32];
    std::snprintf(where, sizeof(where), "line %u: ", line);
    *compiler->error = where + why;
    return false;
}

// A whole number in [min, max], decimal (or 0x hex for hashes).
bool parse_number(const std::string& word, uint64_t min, uint64_t max, uint64_t* out)
{
    if (word.empty() || word[0] == '-' || word[0] == '+')
    {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    unsigned long long value = std::strtoull(word.c_str(), &end, 0);
    if (errno != 0 || end == nullptr || *end != '\0' || value < min || value > max)
    {
        return false;
    }
    *out = value;
    return true;
}

bool parse_axis(const std::string& word, int16_t* out)
{
    errno = 0;
    char* end = nullptr;
    long value = std::strtol(word.c_str(), &end, 10);
    if (word.empty() || errno != 0 || *end != '\0' || value < -32768 || value > 32767)
    {
        return false;
    }
    *out = static_cast<int16_t>(value);
    return true;
}

bool parse_hash(const std::string& word, uint64_t* out)
{
    std::string hex = lower(word);
    if (hex.rfind("0x", 0) == 0)
    {
        hex = hex.substr(2);
    }
    if (hex.empty() || hex.size() > 16 || hex.find_first_not_of("0123456789abcdef") != std::string::npos)
    {
        return false;
    }
    *out = std::strtoull(hex.c_str(), nullptr, 16);
    return true;
}

void emit_pad(Compiler* compiler)
{
    const Pad* pad = &compiler->pads[compiler->console][compiler->port];
    std::vector<BenchPadChange>* changes = &compiler->script->pads[compiler->console];
    BenchPadChange change;
    change.frame = compiler->frame;
    change.port = compiler->port;
    change.buttons = pad->buttons;
    std::memcpy(change.analog, pad->analog, sizeof(change.analog));
    // Two changes of one pad at one frame: the later one wins.
    if (!changes->empty() && changes->back().frame == change.frame && changes->back().port == change.port)
    {
        changes->back() = change;
        return;
    }
    changes->push_back(change);
}

bool advance(Compiler* compiler, uint64_t frames, uint32_t line)
{
    if (frames > BENCH_FRAMES_MAX - compiler->frame)
    {
        return fail(compiler, line, "the script runs too long");
    }
    compiler->frame += frames;
    return true;
}

// The buttons named by words[first...] (a trailing number, when `count` is
// given, is a frame count instead).
bool parse_buttons(Compiler* compiler, const Command* command, size_t first, uint16_t* buttons, uint64_t* count)
{
    *buttons = 0;
    size_t last = command->words.size();
    if (count != nullptr && last > first)
    {
        uint64_t frames = 0;
        if (parse_number(command->words[last - 1], 1, BENCH_FRAMES_MAX, &frames))
        {
            *count = frames;
            last--;
        }
    }
    if (last <= first)
    {
        return fail(compiler, command->line, "'" + command->words[0] + "' needs at least one button");
    }
    for (size_t i = first; i < last; i++)
    {
        uint16_t bit = 0;
        if (!bench_button_bit(command->words[i], &bit))
        {
            return fail(compiler, command->line, "unknown button '" + command->words[i] + "'");
        }
        *buttons = static_cast<uint16_t>(*buttons | bit);
    }
    return true;
}

void add_action(Compiler* compiler, BenchActionKind kind, const Command* command, const std::string& text,
                const std::string& value, uint64_t number)
{
    BenchAction action;
    action.frame = compiler->frame;
    action.console = compiler->console;
    action.kind = kind;
    action.text = text;
    action.value = value;
    action.number = number;
    action.line = command->line;
    compiler->script->actions.push_back(action);
}

bool compile(Compiler* compiler, const std::vector<Command>* commands, size_t begin, size_t end, uint32_t depth);

// `repeat N` at commands[*index]: its body up to the matching `end`, N times.
bool compile_repeat(Compiler* compiler, const std::vector<Command>* commands, size_t* index, size_t end, uint32_t depth)
{
    const Command* command = &(*commands)[*index];
    uint64_t times = 0;
    if (command->words.size() != 2 || !parse_number(command->words[1], 0, BENCH_FRAMES_MAX, &times))
    {
        return fail(compiler, command->line, "usage: repeat N ... end");
    }
    if (depth >= BENCH_REPEAT_DEPTH)
    {
        return fail(compiler, command->line, "repeats nested too deep");
    }
    size_t body = *index + 1;
    size_t close = body;
    uint32_t open = 1;
    for (; close < end; close++)
    {
        const std::string word = lower((*commands)[close].words[0]);
        if (word == "repeat")
        {
            open++;
        }
        else if (word == "end" && --open == 0)
        {
            break;
        }
    }
    if (close >= end)
    {
        return fail(compiler, command->line, "'repeat' without 'end'");
    }
    for (uint64_t i = 0; i < times && !compiler->stopped; i++)
    {
        if (!compile(compiler, commands, body, close, depth + 1))
        {
            return false;
        }
    }
    *index = close;
    return true;
}

bool compile_one(Compiler* compiler, const Command* command)
{
    const std::vector<std::string>& words = command->words;
    const std::string name = lower(words[0]);
    size_t count = words.size();
    Pad* pad = &compiler->pads[compiler->console][compiler->port];
    uint64_t number = 0;

    if (name == "wait")
    {
        if (count != 2 || !parse_number(words[1], 0, BENCH_FRAMES_MAX, &number))
        {
            return fail(compiler, command->line, "usage: wait FRAMES");
        }
        return advance(compiler, number, command->line);
    }
    if (name == "press" || name == "tap")
    {
        uint16_t buttons = 0;
        uint64_t frames = BENCH_PRESS_FRAMES;
        if (!parse_buttons(compiler, command, 1, &buttons, &frames))
        {
            return false;
        }
        uint16_t before = pad->buttons;
        pad->buttons = static_cast<uint16_t>(pad->buttons | buttons);
        emit_pad(compiler);
        if (!advance(compiler, frames, command->line))
        {
            return false;
        }
        pad->buttons = before;
        emit_pad(compiler);
        return true;
    }
    if (name == "hold")
    {
        uint16_t buttons = 0;
        if (!parse_buttons(compiler, command, 1, &buttons, nullptr))
        {
            return false;
        }
        pad->buttons = static_cast<uint16_t>(pad->buttons | buttons);
        emit_pad(compiler);
        return true;
    }
    if (name == "release")
    {
        if (count == 2 && lower(words[1]) == "all")
        {
            pad->buttons = 0;
            std::memset(pad->analog, 0, sizeof(pad->analog));
            emit_pad(compiler);
            return true;
        }
        uint16_t buttons = 0;
        if (!parse_buttons(compiler, command, 1, &buttons, nullptr))
        {
            return false;
        }
        pad->buttons = static_cast<uint16_t>(pad->buttons & ~buttons);
        emit_pad(compiler);
        return true;
    }
    if (name == "analog")
    {
        std::string stick = count == 4 ? lower(words[1]) : "";
        int16_t x = 0;
        int16_t y = 0;
        if ((stick != "left" && stick != "right") || !parse_axis(words[2], &x) || !parse_axis(words[3], &y))
        {
            return fail(compiler, command->line, "usage: analog left|right X Y (-32768..32767)");
        }
        int side = stick == "left" ? 0 : 1;
        pad->analog[side][0] = x;
        pad->analog[side][1] = y;
        emit_pad(compiler);
        return true;
    }
    if (name == "port" || name == "console")
    {
        uint64_t most = name == "port" ? BENCH_PORTS : BENCH_CONSOLES;
        if (count != 2 || !parse_number(words[1], 1, most, &number))
        {
            char usage[64];
            std::snprintf(usage, sizeof(usage), "usage: %s N (1..%llu)", name.c_str(), static_cast<unsigned long long>(most));
            return fail(compiler, command->line, usage);
        }
        if (name == "port")
        {
            compiler->port = static_cast<uint32_t>(number - 1);
        }
        else
        {
            compiler->console = static_cast<uint32_t>(number - 1);
            if (compiler->console + 1 > compiler->script->consoles)
            {
                compiler->script->consoles = compiler->console + 1;
            }
        }
        return true;
    }
    if (name == "bench")
    {
        if (count < 2 || count > 3 || !parse_number(words[1], 1, BENCH_FRAMES_MAX, &number))
        {
            return fail(compiler, command->line, "usage: bench FRAMES [NAME]");
        }
        BenchSegment segment;
        segment.start = compiler->frame;
        segment.frames = number;
        if (count == 3)
        {
            segment.name = words[2];
        }
        else
        {
            char generated[32];
            std::snprintf(generated, sizeof(generated), "bench%zu", compiler->script->segments.size() + 1);
            segment.name = generated;
        }
        compiler->script->segments.push_back(segment);
        return advance(compiler, number, command->line);
    }
    if (name == "load-state" || name == "save-state" || name == "screenshot")
    {
        if (count != 2)
        {
            return fail(compiler, command->line, "usage: " + name + " FILE");
        }
        BenchActionKind kind = name == "load-state"   ? BenchActionKind::load_state
                             : name == "save-state"   ? BenchActionKind::save_state
                                                      : BenchActionKind::screenshot;
        add_action(compiler, kind, command, words[1], "", 0);
        return true;
    }
    if (name == "reset")
    {
        add_action(compiler, BenchActionKind::reset, command, "", "", 0);
        return true;
    }
    if (name == "option")
    {
        if (count != 3)
        {
            return fail(compiler, command->line, "usage: option KEY VALUE");
        }
        add_action(compiler, BenchActionKind::option, command, words[1], words[2], 0);
        return true;
    }
    if (name == "hash" || name == "hash-ram")
    {
        if (count > 2)
        {
            return fail(compiler, command->line, "usage: " + name + " [LABEL]");
        }
        add_action(compiler, name == "hash" ? BenchActionKind::hash : BenchActionKind::hash_ram, command,
                   count == 2 ? words[1] : "", "", 0);
        return true;
    }
    if (name == "expect-hash")
    {
        uint64_t hash = 0;
        if (count != 2 || !parse_hash(words[1], &hash))
        {
            return fail(compiler, command->line, "usage: expect-hash HEX (up to 16 digits)");
        }
        add_action(compiler, BenchActionKind::expect_hash, command, words[1], "", hash);
        return true;
    }
    if (name == "quit")
    {
        compiler->stopped = true;
        return true;
    }
    if (name == "end")
    {
        return fail(compiler, command->line, "'end' without 'repeat'");
    }
    return fail(compiler, command->line, "unknown command '" + words[0] + "'");
}

bool compile(Compiler* compiler, const std::vector<Command>* commands, size_t begin, size_t end, uint32_t depth)
{
    for (size_t i = begin; i < end && !compiler->stopped; i++)
    {
        const Command* command = &(*commands)[i];
        if (lower(command->words[0]) == "repeat")
        {
            if (!compile_repeat(compiler, commands, &i, end, depth))
            {
                return false;
            }
            continue;
        }
        if (!compile_one(compiler, command))
        {
            return false;
        }
    }
    return true;
}

void split_words(const std::string& text, uint32_t line, std::vector<Command>* commands)
{
    Command command;
    command.line = line;
    size_t i = 0;
    while (i < text.size())
    {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r'))
        {
            i++;
        }
        size_t start = i;
        while (i < text.size() && text[i] != ' ' && text[i] != '\t' && text[i] != '\r')
        {
            i++;
        }
        if (i > start)
        {
            command.words.push_back(text.substr(start, i - start));
        }
    }
    if (!command.words.empty())
    {
        commands->push_back(command);
    }
}

}   // namespace

bool bench_button_bit(const std::string& name, uint16_t* bit)
{
    const std::string key = lower(name);
    for (size_t i = 0; i < sizeof(BUTTONS) / sizeof(BUTTONS[0]); i++)
    {
        if (key == BUTTONS[i].name)
        {
            *bit = static_cast<uint16_t>(1u << BUTTONS[i].id);
            return true;
        }
    }
    return false;
}

bool bench_script_parse(const std::string& text, BenchScript* script, std::string* error)
{
    *script = BenchScript{};
    std::vector<Command> commands;
    uint32_t line = 1;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t newline = text.find('\n', start);
        std::string row = text.substr(start, newline == std::string::npos ? std::string::npos : newline - start);
        size_t hash = row.find('#');
        if (hash != std::string::npos)
        {
            row.resize(hash);
        }
        size_t from = 0;
        for (;;)
        {
            size_t semicolon = row.find(';', from);
            split_words(row.substr(from, semicolon == std::string::npos ? std::string::npos : semicolon - from), line,
                        &commands);
            if (semicolon == std::string::npos)
            {
                break;
            }
            from = semicolon + 1;
        }
        if (newline == std::string::npos)
        {
            break;
        }
        start = newline + 1;
        line++;
    }

    Compiler compiler;
    compiler.script = script;
    compiler.error = error;
    if (!compile(&compiler, &commands, 0, commands.size(), 0))
    {
        return false;
    }
    script->frames = compiler.frame;
    return true;
}

void bench_pad_cursor_advance(BenchPadCursor* cursor, const std::vector<BenchPadChange>* changes, uint64_t frame)
{
    while (cursor->next < changes->size() && (*changes)[cursor->next].frame <= frame)
    {
        const BenchPadChange* change = &(*changes)[cursor->next];
        cursor->buttons[change->port] = change->buttons;
        std::memcpy(cursor->analog[change->port], change->analog, sizeof(change->analog));
        cursor->next++;
    }
}
