#pragma once
#include "condition_codes.h"
#include "game_memory.h"
#include <array>
namespace tempest2000 {
struct DisplayListResult {GameAddress destination,link_cursor;ConditionCodes flags;};
DisplayListResult append_bitmap_object(GameMemory&,GameAddress destination,GameAddress link_cursor,
    GameAddress data,const std::array<uint16_t,6>& fields);
DisplayListResult append_display_stops(GameMemory&,GameAddress destination,GameAddress link_cursor,ConditionCodes);
DisplayListResult build_display_list(GameMemory&,ConditionCodes);
struct FramePublication {GameAddress list_cursor;bool swapped;ConditionCodes flags;};
FramePublication publish_frame_buffers(GameMemory&,ConditionCodes);
FramePublication prepare_frame_display(GameMemory&,ConditionCodes);
DisplayListResult initialize_display_lists(GameMemory&);
}
