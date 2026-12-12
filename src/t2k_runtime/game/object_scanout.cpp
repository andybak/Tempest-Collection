#include "render_profile.h"
#include "object_scanout.h"
#include "photon_field.h"
#include "native_buffers.h"
#include "render_workers.h"
#include <exception>
#include <vector>
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace tempest2000 {
uint16_t offset_jaguar_colour(uint16_t background,uint16_t offset) {
    const auto add=[](unsigned a,unsigned b,unsigned sign) {
        const auto delta=int(b^sign)-int(sign);
        return unsigned(std::clamp(int(a)+delta,0,int(2*sign-1)));
    };
    return uint16_t(add(background>>12,offset>>12,8)<<12 |
                    add((background>>8)&15,(offset>>8)&15,8)<<8 |
                    add(background&255,offset&255,128));
}

namespace {
// (collection) What one line's bitmaps write besides the line itself: its cells' sources, the side columns and the
// mixed (layered / blended) cells. scan_jaguar_frame gives each band of lines its own (see there).
struct ScanContext {
    std::span<GameAddress> line,sides;
    std::vector<uint32_t>* mixed=nullptr;
    std::vector<uint32_t>* quads=nullptr;   // where this context's layered entries start (their first word is a token)
    bool parallel=false,fallback=false;     // parallel: a composite that would read a page back sets fallback instead
};
constexpr GameAddress layered_token=0x20000000u,mixed_token=0x80000000u;   // = native_buffers.cpp's layered / mixed_cell
// The bitmap object's pixels for this line; the object's own pointer update is the caller's (advance_bitmap).
void bitmap(GameMemory& m,ScanContext& ctx,GameAddress object,uint32_t high,
            const JaguarPalette& palette,JaguarLine& line,int horizontal_offset) {
    const auto mix=[&](GameAddress dest,uint16_t back,GameAddress source,uint16_t colour,bool transparent,bool modified,bool reflected){
        if(ctx.parallel && !m.native_buffers->composite_is_local(dest,back,source,transparent,modified,*ctx.mixed)){
            ctx.fallback=true;return dest;
        }
        const auto before=ctx.mixed->size();
        const auto result=m.native_buffers->composite(dest,back,source,colour,transparent,modified,reflected,*ctx.mixed,&m);
        if(ctx.quads && (result&layered_token) && ctx.mixed->size()==before+4)ctx.quads->push_back(uint32_t(before));
        return result;
    };
    const auto control=m.read_long(object+8),geometry=m.read_long(object+12);
    const auto depth=(geometry>>12)&7;
    if(depth>4)throw std::runtime_error("Unexpected true-colour Jaguar bitmap");
    const unsigned bits=1u<<depth,per_phrase=64/bits;
    const auto pitch=(geometry>>15)&7,stride=(geometry>>18)&1023;
    const auto phrases=((control&63)<<4)|(geometry>>28);
    const auto base_index=(control>>5)&(256-(1u<<std::min(bits,8u)));
    const auto start_pixel=((control>>17)&63)/bits;
    const auto data=(high>>8)&0xfffff8;
    const bool reflected=control&0x2000,modified=control&0x4000,transparent=control&0x8000;
    int x=int((geometry&4095)^2048)-2048+horizontal_offset;
    if(!ctx.sides.empty() && bits==16 && pitch==1 && stride==96 && !reflected && phrases>=64)
        m.native_buffers->extend_line(data,x,start_pixel,phrases*per_phrase-start_pixel,horizontal_offset,ctx.sides);
    const bool hud=horizontal_offset && bits==16 && data>=GameMemory::hud_sheet &&
        data<GameMemory::hud_sheet+2*m.hud_anchors.size();
    // Android composites contiguous 16-bit playfield rows from RAM. Resolve
    // page ownership once per row, including the transparent overlay.
    // The high-score artwork and lettering occupy the transparent third bitmap.
    const bool score_sheet=m.native_buffers && m.native_buffers->score_sprite_feed &&
                           data>=0x50000 && data<0x50000+384*280*2;
    std::span<const uint8_t> occupied;
    if(m.scanout_read && !ctx.line.empty() && bits==16 && pitch==1 && !reflected && !modified && !hud &&
       m.native_buffers->scan_row_detail(data,phrases*4,occupied)){
        const auto bytes=m.ram_bytes(data,phrases*8);
        const int first=std::max(int(start_pixel),int(start_pixel)-x);
        const int last=std::min(int(phrases*4),int(ctx.line.size())-x+int(start_pixel));
        for(int i=first;i<last;++i){
            const int col=x+i-int(start_pixel);
            const auto colour=uint16_t(bytes[2*i]*256+bytes[2*i+1]);
            const auto source=((!occupied.empty() && occupied[i]) || (score_sheet && colour))?data+2*i:0;
            if(transparent && !colour && !source)continue;
            auto& dest=ctx.line[col];
            if(!ctx.sides.empty()){
                auto& behind=ctx.sides[col];
                if(!dest && source && transparent)dest=behind;
                if(!transparent || colour || dest==behind)behind=0;
            }
            dest=transparent && source && (dest || line[col])?
                mix(dest,line[col],source,colour,true,false,false):source;
            if(!transparent || colour)line[col]=colour;
        }
    }else for(unsigned phrase=0;phrase<phrases;++phrase) {
        const auto address=data+8*phrase*pitch;
        const uint64_t packed=(uint64_t(m.read_long(address))<<32)|m.read_long(address+4);
        for(unsigned i=phrase?0:start_pixel;i<per_phrase;++i,x+=reflected?-1:1) {
            // The OP's reflected span stops before column zero, even when
            // that column would hold the last pixel of a complete phrase.
            const auto source=address+2*i;
            const auto cell=(source-GameMemory::hud_sheet)/2;
            const int dest_x=hud && cell<m.hud_anchors.size()?x+m.hud_anchors[cell]*horizontal_offset:x;
            if(dest_x<0 || dest_x>=int(line.size()) || (reflected && x==horizontal_offset))continue;
            const auto pixel=unsigned(packed>>((per_phrase-i-1)*bits))&((1u<<bits)-1);
            const auto colour=bits==16?uint16_t(pixel):palette[base_index|pixel];
            if(unsigned(dest_x)<ctx.line.size()){
                const bool native=bits==16 && (m.native_buffers->detailed(source) || (score_sheet && pixel));
                if(!transparent || pixel || native){
                    auto& dest=ctx.line[dest_x];
                    if(!ctx.sides.empty()){
                        auto& behind=ctx.sides[dest_x];
                        if(!dest && native && transparent && !modified)dest=behind;
                        if(!transparent || pixel || dest==behind)behind=0;
                    }
                    if(!native && !modified)dest=0;
                    else dest=mix(dest,line[dest_x],native?source:0,colour,transparent,modified,reflected);
                }
            }
            if(transparent&&!pixel)continue;
            line[dest_x]=modified?offset_jaguar_colour(line[dest_x],colour):colour;
        }
    }
}
// The bitmap object after drawing a line: its data pointer one stride on, one line fewer left.
void advance_bitmap(GameMemory& m,GameAddress object,uint32_t high,uint32_t low){
    const auto stride=(m.read_long(object+12)>>18)&1023,data=(high>>8)&0xfffff8;
    m.write_long(object,((data+8*stride)<<8)|(high&0x7ff));
    m.write_long(object+4,low-0x4000);
}
struct LineObject { GameAddress object; uint32_t high; };
// (collection) scan_jaguar_frame's working lists, kept between frames (the main thread's)
std::vector<LineObject> scan_objects_;
std::vector<uint32_t> scan_first_;
std::array<std::vector<uint32_t>,3> band_mixed_,band_quads_;
// The list walk for one line (compose_jaguar_line's), with each bitmap drawn by `draw`.
template<class Draw> GameAddress walk_line(GameMemory& m,GameAddress list,uint16_t vc,Draw&& draw){
    auto object=list;
    for(unsigned visits=0;visits<1024;++visits){
        const auto high=m.read_long(object),low=m.read_long(object+4);
        const auto y=(low>>3)&2047;
        const auto link=(list&0xc00000u)|((high&0x7ff)<<11)|((low>>21)&0x7f8);
        switch(low&7){
        case 0:
            if(vc>=y && ((low>>14)&1023)){draw(object,high);advance_bitmap(m,object,high,low);}
            object=link;break;
        case 2:
            if(y==2047||y==vc)return object+8;
            object+=8;break;
        case 3:{
            const auto condition=(low>>14)&7;
            if(condition>2)throw std::runtime_error("Unexpected Jaguar branch condition");
            const bool take=condition==0?(vc==y||y==2047):condition==1?y>vc:y<vc;
            object=take?link:object+8;break;
        }
        case 4:return 0;
        default:throw std::runtime_error("Unexpected Jaguar display object");
        }
    }
    throw std::runtime_error("Jaguar scanline did not reach its stop object");
}
}
JaguarRgb decode_jaguar_colour(uint16_t cry) {
    // Full-intensity RGB primaries, indexed by the two chroma nibbles.
    // Measured once from BigPEmu's CRY display conversion. Intermediate
    // intensities use integer division, including the full-scale endpoint.
    static constexpr std::array<uint32_t,256> chroma={
        0x0000ff,0x0011ff,0x0022ff,0x0033ff,0x0044ff,0x0055ff,0x0066ff,0x0077ff,
        0x0088ff,0x0099ff,0x00aaff,0x00bbff,0x00ccff,0x00ddff,0x00eeff,0x00ffff,
        0x2200ff,0x2213ff,0x2226ff,0x2239ff,0x224dff,0x2260ff,0x2273ff,0x2286ff,
        0x229aff,0x22adff,0x22c0ff,0x22d3ff,0x22e7ff,0x22faff,0x13fff0,0x00ffdd,
        0x4400ff,0x4415ff,0x442bff,0x4440ff,0x4456ff,0x446bff,0x4481ff,0x4496ff,
        0x44acff,0x44c1ff,0x44d7ff,0x44ecff,0x40fffc,0x2bffe6,0x15ffd0,0x00ffbb,
        0x6600ff,0x6617ff,0x662fff,0x6647ff,0x665fff,0x6677ff,0x668eff,0x66a6ff,
        0x66beff,0x66d6ff,0x66eeff,0x5ffff8,0x47ffe0,0x2fffc8,0x17ffb1,0x00ff99,
        0x8700ff,0x871aff,0x8734ff,0x874eff,0x8768ff,0x8782ff,0x879cff,0x87b6ff,
        0x87d0ff,0x87eaff,0x82fff9,0x68ffdf,0x4effc5,0x34ffab,0x1aff91,0x00ff77,
        0xa900ff,0xa91cff,0xa938ff,0xa955ff,0xa971ff,0xa98dff,0xa9aaff,0xa9c6ff,
        0xa9e2ff,0xaaffff,0x8dffe3,0x71ffc6,0x55ffaa,0x38ff8d,0x1cff71,0x00ff55,
        0xcb00ff,0xcb1eff,0xcb3dff,0xcb5bff,0xcb7aff,0xcb99ff,0xcbb7ff,0xcbd6ff,
        0xcbf4ff,0xb7ffeb,0x99ffcc,0x7affad,0x5bff8f,0x3dff70,0x1eff51,0x00ff33,
        0xed00ff,0xed20ff,0xed41ff,0xed62ff,0xed83ff,0xeda4ff,0xedc5ff,0xede6ff,
        0xe6fff7,0xc5ffd6,0xa4ffb5,0x83ff94,0x62ff73,0x41ff52,0x20ff31,0x00ff11,
        0xff00ed,0xff20ed,0xff41ed,0xff62ed,0xff83ed,0xffa4ed,0xffc5ed,0xffe6ed,
        0xf7ffe6,0xd6ffc5,0xb5ffa4,0x94ff83,0x73ff62,0x52ff41,0x31ff20,0x11ff00,
        0xff00cb,0xff1ecb,0xff3dcb,0xff5bcb,0xff7acb,0xff99cb,0xffb7cb,0xffd6cb,
        0xfff4cb,0xebffb7,0xccff99,0xadff7a,0x8fff5b,0x70ff3d,0x51ff1e,0x33ff00,
        0xff00a9,0xff1ca9,0xff38a9,0xff55a9,0xff71a9,0xff8da9,0xffaaa9,0xffc6a9,
        0xffe2a9,0xffffaa,0xe3ff8d,0xc6ff71,0xaaff55,0x8dff38,0x71ff1c,0x55ff00,
        0xff0087,0xff1a87,0xff3487,0xff4e87,0xff6887,0xff8287,0xff9c87,0xffb687,
        0xffd087,0xffea87,0xf9ff82,0xdfff68,0xc5ff4e,0xabff34,0x91ff1a,0x77ff00,
        0xff0066,0xff1766,0xff2f66,0xff4766,0xff5f66,0xff7766,0xff8e66,0xffa666,
        0xffbe66,0xffd666,0xffee66,0xf8ff5f,0xe0ff47,0xc8ff2f,0xb1ff17,0x99ff00,
        0xff0044,0xff1544,0xff2b44,0xff4044,0xff5644,0xff6b44,0xff8144,0xff9644,
        0xffac44,0xffc144,0xffd744,0xffec44,0xfcff40,0xe6ff2b,0xd0ff15,0xbbff00,
        0xff0022,0xff1322,0xff2622,0xff3922,0xff4d22,0xff6022,0xff7322,0xff8622,
        0xff9a22,0xffad22,0xffc022,0xffd322,0xffe722,0xfffa22,0xf0ff13,0xddff00,
        0xff0000,0xff1100,0xff2200,0xff3300,0xff4400,0xff5500,0xff6600,0xff7700,
        0xff8800,0xff9900,0xffaa00,0xffbb00,0xffcc00,0xffdd00,0xffee00,0xffff00,
    };
    const auto colour=chroma[cry>>8];
    const unsigned intensity=cry&255;
    const auto channel=[&](unsigned shift) {
        return uint8_t(((colour>>shift)&255)*intensity/255);
    };
    return {channel(16),channel(8),channel(0)};
}

GameAddress compose_jaguar_line(GameMemory& m,GameAddress list,uint16_t vc,
                         const JaguarPalette& palette,JaguarLine& line,int horizontal_offset) {
    ScanContext ctx{m.scan_line,m.scan_sides,m.scan_mixed};
    return walk_line(m,list,vc,[&](GameAddress object,uint32_t high){bitmap(m,ctx,object,high,palette,line,horizontal_offset);});
}
void scan_jaguar_frame(GameMemory& m,GameAddress list,uint16_t first_vc,
                       const JaguarPalette& palette,uint16_t background,unsigned width,
                       std::span<uint16_t> pixels,int horizontal_offset) {
    profile::Timer timer(profile::object_scan);
    if (!width || width>JaguarLine{}.size() || pixels.size()%width)
        throw std::invalid_argument("Invalid Jaguar frame dimensions");
    const unsigned rows=unsigned(pixels.size()/width);
    // (collection) In two passes, so the pixels can be drawn on three threads at once (render_batch): on the Steam
    // Deck this scan was ~30% of the game step (T2KN_SAMPLE, 2026-12-09). (1) The list walk, in order: it notes each
    // line's bitmaps and moves their pointers on (each line reads what the one before left). (2) The pixels, which
    // need only those notes: each thread takes every third line (the costly blended score rows sit together at the
    // top, so thirds of the screen left one thread with most of the work) with its own line, side columns and mixed
    // cells; the mixed cells are then joined in thread order and the tokens pointing into them moved on. A frame
    // whose blends would read a page back (composite_is_local) is drawn again on one thread, as before.
    auto& objects=scan_objects_;auto& first=scan_first_;
    objects.clear();first.assign(rows+1,0);
    {
        auto vc=first_vc;
        for(unsigned row=0;row<rows;++row,vc+=2){
            first[row]=uint32_t(objects.size());
            if(walk_line(m,list,vc,[&](GameAddress object,uint32_t high){objects.push_back({object,high});}))
                throw std::runtime_error("GPU interrupt in retail display list");
        }
        first[rows]=uint32_t(objects.size());
    }
    const bool sources=m.scan_sources!=nullptr;
    const auto draw_rows=[&](ScanContext& ctx,unsigned from,unsigned step){
        JaguarLine line;
        std::array<GameAddress,720> sides;
        for(unsigned row=from;row<rows;row+=step){
            const size_t i=size_t(row)*width;
            ctx.line=sources?std::span<GameAddress>(*m.scan_sources).subspan(i,width):std::span<GameAddress>{};
            ctx.sides={};
            if(horizontal_offset && !ctx.line.empty()){
                ctx.sides=std::span(sides).first(width);
                std::fill(ctx.sides.begin(),ctx.sides.end(),0u);
            }
            line.fill(background);
            for(auto k=first[row];k<first[row+1];++k)bitmap(m,ctx,objects[k].object,objects[k].high,palette,line,horizontal_offset);
            for(unsigned x=0;x<ctx.sides.size();++x)
                if(ctx.sides[x] && !ctx.line[x] && line[x]==background)ctx.line[x]=ctx.sides[x];
            std::copy_n(line.begin(),width,pixels.begin()+i);
        }
    };
    const auto serial=[&]{
        ScanContext ctx{{},{},m.scan_mixed};
        draw_rows(ctx,0,1);
    };
    if(!sources || !m.scan_mixed || !m.native_buffers || rows<48){serial();return;}
    m.native_buffers->finish_queued(m);   // nothing left for a read to finish from a thread
    const size_t mixed_before=m.scan_mixed->size();
    std::array<ScanContext,3> bands{};
    std::array<std::exception_ptr,3> failed{};
    const auto band=[&](unsigned b){
        // this thread's own vectors (thread_local: the bands always run on the same three threads), moved in and out
        static thread_local std::vector<uint32_t> mixed,quads;
        mixed.clear();quads.clear();
        auto& ctx=bands[b];ctx.mixed=&mixed;ctx.quads=&quads;ctx.parallel=true;
        try{draw_rows(ctx,b,3);}catch(...){failed[b]=std::current_exception();}
        band_mixed_[b].swap(mixed);band_quads_[b].swap(quads);
    };
    render_batch([&]{band(0);},[&]{band(1);},[&]{band(2);});
    for(auto& f:failed)if(f)std::rethrow_exception(f);
    if(std::any_of(bands.begin(),bands.end(),[](auto& c){return c.fallback;})){
        std::fill(m.scan_sources->begin(),m.scan_sources->begin()+size_t(rows)*width,0u);
        m.scan_mixed->resize(mixed_before);
        serial();return;
    }
    // join: a band's tokens into its own mixed cells move on by where those cells now start
    const auto move=[](GameAddress& t,uint32_t by){if(t&(layered_token|mixed_token))t+=by;};
    for(unsigned b=0;b<3;++b){
        const auto by=uint32_t(m.scan_mixed->size());
        m.scan_mixed->insert(m.scan_mixed->end(),band_mixed_[b].begin(),band_mixed_[b].end());
        if(!by || band_mixed_[b].empty())continue;
        for(unsigned row=b;row<rows;row+=3)
            for(size_t i=size_t(row)*width;i<size_t(row+1)*width;++i)move((*m.scan_sources)[i],by);
        for(const auto at:band_quads_[b])move((*m.scan_mixed)[by+at],by);
    }
}

}
