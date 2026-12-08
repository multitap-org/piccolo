// FILE MANAGER's layout: two panes on the desktop, one list on a phone, the X1 and small screens.

#include <cstdint>
#include <cstdio>

#include "file_manager_layout.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static bool one(bool page_mode, float width, float height, int32_t scale)
{
    return file_manager_layout_for(page_mode, width, height, scale) == FileManagerLayout::one_list;
}

int main()
{
    check(!one(false, 1920.0f, 1080.0f, 2), "desktop 1920 x 1080, block 2: two panes");
    check(!one(false, 1280.0f, 720.0f, 2), "desktop 1280 x 720, block 2: two panes");
    check(one(false, 1280.0f, 720.0f, 3), "1280 x 720 at block 3 (the X1's size): one list");
    check(one(true, 1920.0f, 1080.0f, 2), "page mode (the phone UI, the X1): one list, whatever the size");
    check(one(true, 1080.0f, 2340.0f, 5), "a phone upright: one list");
    check(!one(false, 1136.0f, 648.0f, 2), "just room for the window and its margins: two panes");
    check(one(false, 1134.0f, 648.0f, 2), "two pixels narrower: one list");
    check(one(false, 1136.0f, 646.0f, 2), "two pixels shorter: one list");
    check(!one(false, 568.0f, 324.0f, 0), "a scale under 1 counts as 1");
    if (g_failures == 0)
    {
        std::printf("file manager layout: all checks passed\n");
        return 0;
    }
    return 1;
}
