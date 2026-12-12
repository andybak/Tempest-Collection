#include "feedback_renderer.h"
#include "native_buffers.h"
#include "feedback_pass.h"
#include <array>
#include <algorithm>
#include <bit>
#include <stdexcept>
namespace tempest2000 {
namespace {
struct PixelLayout {uint32_t width,bytes;};
PixelLayout layout(uint32_t flags){
 if(flags&~0x7e38u)throw std::runtime_error("Unvalidated ripple pixel flags");
 const auto width_bits=flags&0x7e00u,pixel_bits=flags&0x38u;
 const auto width=width_bits==0x4200u?320u:width_bits==0x4400u?384u:0u;
 const auto bytes=pixel_bits==0x18u?1u:pixel_bits==0x20u?2u:0u;
 if(!width||!bytes)throw std::runtime_error("Unvalidated ripple pixel layout");
 return {width,bytes};
}
uint32_t wave(GameMemory&m,uint32_t phase,uint32_t amplitude){
 return (amplitude&0xffffu)*m.read_byte(0x30000+((phase>>16)&255u));
}
void copy_pixel(GameMemory&m,GameAddress source,GameAddress dest,uint32_t size){
 if(size==2 && m.native_buffers && m.native_buffers->transfer(m,source,dest))return;
 if(size==1)m.write_byte(dest,m.read_byte(source));else m.write_word(dest,m.read_word(source));
}
}
void render_ox_ground_plane(GameMemory& m,GameAddress framebuffer) {
    constexpr GameAddress in=0xf03f60;
    const auto texture=m.read_long(in),horizon=m.read_long(in+4),offset=m.read_long(in+8);
    const auto front=std::bit_cast<int32_t>(m.read_long(in+12)),back=std::bit_cast<int32_t>(m.read_long(in+16));
    const auto x_center=m.read_long(in+20),phase=m.read_long(in+24);
    const int height=(m.read_long(0xf03fd0)&32)?280:240;
    const auto front_line=(uint32_t(front)+(uint32_t(height/2)<<16))>>16;
    const auto back_line=(uint32_t(horizon?int64_t(back)*65536/horizon:0)+(uint32_t(height/2)<<16))>>16;
    const bool from_top=int16_t(front_line)<int32_t(back_line);
    const auto distance=front<0?0u-uint32_t(front):uint32_t(front);
    const auto multiply=[](uint32_t a,uint32_t b){return uint32_t(uint64_t(a)*b>>16);};
    std::array<GroundRow,128> rows;
    for(unsigned line=0;line<128;++line) {
        const auto z=distance/(128-line);
        if(std::bit_cast<int32_t>(z-horizon)>=0)continue;
        const auto scale=multiply(0x4000-8*m.read_byte(0x30000+((phase+(z>>11))&255)),z);
        const auto shade=multiply(0x7fffff,z);
        const auto attenuation=horizon?uint32_t((uint64_t(shade)<<16)/horizon):0xffffffffu;
        const auto row=offset+multiply(0xff000,z);
        rows[line]={int32_t(x_center-multiply(0x300000,z)),scale,row,int8_t(uint8_t((0u-attenuation)>>16))};
    }
    const bool resident=m.native_buffers && m.native_buffers->ground_plane(m,framebuffer,texture,rows,height,from_top);
    if(resident && !m.tracks_gpu_time())return;
    for(unsigned line=0;line<rows.size();++line){
        const auto& r=rows[line];
        if(r.light==256)continue;
        m.issue_blit(BlitTransfer::CopyPixels,384,1);
        if(resident)continue;
        const auto phase=r.row&0xffffff;
        const auto src_y=(phase>=0x7fffff?phase-0x7fffff:0x7fffff-phase)>>16;
        auto src_x=uint32_t(r.x);
        const auto dest=framebuffer+(from_top?line:height-1-line)*768;
        for(unsigned x=0;x<384;++x,src_x+=r.step) {
            const int sx=int16_t(src_x>>16);
            if(sx<0 || sx>=320)continue;
            const auto colour=m.read_word(texture+2*(src_y*320+sx));
            const auto luminance=std::clamp(int(colour&255)+r.light,0,255);
            m.write_word(dest+2*x,uint16_t((colour&0xff00)|luminance));
        }
    }
}
void render_ripple_warp(GameMemory&m,GameAddress fb,bool vertical){
 std::array<uint32_t,7>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 const auto src=vertical?PixelLayout{384,1}:layout(m.read_long(0xf03ff4));
 const auto dst=vertical?PixelLayout{384,1}:layout(m.read_long(0xf03ff0));
 if(src.bytes!=dst.bytes)throw std::runtime_error("Unvalidated ripple pixel conversion");
 if((fb&7)||uint64_t(fb)+384*280*dst.bytes>GameMemory::ram_size)throw std::runtime_error("Unvalidated ripple framebuffer");
 auto left=p[1],right=p[3];
 const bool pal=!vertical&&(m.read_long(0xf03fd0)&32u);
 const auto scans=vertical?384u:pal?280u:240u,span=vertical?240u:384u;
 auto source_row=(pal?229u:239u)<<16;const auto row_step=pal?0xc000u:0x10000u;
 for(uint32_t line=0;line<scans;++line){
  const auto first=0x10000u+wave(m,left,p[2]);
  const auto last=(vertical?0xf00000u:0x1400000u)-wave(m,right,p[4]);
  const auto step=(last-first)/span;
  // StretchLine zeroes both integer increment and initial fraction. Only
  // the low fractional step survives, including its original truncation.
  const auto start=first>>16;const auto fraction_step=step&0xffffu;
  m.issue_blit(BlitTransfer::CopyPixels,span,1);
  for(uint32_t pixel=0;pixel<span;++pixel){
   const auto sample=start+((uint64_t(pixel)*fraction_step)>>16);
   const auto sx=vertical?383u-line:sample,sy=vertical?sample:source_row>>16;
   const auto dx=vertical?383u-line:pixel,dy=vertical?pixel:scans-1-line;
   copy_pixel(m,p[0]+uint32_t((uint64_t(sy)*src.width+sx)*src.bytes),fb+(dy*dst.width+dx)*dst.bytes,src.bytes);
  }
  source_row-=row_step;left+=p[5];right+=p[6];
 }
}
void render_antelope_pattern(GameMemory&m,GameAddress fb,uint32_t selector){
 if(selector==1||selector==2||selector==3||selector==4||selector==6)throw std::runtime_error("Unreconstructed antelope pattern selector");
 if(uint64_t(fb)+384*280>GameMemory::ram_size)throw std::runtime_error("Unvalidated pattern framebuffer");
 std::array<uint32_t,6>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 if(selector!=0){
  auto yphase=p[3],ystep=p[1];
  for(uint32_t y=0;y<240;++y){auto xphase=p[2],xstep=p[0];
   for(uint32_t x=0;x<384;++x){
    const auto a=m.read_byte(0x30000+((xphase>>16)&255u)),b=m.read_byte(0x30000+((yphase>>16)&255u));
    m.write_byte(fb+y*384+x,uint8_t((uint32_t(a)*b)>>8));xphase+=xstep;xstep+=p[4];
   }
   ystep+=p[5];yphase+=ystep;
  }
  return;
 }
 const auto imult=[](uint32_t a,uint32_t b){return uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(a)))*int32_t(std::bit_cast<int16_t>(uint16_t(b))));};
 const auto asr13=[](uint32_t v){return (v>>13)|((v&0x80000000u)?0xfff80000u:0u);};
 auto cy=p[1];
 for(uint32_t y=0;y<280;++y){auto cx=p[0];
  for(uint32_t x=0;x<384;++x){auto xi=p[2],yi=p[3];uint32_t count=0;
   do{
    const auto cross=asr13(imult(xi,yi)),sx=asr13(imult(xi,xi)),sy=asr13(imult(yi,yi));
    yi=cross+cross+cy;xi=sx-sy+cx;++count;
    if((254u-count)&0x80000000u)break;
    if((0x8000u-(sx+sy))&0x80000000u)break;
   }while(true);
   m.write_byte(fb+y*384+x,uint8_t(count));cx+=p[4];
  }
  cy+=p[5];
 }
}

void render_scale_rotate(GameMemory&m,GameAddress fb,bool history){
 std::array<uint32_t,10>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 const auto src=layout(m.read_long(0xf03ff4)),dst=layout(m.read_long(0xf03ff0));
 const auto width=p[1],height=p[2],dx=p[8]&65535u,dy=p[8]>>16;
 if(!width||!height||width>384||height>280||dx+width>dst.width||dy+height>280||src.bytes!=dst.bytes)throw std::runtime_error("Unvalidated scale/rotate rectangle");
 const auto neg=[](uint32_t v){return bool(v&0x80000000u);};
 const auto mag=[&](uint32_t v){return neg(v)?0u-v:v;};
 const auto mul=[&](uint32_t a,uint32_t b){const auto q=uint32_t((uint64_t(mag(a))*mag(b))>>16);return neg(a)^neg(b)?0u-q:q;};
 const auto div=[&](uint32_t a,uint32_t b){const auto q=mag(a)/b;return neg(a)?0u-q:q;};
 const auto half=[&](uint32_t v){return (v>>1)|(v&0x80000000u);};
 const auto sine=(uint32_t(m.read_byte(0x30000+(p[5]&255u)))-128u)<<8;
 const auto cosine=(uint32_t(m.read_byte(0x30000+((p[5]+64)&255u)))-128u)<<8;
 const auto scaled_x=((width&65535u)*(p[3]&65535u))<<8,scaled_y=((height&65535u)*(p[4]&65535u))<<8;
 const auto xx=mul(scaled_x,cosine),xy=mul(scaled_x,sine),yx=0u-mul(scaled_y,sine),yy=mul(scaled_y,cosine);
 const auto incx=div(xx,width),incy=div(xy,width),stepx=div(yx,height)-xx,stepy=div(yy,height)-xy;
 auto x=p[6]-half(xx)-half(yx),y=p[7]-half(xy)-half(yy);
 m.issue_blit(BlitTransfer::CopyPixels,width,height);

 const FeedbackWalk walk{x,y,incx,incy,stepx+width*incx,stepy+width*incy};
 const auto raw_delta=p[9]&0xffffffu;
 const auto delta=int64_t(raw_delta&0x800000u?int32_t(raw_delta|0xff000000u):int32_t(raw_delta));
 if(history && width==384 && dx==0 && dy==0 && src.bytes==2 && src.width==384 && dst.width==384){
    const FeedbackMap map{int32_t(incx)/65536.,int32_t(incy)/65536.,int32_t(x)/65536.,int32_t(y)/65536.,delta/65536.,int32_t(walk.row_x),int32_t(walk.row_y)};
    if(m.history_pass(p[0],fb,height,map))return;
 }
 if(m.native_buffers && src.bytes==2 && src.width==384 && dst.width==384 &&
    m.native_buffers->affine(m,p[0],fb,width,height,dx,dy,walk,int(delta)))return;
 walk.visit(width,height,[&](unsigned row,unsigned column,uint32_t fixed_x,uint32_t fixed_y){
    const auto sx=fixed_x>>16,sy=fixed_y>>16;
    const auto source=p[0]+(sy*src.width+sx)*src.bytes,dest=fb+((dy+row)*dst.width+dx+column)*dst.bytes;
    if(!p[9])copy_pixel(m,source,dest,src.bytes);
    else{
     const auto colour=src.bytes==1?uint32_t(m.read_byte(source)):uint32_t(m.read_word(source));
     const auto intensity=std::clamp((int64_t((colour&255u)<<16)+delta)>>16,int64_t(0),int64_t(255));
     const auto shaded=(colour&0xff00u)|uint32_t(intensity);
     if(dst.bytes==1)m.write_byte(dest,uint8_t(shaded));else m.write_word(dest,uint16_t(shaded));
    }
 });
}

}
