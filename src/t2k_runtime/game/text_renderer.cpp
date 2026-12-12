#include "render_profile.h"
#include "text_renderer.h"
#include "native_buffers.h"
#include <array>
#include <stdexcept>
namespace tempest2000 {
namespace {
bool negative(uint32_t v){return bool(v&0x80000000u);}
uint32_t absolute(uint32_t v){return negative(v)?0u-v:v;}
uint32_t asr(uint32_t v,unsigned n){return (v>>n)|(negative(v)?0xffffffffu<<(32-n):0u);}
uint32_t multiply(uint32_t a,uint32_t b){const auto q=uint32_t((uint64_t(absolute(a))*absolute(b))>>16);return negative(a)^negative(b)?0u-q:q;}
}
template<class BeginGlyph,class Plot>
static void raster_text(GameMemory& m,int left,int width_limit,int height_limit,BeginGlyph begin_glyph,Plot plot){
 std::array<uint32_t,10>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 const auto font=p[1],page=m.read_long(font);auto size=m.read_long(font+4);
 const auto advance=(multiply(size<<16,p[4])>>16)+2;
 const bool shadow=p[9]==1;
 for(unsigned pass=0;pass<(shadow?2u:1u);++pass){
  auto cursor=p[0],position=p[8];bool terminated=false;
  for(unsigned letter=0;letter<4096;++letter){
   const auto code=m.read_byte(cursor++);if(!code){terminated=true;break;}
   if(code<32)throw std::runtime_error("Unvalidated text character below 32");
   auto source_pixel=m.read_long(font+8+(uint32_t(code)-32)*4);
   auto width_scale=multiply(p[4],size<<16);const auto height_scale=multiply(p[5],size&0xffff0000u);
   const auto total_shear_x=multiply(p[6],size&0xffff0000u),total_shear_y=multiply(p[7],size<<16);
   auto x=(position<<16)-asr(width_scale+total_shear_x,1);
   auto y=(position&0xffff0000u)-asr(height_scale+total_shear_y,1);
   if((int32_t(x)>>16) < left){
    if(!p[4]||negative(p[4]))throw std::runtime_error("Unvalidated nonterminating text trim");
    unsigned trimmed=0;
    do{--size;++source_pixel;width_scale-=p[4];x+=p[4];if(++trimmed>65536)throw std::runtime_error("Unvalidated text trim span");}while((int32_t(x)>>16) < left);
    if(!(size<<16)||negative(size<<16))return; // The actual module stops, not just this glyph.
   }
   const bool drawing_shadow=shadow&&pass==0;
   if(drawing_shadow){x+=p[2];y+=p[3];}
   const auto width=size&0xffffu,height=size>>16;
   if(!width||!height||width>320||height>280)throw std::runtime_error("Unvalidated text glyph size");
   m.issue_blit(BlitTransfer::CopyPixels,width,height);
   begin_glyph();
   auto sx=uint32_t(uint16_t(source_pixel)),sy=uint32_t(uint16_t(source_pixel>>16));
   for(uint32_t row=0;row<height;++row){
    std::span<const uint8_t> rom_row;
    if(page>=GameMemory::cartridge_base && sx+width<=65536)
        rom_row=m.region_bytes(page+(sy*320+sx)*2,width*2);
    for(uint32_t column=0;column<width;++column){
     uint16_t colour=rom_row.empty()?m.read_word(page+((sy&0xffffu)*320+(sx&0xffffu))*2):
         uint16_t(rom_row[2*column]*256+rom_row[2*column+1]);
     const int px=(int32_t(x)>>16)-left,py=int32_t(y)>>16;
     if(colour && unsigned(px)<unsigned(width_limit) && unsigned(py)<unsigned(height_limit)){
      // The retail LFU/shade flags produce black at occupied source pixels,
      // rather than a dimmed copy of the glyph's source colour.
      if(drawing_shadow)colour=0;
      plot(px,py,colour);
     }
     ++sx;x+=p[4];y+=p[7];
    }
    sx=(sx-width)&0xffffu;sy=(sy+1)&0xffffu;x+=p[6]-width_scale;y+=p[5]-total_shear_y;
   }
   position+=advance;
  }
  if(!terminated)throw std::runtime_error("Unterminated native text");
 }
}

void render_text_surface(GameMemory& m,TextSurface surface){
 profile::Timer timer(profile::text);
 const size_t cells=size_t(surface.width)*surface.height;
 if(surface.width<=0 || surface.height<=0 || cells>surface.pixels.size()/2 || surface.pixels.size()!=2*cells ||
    (!surface.coverage.empty() && surface.coverage.size()!=cells))
     throw std::invalid_argument("Invalid text surface dimensions");
 raster_text(m,surface.left,surface.width,surface.height,[]{},[&](unsigned x,unsigned y,uint16_t colour){
     surface.put(x,y,colour);
 });
}
void render_text(GameMemory& m,GameAddress fb){
 profile::Timer timer(profile::text);
 if((fb&7)||uint64_t(fb)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated text framebuffer");
 TextSurface surface;
 const bool direct=m.native_buffers && m.read_long(m.read_long(0xf03f64))>=GameMemory::cartridge_base;
 raster_text(m,0,384,280,[&]{
     // A blitter wait can present or snapshot the page. Acquire a fresh
     // write view after every wait so captured coverage remains immutable.
     if(direct)surface=m.native_buffers->text_surface(m,fb);
 },[&](unsigned x,unsigned y,uint16_t colour){
     if(surface.pixels.empty())m.write_word(fb+(384*y+x)*2,colour);
     else surface.put(x,y,colour);
 });
 if(direct)m.native_buffers->end_text(fb);
}
}
