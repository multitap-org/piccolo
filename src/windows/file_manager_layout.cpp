#include "file_manager_layout.h"

FileManagerLayout file_manager_layout_for(bool page_mode, float screen_width, float screen_height, int32_t scale)
{
    if (page_mode)
    {
        return FileManagerLayout::one_list;
    }
    float block = static_cast<float>(scale < 1 ? 1 : scale);
    bool wide = screen_width >= (FILE_MANAGER_WIDTH + FILE_MANAGER_MARGIN_X) * block;
    bool tall = screen_height >= (FILE_MANAGER_HEIGHT + FILE_MANAGER_MARGIN_Y) * block;
    return wide && tall ? FileManagerLayout::two_panes : FileManagerLayout::one_list;
}
