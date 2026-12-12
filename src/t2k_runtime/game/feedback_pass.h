#pragma once
#include "photon_field.h"
#include <algorithm>
#include <cmath>


namespace tempest2000 {
// Framebuffer coordinates use wrapping Jaguar 16.16 arithmetic.
struct FeedbackWalk {
    uint32_t x,y,column_x,column_y,row_x,row_y;

    template<class Sample>
    void visit(unsigned width,unsigned height,Sample sample) const {
        auto line_x=x,line_y=y;
        for(unsigned row=0;row<height;++row,line_x+=row_x,line_y+=row_y){
            auto sx=line_x,sy=line_y;
            for(unsigned col=0;col<width;++col,sx+=column_x,sy+=column_y){
                if((sx>>16)<width && (sy>>16)<height)sample(row,col,sx,sy);
            }
        }
    }
};
// Inverse map in framebuffer edge coordinates: z' = a*z + b.
struct FeedbackMap {
    double real,imag,x,y,fade;
    int32_t row_x=0,row_y=0;
    bool cartridge_cells=false;
    double phase=1;
};
class FeedbackShader {
public:
    virtual ~FeedbackShader()=default;
    virtual bool paint_logo(FrameImage&,std::span<const uint32_t>,unsigned,unsigned,double,double,double,double){return false;}
    virtual bool begin_interval(const FrameImage& src,const FrameImage& dst,uint64_t){return begin(src,dst);}
    virtual bool begin(const FrameImage& source,const FrameImage& destination)=0;
    virtual bool viewport_menu_warp(const FrameImage& art,const FrameImage& lines,unsigned scale,unsigned,FrameImage& out){return wide_menu_warp(art,lines,scale,out);}
    virtual bool wide_menu_warp(const FrameImage&,const FrameImage&,unsigned,FrameImage&){return false;}
    virtual bool menu_warp(const FrameImage&,const FrameImage&,unsigned,FrameImage&,int origin=0){return false;}
    virtual bool evaluate(FeedbackMap map,unsigned scale,FrameImage& result)=0;
};
}
