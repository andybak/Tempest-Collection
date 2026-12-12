#include "feedback_renderer.h"
#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
struct Point {uint32_t x,y;};
uint32_t magnitude(uint32_t x){return x&0x80000000u?0u-x:x;}
uint32_t multiply(uint32_t x,uint32_t y){
    const uint32_t product=uint32_t((uint64_t(magnitude(x))*magnitude(y))>>16);
    return (x^y)&0x80000000u?0u-product:product;
}
uint32_t divide(uint32_t x,uint32_t y){return x&0x80000000u?0u-(magnitude(x)/y):x/y;}
uint32_t shift_right(uint32_t x,unsigned n){return uint32_t(std::bit_cast<int32_t>(x)>>n);}
struct Plane {
    Point across,down,eye;
    Point origin(uint32_t distance) const {
        return {eye.x-shift_right(multiply(across.x,distance),1)-shift_right(multiply(down.x,distance),1),
                eye.y-shift_right(multiply(across.y,distance),1)-shift_right(multiply(down.y,distance),1)};
    }
    Point step(uint32_t distance,uint32_t width) const {
        return {divide(multiply(across.x,distance),width),divide(multiply(across.y,distance),width)};
    }
};
uint32_t terrain_offset(Point point){
    const auto x=int((point.x>>16)&511)-255;
    const auto y=int((point.y>>16)&255)-127;
    return uint32_t(std::abs(y)*384+std::abs(x));
}
}

void render_landscape(GameMemory& m,GameAddress target,bool voxel) {
    std::array<uint32_t,12> p;
    for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+4*i);
    const auto width=p[1],height=p[2];
    if(!width || height<2 || width>384 || height>280)throw std::runtime_error("Invalid landscape dimensions");
    const auto sine=[&](unsigned a){return (uint32_t(m.read_byte(0x30000+(a&255)))-128)<<8;};
    const auto sx=((width&65535)*(p[3]&65535))<<8,sy=((height&65535)*(p[4]&65535))<<8;
    const auto sin=sine(p[5]),cos=sine(p[5]+64);
    const Plane plane{{multiply(sx,cos),multiply(sx,sin)},{0u-multiply(sy,sin),multiply(sy,cos)},{p[6],p[7]}};
    if(!voxel) {
        const auto flags=m.read_long(0xf03ff4),dest_flags=m.read_long(0xf03ff0);
        const unsigned src_stride=(flags&0x7e00)==0x4200?320:384;
        const unsigned dst_stride=(dest_flags&0x7e00)==0x4200?320:384;
        const unsigned bytes=(flags&0x38)==0x20?2:1;
        for(uint32_t row=1;row<height;++row){
            const auto distance=p[8]/row;
            auto sample=plane.origin(distance);const auto step=plane.step(distance,width);
            const auto dest=p[9]+((row-1)<<16);
            for(unsigned col=0;col<width;++col){
                const auto src=p[0]+bytes*((sample.y>>16)*src_stride+(sample.x>>16));
                const auto dst=target+bytes*((dest>>16)*dst_stride+uint16_t(dest+col));
                if(bytes==1)m.write_byte(dst,m.read_byte(src));else m.write_word(dst,m.read_word(src));
                sample.x+=step.x;sample.y+=step.y;
            }
        }
        return;
    }
    for(unsigned i=0;i<384*240;i+=4)m.write_long(target+i,0xffffffff);
    for(unsigned i=0;i<width;++i)m.write_word(p[10]+2*i,240);
    const auto height_scale=p[9]<<4;
    const Point below{plane.eye.x-shift_right(plane.down.x,4),plane.eye.y-shift_right(plane.down.y,4)};
    const auto altitude=p[8]+multiply(uint32_t(m.read_byte(p[11]+terrain_offset(below)))<<13,height_scale);
    for(unsigned row=1;row<=height;++row){
        const auto distance=(altitude<<2)/(2*row+25);
        auto sample=plane.origin(distance);const auto step=plane.step(distance,width);
        const auto scale=(distance>>16)?height_scale/(distance>>16):0xffffffffu;
        for(unsigned col=0;col<width;++col){
            const auto offset=terrain_offset(sample);
            const auto colour=m.read_byte(p[0]+offset);
            const uint32_t elevation=uint16_t(scale)*uint32_t(m.read_byte(p[11]+offset));
            int bottom=std::max(0,std::bit_cast<int32_t>((row<<17)+0x640000-(elevation&0xffff0000))>>16);
            if(row==height)bottom=200;
            const auto previous=m.read_word(p[10]+2*col);
            m.write_word(p[10]+2*col,uint16_t(bottom));
            if(previous<=200)
                for(int y=previous;y<=std::min(239,bottom);++y)
                    for(unsigned x=4*col;x<std::min(384u,4*col+4);++x)m.write_byte(target+y*384+x,colour);
            sample.x+=step.x;sample.y+=step.y;
        }
    }
}
}
