#pragma once
#include "game_memory.h"

namespace tempest2000 {
// Retail llama selector 0 (undraw). This boundary is the completed operation,
// not GPU register state, asynchronous scheduling, or a host presentation clear.
void clear_vector_framebuffer(GameMemory&, GameAddress screen, uint32_t system_flags);
struct FramebufferRectangle {uint16_t source_x,source_y,width,height,dest_x,dest_y;};
// Completed retail CopyBlock/MergeBlock storage, before device scheduling.
enum class FramebufferCopy { picture, screen, transparent_screen };
void copy_framebuffer_rectangle(GameMemory&,GameAddress source,GameAddress dest,
                                FramebufferRectangle,FramebufferCopy mode);
}
