// Checks piccolo_bench's script (bench_script.h) with no core: the frames
// each command takes, the pads by frame (press, hold, release, analog, ports,
// consoles), repeats, the actions and measured stretches, and the errors.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <string>

#include "bench_script.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint16_t B = 1u << 0, START = 1u << 3, RIGHT = 1u << 7, A = 1u << 8, L2 = 1u << 12;

// A console's port at a frame, played from frame 0.
static uint16_t buttons_at(const BenchScript* script, uint32_t console, uint32_t port, uint64_t frame)
{
    BenchPadCursor cursor;
    for (uint64_t f = 0; f <= frame; f++)
    {
        bench_pad_cursor_advance(&cursor, &script->pads[console], f);
    }
    return cursor.buttons[port];
}

static bool parses(const char* text, BenchScript* script)
{
    std::string error;
    bool ok = bench_script_parse(text, script, &error);
    if (!ok)
    {
        std::printf("  (%s)\n", error.c_str());
    }
    return ok;
}

static bool fails_at(const char* text, const char* line)
{
    BenchScript script;
    std::string error;
    return !bench_script_parse(text, &script, &error) && error.rfind(line, 0) == 0;
}

int main()
{
    {
        BenchScript script;
        check(parses("wait 10\npress start\nwait 4", &script), "a plain script parses");
        check(script.frames == 20, "wait and press take their frames (10 + 6 + 4)");
        check(buttons_at(&script, 0, 0, 9) == 0, "nothing before the press");
        check(buttons_at(&script, 0, 0, 10) == START, "START from the press's frame");
        check(buttons_at(&script, 0, 0, 15) == START, "held 6 frames");
        check(buttons_at(&script, 0, 0, 16) == 0, "let go after them");
        check(script.consoles == 1, "one console unless named");
        check(script.segments.empty(), "no bench, no stretches");
    }
    {
        BenchScript script;
        check(parses("hold right; press A b 3 ; release right ; wait 2", &script), "';' splits commands, any case");
        check(script.frames == 5, "press with a count takes it");
        check(buttons_at(&script, 0, 0, 0) == (RIGHT | A | B), "a press adds to what's held");
        check(buttons_at(&script, 0, 0, 3) == 0, "release right after the press: nothing");
    }
    {
        BenchScript script;
        check(parses("hold l2\nrelease all", &script), "release all parses");
        check(script.pads[0].size() == 1 && script.pads[0][0].buttons == 0, "two changes at one frame: the last wins");
        check(parses("hold l2\nwait 1\nrelease all", &script) && buttons_at(&script, 0, 0, 0) == L2,
              "a hold lasts until released");
    }
    {
        BenchScript script;
        check(parses("port 2\nhold a\nconsole 2\nport 1\nhold start\nwait 1", &script), "ports and consoles");
        check(script.consoles == 2, "console 2 makes two");
        check(buttons_at(&script, 0, 1, 0) == A, "console 1 port 2");
        check(buttons_at(&script, 0, 0, 0) == 0, "console 1 port 1 untouched");
        check(buttons_at(&script, 1, 0, 0) == START, "console 2 port 1");
    }
    {
        BenchScript script;
        check(parses("analog left -32768 32767\nwait 1", &script), "analog parses");
        BenchPadCursor cursor;
        bench_pad_cursor_advance(&cursor, &script.pads[0], 0);
        check(cursor.analog[0][0][0] == -32768 && cursor.analog[0][0][1] == 32767, "the stick's x and y");
    }
    {
        BenchScript script;
        check(parses("repeat 3\n  press a 2\n  repeat 2\n    wait 1\n  end\nend\nbench 100 fight\nbench 50", &script),
              "nested repeats");
        check(script.frames == 3 * (2 + 2) + 150, "repeats multiply their frames");
        check(buttons_at(&script, 0, 0, 4) == A, "the second round presses again");
        check(script.segments.size() == 2, "two stretches");
        check(script.segments[0].name == "fight" && script.segments[0].start == 12 && script.segments[0].frames == 100,
              "a named stretch where it starts");
        check(script.segments[1].name == "bench2" && script.segments[1].start == 112, "an unnamed one gets a name");
    }
    {
        BenchScript script;
        check(parses("wait 5 # boot\nload-state a.state\nhash title\nexpect-hash 0xDEADbeef\noption k v\nwait 1\n"
                     "screenshot s.png\nconsole 2\nreset\nsave-state b.state",
                     &script),
              "actions parse");
        check(script.actions.size() == 7, "seven actions");
        check(script.actions[0].kind == BenchActionKind::load_state && script.actions[0].frame == 5 &&
                  script.actions[0].text == "a.state" && script.actions[0].line == 2,
              "load-state at its frame, with its line");
        check(script.actions[2].number == 0xdeadbeefull, "expect-hash's number");
        check(script.actions[3].text == "k" && script.actions[3].value == "v", "option's key and value");
        check(script.actions[4].frame == 6, "an action after a wait is at the later frame");
        check(script.actions[5].console == 1 && script.actions[5].kind == BenchActionKind::reset, "console 2's reset");
    }
    {
        BenchScript script;
        check(parses("wait 3\nquit\nwait 100", &script) && script.frames == 3, "quit stops the script");
        check(parses("", &script) && script.frames == 0, "an empty script");
    }
    check(fails_at("wait 1\nfly", "line 2"), "an unknown command, with its line");
    check(fails_at("press", "line 1"), "press needs a button");
    check(fails_at("press start banana", "line 1"), "an unknown button");
    check(fails_at("wait -3", "line 1"), "a negative wait");
    check(fails_at("repeat 2\nwait 1", "line 1"), "repeat without end");
    check(fails_at("wait 1\nend", "line 2"), "end without repeat");
    check(fails_at("port 5", "line 1"), "a port out of range");
    check(fails_at("console 3", "line 1"), "a console out of range");
    check(fails_at("analog up 1 2", "line 1"), "analog needs left or right");
    check(fails_at("expect-hash xyz", "line 1"), "a hash that isn't hex");
    check(fails_at("bench 0", "line 1"), "an empty stretch");
    check(fails_at("repeat 100000\nwait 100000\nend", "line 2"), "a script far too long");

    if (g_failures == 0)
    {
        std::printf("bench script: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
