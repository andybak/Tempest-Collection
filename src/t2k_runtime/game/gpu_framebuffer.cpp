#include "native_buffers.h"
#include <stdexcept>

namespace tempest2000 {
void clear_vector_framebuffer(GameMemory& memory, GameAddress screen, uint32_t system_flags) {
    if (screen & 7) throw std::runtime_error("Unvalidated unaligned vector framebuffer");
    constexpr uint32_t width = 384;
    const uint32_t height = system_flags & 0x20 ? 280 : 240;
    if (uint64_t(screen) + width * height * 2 > GameMemory::ram_size)
        throw std::runtime_error("Unvalidated vector framebuffer outside RAM");
    // The original GPU programs a zero-pattern, phrase-mode blitter rectangle.
    // Keep the PAL rows and original 16-bit storage, including offscreen rows.
    if(memory.native_buffers){memory.native_buffers->finish_queued(memory);memory.native_buffers->clear(screen,height);}
    memory.issue_blit(BlitTransfer::FillPhrases,width,height);
    memory.clear_ram_longs(screen,width*height/2);
}
void copy_framebuffer_rectangle(GameMemory& memory,GameAddress source,GameAddress dest,
    FramebufferRectangle rectangle,FramebufferCopy mode){
 const auto source_width=mode==FramebufferCopy::picture?320u:384u;
 const bool merge=mode==FramebufferCopy::transparent_screen;
 const auto& r=rectangle;
 if(!r.width||!r.height||uint32_t(r.source_x)+r.width>source_width||uint32_t(r.dest_x)+r.width>384u||uint32_t(r.source_y)+r.height>280u||uint32_t(r.dest_y)+r.height>280u)
  throw std::runtime_error("Unvalidated framebuffer copy rectangle");
 memory.issue_blit(BlitTransfer::CopyPixels,r.width,r.height);
 for(uint32_t row=0;row<r.height;++row)for(uint32_t column=0;column<r.width;++column){
  const auto source_pixel=source+((uint32_t(r.source_y)+row)*source_width+r.source_x+column)*2;
  const auto dest_pixel=dest+((uint32_t(r.dest_y)+row)*384+r.dest_x+column)*2;
  if(memory.native_buffers && memory.native_buffers->transfer(memory,source_pixel,dest_pixel,merge))continue;
  const auto colour=memory.read_word(source_pixel);
  if(colour||!merge)memory.write_word(dest+((uint32_t(r.dest_y)+row)*384+r.dest_x+column)*2,colour);
 }
 memory.wait_for_cpu_blit();
}

}
