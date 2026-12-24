// Checks the sizes and speeds the windows write (bytes_text.h) and FILTER's
// rule (file_name_filter.h).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>

#include "bytes_text.h"
#include "file_name_filter.h"
#include "test_check.h"

static bool size_is(uint64_t bytes, const char* words)
{
    char text[32] = {};
    bytes_text(bytes, text, sizeof(text));
    return std::strcmp(text, words) == 0;
}

int main()
{
    check(size_is(0, "0 B"), "nothing");
    check(size_is(1023, "1023 B"), "bytes");
    check(size_is(1024, "1 KB"), "a KB");
    check(size_is(1025, "2 KB"), "KB are rounded up");
    check(size_is(8 * 1024 * 1024, "8.0 MB"), "MB");
    check(size_is(3ull * 1024 * 1024 * 1024 / 2, "1.5 GB"), "GB");
    char text[32] = {};
    kbps_text(95000, text, sizeof(text));
    check(std::strcmp(text, "95.0 MBIT/S") == 0, "a speed");

    check(file_name_matches("Metroid Fusion.gba", ""), "an empty filter matches everything");
    check(file_name_matches("Metroid Fusion.gba", "FUSION"), "any case, anywhere in the name");
    check(!file_name_matches("Metroid Fusion.gba", "zero"), "not in the name");
    return test_result("bytes text OK");
}
