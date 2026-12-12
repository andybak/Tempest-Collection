#include "polygon_renderer.h"
#include "player_placement.h"
#include <cmath>
#include "photon_field.h"
#include "native_buffers.h"
#include "vector_transform.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <bit>

namespace tempest2000 {
namespace {
struct ColourVertex {uint32_t x,y,intensity,colour;};
struct EdgeValues {uint32_t x,intensity,red,blue;};
bool negative(uint32_t value) {return bool(value&0x80000000u);}
uint32_t magnitude(uint32_t value) {return negative(value)?uint32_t(0-value):value;}
uint32_t signed_divide(uint32_t value,uint32_t divisor) {
    // Jaguar DIV saturates to all ones at zero. The GPU's signed divide
    // macro negates the unsigned quotient when the numerator was negative.
    const auto result=divisor?magnitude(value)/divisor:0xffffffffu;
    return negative(value)?uint32_t(0-result):result;
}
uint32_t red(uint32_t colour) {return (colour<<12)&0xf0000u;}
uint32_t blue(uint32_t colour) {return (colour<<16)&0xf0000u;}
EdgeValues edge_start(const ColourVertex& vertex) {
    return {vertex.x<<16,vertex.intensity,red(vertex.colour),blue(vertex.colour)};
}
EdgeValues edge_step(const ColourVertex& from,const ColourVertex& to,uint32_t count) {
    return {signed_divide((to.x-from.x)<<16,count),signed_divide(to.intensity-from.intensity,count),
            signed_divide(red(to.colour)-red(from.colour),count),signed_divide(blue(to.colour)-blue(from.colour),count)};
}
void advance(EdgeValues& value,const EdgeValues& step) {
    value.x+=step.x;value.intensity+=step.intensity;value.red+=step.red;value.blue+=step.blue;
}
void colour_scanline(GameMemory& memory,GameAddress framebuffer,uint32_t y,const EdgeValues& start,const EdgeValues& end) {
    const auto difference=end.x-start.x;const bool backwards=negative(difference);
    const auto count=(magnitude(difference)>>16)+1;
    const auto intensity_step=signed_divide(end.intensity-start.intensity,count);
    const auto red_step=signed_divide(end.red-start.red,count),blue_step=signed_divide(end.blue-start.blue,count);
    auto x=start.x>>16,intensity=start.intensity,r=start.red,b=start.blue;
    for(uint32_t pixel=0;pixel<count;++pixel) {
        // The caller clips this polygon before submission.
        if(x>=384 || y>=280)throw std::runtime_error("Unvalidated unclipped colour polygon outside framebuffer");
        const auto colour=((r>>4)&0xf000u)|((b>>8)&0xf00u)|(intensity>>16);
        memory.write_word(framebuffer+(y*384+x)*2,uint16_t(colour));
        x+=backwards?0xffffffffu:1;intensity+=intensity_step;r+=red_step;b+=blue_step;
    }
}
void sort_by_y(std::array<ColourVertex,3>& vertices) {
    if(negative(vertices[1].y-vertices[0].y))std::swap(vertices[0],vertices[1]);
    if(negative(vertices[2].y-vertices[0].y))std::swap(vertices[0],vertices[2]);
    if(negative(vertices[2].y-vertices[1].y))std::swap(vertices[1],vertices[2]);
}
void render_colour_triangle(GameMemory& memory,GameAddress framebuffer) {
    const auto source=memory.read_long(0xf03f60);
    std::array<ColourVertex,3> vertices;
    for(unsigned i=0;i<3;++i)vertices[i]={memory.read_word(source+i*8),memory.read_word(source+i*8+2),
        uint32_t(memory.read_word(source+i*8+4))<<8,memory.read_word(source+i*8+6)};
    if(memory.photons && memory.native_buffers && memory.native_buffers->solid_models && memory.native_buffers->triangle_renderer){
        WebTriangle triangle{};
        triangle.multicolour=true;
        for(unsigned i=0;i<3;++i){
            const auto& v=vertices[i];
            triangle.points[i]={float(v.x),float(v.y),v.intensity/65536.f};
            triangle.vertex_chroma[i]=uint8_t(v.colour);
        }
        memory.photons->web.triangles.push_back(triangle);
        return;
    }
    sort_by_y(vertices);
    const auto first_count=vertices[1].y-vertices[0].y+1,second_count=vertices[2].y-vertices[1].y+1;
    const auto long_count=vertices[2].y-vertices[0].y+1;
    auto short_value=edge_start(vertices[0]),long_value=short_value;
    const auto first=edge_step(vertices[0],vertices[1],first_count),last=edge_step(vertices[1],vertices[2],second_count);
    const auto longest=edge_step(vertices[0],vertices[2],long_count);auto y=vertices[0].y;
    for(uint32_t row=0;row<first_count;++row) {
        colour_scanline(memory,framebuffer,y++,short_value,long_value);advance(short_value,first);advance(long_value,longest);
    }
    // Retail keeps the accumulated short edge here. Resetting it to vertex
    // two, or dropping the extra row, would change the original raster.
    for(uint32_t row=0;row<second_count;++row) {
        colour_scanline(memory,framebuffer,y++,short_value,long_value);advance(short_value,last);advance(long_value,longest);
    }
}
uint32_t arithmetic_right(uint32_t value,unsigned count) {
    return (value>>count)|((value&0x80000000u)?(0xffffffffu<<(32-count)):0);
}
uint32_t signed_word_product(uint32_t a,uint32_t b) {
    return uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(a)))*int32_t(std::bit_cast<int16_t>(uint16_t(b))));
}
uint32_t fixed_multiply(uint32_t a,uint32_t b) {
    const auto product=uint32_t((uint64_t(magnitude(a))*magnitude(b))>>16);
    return negative(a)^negative(b)?uint32_t(0-product):product;
}
struct ShadedEdge {uint32_t x,intensity;};
ShadedEdge shade_step(const ColourVertex& a,const ColourVertex& b,uint32_t count) {
    return {signed_divide((b.x-a.x)<<16,count),signed_divide(b.intensity-a.intensity,count)};
}
void advance_shade(ShadedEdge& edge,const ShadedEdge& step) {edge.x+=step.x;edge.intensity+=step.intensity;}
void skip_rows(ShadedEdge& edge,const ShadedEdge& step,uint32_t rows) {
    edge.x+=fixed_multiply(step.x,rows<<16);edge.intensity+=fixed_multiply(step.intensity,rows<<16);
}
void shaded_scanline(GameMemory& memory,GameAddress framebuffer,uint32_t y,const ShadedEdge& short_edge,const ShadedEdge& long_edge,uint32_t colour,bool clip,bool timing_only) {
    auto start=short_edge,end=long_edge;
    if(negative(end.x-start.x))std::swap(start,end);
    const auto count=((end.x-start.x)>>16)+1;
    if(count>=65536)throw std::runtime_error("Unvalidated polygon blitter span length");
    memory.issue_blit(count<16?BlitTransfer::FillPixels:BlitTransfer::FillPhrases,count,1);
    if(timing_only)return;
    const auto increment=signed_divide(end.intensity-start.intensity,count);
    const auto first_x=arithmetic_right(start.x,16);auto intensity=start.intensity&0xffffffu;
    for(uint32_t pixel=0;pixel<count;++pixel) {
        const auto x=uint16_t(first_x+pixel),row=uint16_t(y);
        const auto shade=negative(intensity)?0u:std::min(intensity>>16,255u);
        if(!clip&&(x>=384||row>=280))throw std::runtime_error("Unvalidated unclipped xcamel span outside framebuffer");
        if(x<384 && row<280)memory.write_word(framebuffer+(uint32_t(row)*384+x)*2,uint16_t((colour&255)<<8)|uint16_t(shade));
        intensity+=increment;
    }
}
void shaded_triangle(GameMemory& memory,GameAddress framebuffer,std::array<ColourVertex,3> vertices,uint32_t colour,bool clip=true,bool timing_only=false) {
    // New-face intervals include sorting the three vertices, edge divides
    // and reprogramming the first span after the preceding triangle.
    memory.spend_gpu_cycles(480);
    for(auto& v:vertices)v.intensity<<=8;
    sort_by_y(vertices);
    auto first_count=vertices[1].y-vertices[0].y+1,second_count=vertices[2].y-vertices[1].y+1;
    const auto long_count=vertices[2].y-vertices[0].y+1;
    const auto first_step=shade_step(vertices[0],vertices[1],first_count),long_step=shade_step(vertices[0],vertices[2],long_count);
    ShadedEdge short_edge{vertices[0].x<<16,vertices[0].intensity},long_edge=short_edge;auto y=vertices[0].y;
    bool skip_first=false;
    if(clip&&negative(vertices[0].y)) {
        if(vertices[1].y && !negative(vertices[1].y)) {
            first_count+=vertices[0].y;first_count+=1;
            const auto rows=uint32_t(0-vertices[0].y);
            skip_rows(short_edge,first_step,rows);skip_rows(long_edge,long_step,rows);y=0;
        } else {
            if(negative(vertices[2].y))return;
            skip_rows(long_edge,long_step,first_count);short_edge={vertices[1].x<<16,vertices[1].intensity};y=0;skip_first=true;
        }
    }
    if(!skip_first) {
        if(clip&&!negative(y-279))return;
        if(clip&&!negative(vertices[1].y-279)) {
            first_count-=vertices[1].y-279;if(!first_count || negative(first_count))return;
        }
        if(first_count>65536)throw std::runtime_error("Unvalidated first polygon edge span");
        for(uint32_t row=0;row<first_count;++row){shaded_scanline(memory,framebuffer,y++,short_edge,long_edge,colour,clip,timing_only);advance_shade(short_edge,first_step);advance_shade(long_edge,long_step);}
    }
    const auto last_step=shade_step(vertices[1],vertices[2],second_count);
    auto middle=vertices[1].y;
    if(clip&&negative(middle)) {
        second_count+=middle;second_count+=1;const auto rows=uint32_t(0-middle);
        skip_rows(short_edge,last_step,rows);skip_rows(long_edge,long_step,rows);middle=0;
    }
    if(clip&&!negative(middle-279))return;
    if(clip&&!negative(vertices[2].y-279)) {
        second_count-=vertices[2].y-279;if(!second_count || negative(second_count))return;
    }
    if(second_count>65536)throw std::runtime_error("Unvalidated second polygon edge span");
    for(uint32_t row=0;row<second_count;++row){shaded_scanline(memory,framebuffer,y++,short_edge,long_edge,colour,clip,timing_only);advance_shade(short_edge,last_step);advance_shade(long_edge,long_step);}
}
void render_expanded_pixels(GameMemory& memory,GameAddress framebuffer,uint32_t selector,bool screen_space=false,bool particle_pixels=false) {
    constexpr GameAddress input=0xf03f60;
    const auto source=memory.read_long(input);
    auto source_pixel=memory.read_long(input+4),size=memory.read_long(input+8);
    auto scale_x=memory.read_long(input+12),scale_y=memory.read_long(input+16);
    const auto shear_x=memory.read_long(input+20),shear_y=memory.read_long(input+24);
    const auto depth=memory.read_long(input+40)>>14;
    const auto center_x=selector==3?memory.read_long(0xf03efc):192u;
    const auto center_y=selector==3?memory.read_long(0xf03ef8):(memory.read_long(0xf03fd0)&32u?140u:120u);
    const auto dest_x=screen_space?(memory.read_long(input+32)<<16):(signed_divide(memory.read_long(input+32),depth)<<9)+(center_x<<16);
    const auto dest_y=screen_space?(memory.read_long(input+36)<<16):(signed_divide(memory.read_long(input+36),depth)<<9)+(center_y<<16);
    if(!screen_space){scale_x=signed_divide(scale_x,depth)<<9;scale_y=signed_divide(scale_y,depth)<<9;}
    auto width_scale=fixed_multiply(scale_x,size<<16);
    const auto height_scale=fixed_multiply(scale_y,size&0xffff0000u);
    const auto total_shear_x=fixed_multiply(shear_x,size&0xffff0000u);
    const auto total_shear_y=fixed_multiply(shear_y,size<<16);
    auto x=dest_x-arithmetic_right(width_scale+total_shear_x,1);
    auto y=dest_y-arithmetic_right(height_scale+total_shear_y,1);
    const bool shot=!screen_space && source==0x83f400 && size==0xf000f &&
        (source_pixel==0x7300d7 || source_pixel==0x8300d7) &&
        memory.read_long(input+12)==0x8000 && memory.read_long(input+16)==0x8000 && !shear_x && !shear_y;
    const auto start_x=x,start_source=source_pixel,start_size=size,start_width_scale=width_scale;
    const int photon_margin=particle_pixels && memory.photons && memory.photons->glowing_stars?int(memory.photons->side_margin):0;
    const bool wide_art=memory.batch_pixel_art && !particle_pixels && source>=GameMemory::cartridge_base &&
        memory.native_buffers && memory.native_buffers->side_margin && memory.native_buffers->triangle_renderer &&
        memory.native_buffers->triangle_renderer->wide_pages();
    // Retail shrinks the source's left edge instead of relying on A1 clipping.
    if(negative(x)) {
        if(!scale_x || negative(scale_x))throw std::runtime_error("Unvalidated nonterminating expanded-pixel left trim");
        unsigned trimmed=0;
        do {--size;++source_pixel;width_scale-=scale_x;x+=scale_x;
            if(++trimmed>65536)throw std::runtime_error("Unvalidated expanded-pixel trim span");
        }while(negative(x));
        const auto remaining=size<<16;
        if(!remaining || negative(remaining)){
            if(!photon_margin && !wide_art)return;
            size=start_size&0xffff0000u;
        }
    }
    auto width=size&0xffffu;const auto height=size>>16;
    if(!height || width>320 || height>280)throw std::runtime_error("Unvalidated expanded-pixel rectangle");
    if(width)memory.issue_blit(BlitTransfer::CopyPixels,width,height);
    if(photon_margin || wide_art){
        x=start_x;source_pixel=start_source;width=start_size&0xffffu;width_scale=start_width_scale;
        if(width>320)throw std::runtime_error("Unvalidated expanded-pixel width");
    }
    if(shot && memory.native_buffers && int32_t(memory.read_long(input+40))>0){
        const double perspective=128./int32_t(memory.read_long(input+40));
        const float cx=float(center_x+int32_t(memory.read_long(input+32))*perspective);
        const float cy=float(center_y+int32_t(memory.read_long(input+36))*perspective);
        if(memory.native_buffers->draw_shot(memory,framebuffer,source_pixel==0x8300d7,cx,cy,float(32768*perspective))){
            return;
        }
    }
    const auto step_x=shear_x-width_scale,step_y=scale_y-total_shear_y;
    // Large award images can start with many texels inside one original
    // pixel. Scale the light footprint with their spacing until they separate.
    const bool award=particle_pixels && ((source==0x83f400 && (memory.read_long(input+4)==0x94 || memory.read_long(input+4)==0xc6)) || (source==0x898000 && memory.read_long(input+4)==0x540004) ||
                                         (source==0x820000 && memory.read_long(input+4)==0x6e0089));
    const float photon_weight=award?float(std::clamp(std::sqrt(std::abs(double(int32_t(scale_x))*int32_t(scale_y)-
        double(int32_t(shear_x))*int32_t(shear_y)))/65536.,.125,1.)):1.f;
    if(award && memory.photons && memory.photons->glowing_stars){
        const auto origin=memory.read_long(input+4),original_size=memory.read_long(input+8);
        const unsigned slot=source==0x898000?0:source==0x820000?1:origin==0x94?2:3;
        constexpr uint32_t dimensions[]={0x4100c5,0x2a00b2,0x150032,0x15000f};
        if(original_size==dimensions[slot]){
            auto& image=memory.award_images->at(slot);
            if(image.row_offsets.empty()){
                AwardTexels decoded;
                const unsigned source_width=original_size&65535;
                for(unsigned row=0;row<height;++row){
                    decoded.row_offsets.push_back(unsigned(decoded.lit.size()));
                    const auto offset=((origin>>16)+row)*320+(origin&65535);
                    const auto bytes=memory.region_bytes(source+2*offset,2*source_width);
                    for(unsigned col=0;col<source_width;++col){
                        const auto colour=uint16_t(bytes[2*col]*256+bytes[2*col+1]);
                        if(colour&255)decoded.lit.push_back({uint16_t(col),colour});
                    }
                }
                decoded.row_offsets.push_back(unsigned(decoded.lit.size()));
                image=std::move(decoded);
            }
            const auto trimmed=source_pixel-origin;
            auto& stars=memory.photons->stars;
            for(unsigned row=0;row<height;++row){
                // Match the original unsigned, wrapping fixed-point scan, including left trim.
                for(auto i=image.row_offsets[row];i<image.row_offsets[row+1];++i){
                    const auto texel=image.lit[i];
                    if(texel.column<trimmed)continue;
                    const auto col=texel.column-trimmed;
                    const auto px=x+col*scale_x,py=y+col*shear_y;
                    if((int32_t(px)>>16)>=-photon_margin && (int32_t(px)>>16)<384+photon_margin && (py>>16)<280)
                        stars.push_back({float(int32_t(px))/65536,float(int32_t(py))/65536,texel.colour,photon_weight});
                }
                x+=width*scale_x+step_x;y+=width*shear_y+step_y;
            }
            return;
        }
    }
    TextSurface art;
    if(memory.batch_pixel_art && !particle_pixels && source>=GameMemory::cartridge_base && memory.native_buffers)
        art=memory.native_buffers->text_surface(memory,framebuffer);
    auto source_x=uint32_t(uint16_t(source_pixel)),source_y=uint32_t(uint16_t(source_pixel>>16));
    for(uint32_t row=0;row<height;++row) {
        std::span<const uint8_t> rom_row;
        if((!art.pixels.empty() || (particle_pixels && source>=GameMemory::cartridge_base)) && source_x+width<=65536 && source_y<=65535)
            rom_row=memory.region_bytes(source+(source_y*320+source_x)*2,width*2);
        for(uint32_t column=0;column<width;++column) {
            const auto colour=rom_row.empty()?memory.read_word(source+((source_y&0xffffu)*320+(source_x&0xffffu))*2):
                uint16_t(rom_row[2*column]*256+rom_row[2*column+1]);
            const int px=int32_t(x)>>16;const unsigned py=y>>16;
            const int margin=photon_margin?photon_margin:art.texture_margin;
            if((colour||screen_space) && px>=-margin && px<384+margin && py<280){
                if(particle_pixels && memory.photons && memory.photons->glowing_stars){
                    if(colour&255)memory.photons->stars.push_back({float(int32_t(x))/65536,float(int32_t(y))/65536,colour,photon_weight});
                }else if(!art.pixels.empty())art.put(px,py,colour);
                else memory.write_word(framebuffer+(uint32_t(py)*384+px)*2,colour);
            }
            ++source_x;x+=scale_x;y+=shear_y;
        }
        source_x=(source_x-width)&0xffffu;source_y=(source_y+1)&0xffffu;
        x+=step_x;y+=step_y;
    }
}

}
void render_camel_polygon(GameMemory& memory,GameAddress framebuffer,uint32_t selector,bool particle_pixels) {
    // Retail sends selector 5 to $F0368A. The image loaded at $F03000
    // is exactly $68A bytes, leaving this target outside the overlay.
    if(selector==5)throw std::runtime_error("Camel selector 5 jumps beyond its loaded GPU program");
    if(selector!=2 && selector!=3 && selector!=4)return; // The actual poly/default entry is StopGPU.
    if((framebuffer&7) || uint64_t(framebuffer)+384*280*2>GameMemory::ram_size)
        throw std::runtime_error("Unvalidated polygon framebuffer");
    if(selector==2)render_colour_triangle(memory,framebuffer);
    else render_expanded_pixels(memory,framebuffer,selector,false,particle_pixels);
}
void render_solid_polygon_object(GameMemory& memory,GameAddress framebuffer,GameAddress claw) {
    if((framebuffer&7) || uint64_t(framebuffer)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated solid polygon framebuffer");
    const auto object=memory.read_long(0xf03f60),faces=memory.read_long(object);
    if(!faces || faces>4096)throw std::runtime_error("Unvalidated polygon face count");
    const auto vertices=object+4+faces*16;
    const auto tx=memory.read_long(0xf03f64),ty=memory.read_long(0xf03f68),depth=memory.read_long(0xf03f6c)>>14;
    const auto cx=memory.read_long(0xf03f70),cy=memory.read_long(0xf03f74),angle=memory.read_long(0xf03f78);
    const auto sine=uint32_t(memory.read_byte(0x30000+(angle&255)))-128,cosine=uint32_t(memory.read_byte(0x30000+((angle+64)&255)))-128;
    auto* field=memory.photons;
    const bool native=field && memory.native_buffers && memory.native_buffers->solid_models && memory.native_buffers->triangle_renderer;
    const double visual_sine=native?sample_rotation_sine(memory,angle+memory.solid_angle_fraction):0;
    const double visual_cosine=native?sample_rotation_sine(memory,angle+64.+memory.solid_angle_fraction):0;
    const auto pose=native?next_claw_pose(memory,claw,object,false,memory.read_word(0xe9a2)!=0):std::nullopt;
    const double visual_depth=int32_t(memory.read_long(0xf03f6c))/16384.;
    const bool heated=native && object==0x6840 && faces==2 && visual_depth>0;
    HeatedBlade blade{};
    const auto project=[&](uint16_t index,uint16_t intensity) {
        const auto source=vertices+uint32_t(index)*4;
        const auto x=uint32_t(int32_t(std::bit_cast<int16_t>(memory.read_word(source))))-cx;
        const auto y=uint32_t(int32_t(std::bit_cast<int16_t>(memory.read_word(source+2))))-cy;
        const auto rx=(signed_word_product(cosine,x)+signed_word_product(sine,uint32_t(0-y)))<<8;
        const auto ry=(signed_word_product(sine,x)+signed_word_product(cosine,y))<<8;
        const auto divide=[&](uint32_t value){return signed_divide(value,depth);};
        return ColourVertex{arithmetic_right(divide(rx+tx),7)+memory.read_long(0xf03efc),
            arithmetic_right(divide(ry+ty),7)+memory.read_long(0xf03ef8),intensity,0};
    };
    for(uint32_t face=0;face<faces;++face) {
        const auto source=object+4+face*16;std::array<ColourVertex,3> triangle;
        for(unsigned i=0;i<3;++i)triangle[i]=project(memory.read_word(source+2+i*4),memory.read_word(source+4+i*4));
        const auto colour=memory.read_word(source);
        if(native && visual_depth>0){
            WebTriangle visual{{},uint8_t(colour)};
            for(unsigned i=0;i<3;++i){
                const auto vertex=vertices+4*memory.read_word(source+2+i*4);
                const double x=int16_t(memory.read_word(vertex))-int32_t(cx),y=int16_t(memory.read_word(vertex+2))-int32_t(cy);
                double rx=(visual_cosine*x-visual_sine*y)*256+int32_t(tx);
                double ry=(visual_sine*x+visual_cosine*y)*256+int32_t(ty);
                if(pose){
                    const auto end=pose->vertices+4*memory.read_word(source+2+i*4);
                    const double nx=int16_t(memory.read_word(end))-int32_t(cx);
                    const double ny=int16_t(memory.read_word(end+2))-int32_t(cy);
                    rx=std::lerp(rx,(pose->cosine*nx-pose->sine*ny)*256+int32_t(tx)+pose->dx,pose->amount);
                    ry=std::lerp(ry,(pose->sine*nx+pose->cosine*ny)*256+int32_t(ty)+pose->dy,pose->amount);
                }
                visual.points[i]={float(memory.read_long(0xf03efc)+rx/(128*visual_depth)),
                                  float(memory.read_long(0xf03ef8)+ry/(128*visual_depth)),triangle[i].intensity/256.f};
            }
            if(heated){
                for(auto& vertex:visual.points)vertex.shade=std::lerp(vertex.shade,255.f,.48f);
                blade.faces[face]=visual;
            }else field->web.triangles.push_back(visual);
        }
        if(!native || memory.tracks_gpu_time())shaded_triangle(memory,framebuffer,triangle,colour,true,native);
    }
    if(heated){
        const double cx_screen=memory.read_long(0xf03efc),cy_screen=memory.read_long(0xf03ef8);
        const double x=int32_t(tx)/(128*visual_depth),y=int32_t(ty)/(128*visual_depth);
        double bx=0,by=0;
        for(const auto& face:blade.faces)for(const auto& point:face.points){bx+=point.x/6.;by+=point.y/6.;}
        // A short exposure of the actual spin and perspective motion, evaluated
        // at render time. The heat belongs to the projected blade silhouette.
        const bool reverse=memory.read_word(0xe99e) && memory.read_word(0xe9a2);
        const double prior_depth=visual_depth+(reverse?-1:1)*1.5*int32_t(memory.read_long(0x7f6a))/16384.;
        const double ratio=visual_depth/std::max(1.,prior_depth);
        const double turn=(reverse?1:-1)*6.*6.283185307179586/256.;
        const double dx=bx-cx_screen-x,dy=by-cy_screen-y;
        blade.lag_x=float(cx_screen+ratio*(x+dx*std::cos(turn)-dy*std::sin(turn))-bx);
        blade.lag_y=float(cy_screen+ratio*(y+dx*std::sin(turn)+dy*std::cos(turn))-by);
        blade.radius=float(std::clamp(1.+150./visual_depth,1.,2.75));
        const float limit=2.5f*blade.radius,lag=std::hypot(blade.lag_x,blade.lag_y);
        if(lag>limit){blade.lag_x*=limit/lag;blade.lag_y*=limit/lag;}
        if(!memory.native_buffers->draw_blade(memory,framebuffer,blade))
            field->web.triangles.insert(field->web.triangles.end(),blade.faces.begin(),blade.faces.end());
    }
}
void render_solid_web(GameMemory& memory,GameAddress framebuffer) {
    constexpr GameAddress input=0xf03f60;
    const auto profile=memory.read_long(input),z=memory.read_long(input+12);
    if (negative(z+0x500000)) return;
    const auto far_depth=(z+0x500000)>>14;
    const auto near_depth=(negative(z-0x500000)?0:((z-0x500000+1)>>14))+1;
    const auto angle=memory.read_long(input+24);
    const auto sine=memory.read_byte(0x30000+(angle&255))-128u;
    const auto cosine=memory.read_byte(0x30000+((angle+64)&255))-128u;
    const auto tx=memory.read_long(input+4),ty=memory.read_long(input+8);
    const auto center_y=memory.read_long(0xf03ef8);
    const auto project=[&](GameAddress point,uint32_t depth,uint32_t intensity) {
        const auto x=uint32_t(memory.read_word(point))*8-64;
        const auto y=uint32_t(memory.read_word(point+2))*8-64;
        const auto rx=((signed_word_product(cosine,x)+signed_word_product(sine,0u-y))<<8)+tx;
        const auto ry=((signed_word_product(sine,x)+signed_word_product(cosine,y))<<8)+ty;
        const auto divide=[&](uint32_t v){return signed_divide(v,depth);};
        return ColourVertex{192+arithmetic_right(divide(rx),7),center_y+arithmetic_right(divide(ry),7),intensity,0};
    };
    auto point=profile+4;
    const auto lanes=memory.read_word(profile);
    const auto angles=point+(lanes+2)*4+2;
    const auto count=lanes+(memory.read_word(angles-2)!=0);
    const auto colours=angles+count*2;
    const auto phase=memory.read_long(input+28)+64;
    const auto brightness=memory.read_long(input+16)&0xffff;
    for (unsigned lane=0;lane<count;++lane,point+=4) {
        // The pending profile load supplies the phase on the retail GPU.
        const auto wave=memory.read_byte(0x30000+((memory.read_word(angles+2*lane)+phase)&255));
        const auto intensity=(((wave/2+64)*brightness)>>8)<<6;
        const auto colour=memory.read_word(colours+2*lane);
        if(memory.photons && memory.photons->enhanced_web){
            memory.photons->web.lanes.push_back({uint8_t(colour),float(intensity)/64,float(intensity)/256});
            if(!memory.tracks_gpu_time())continue;
        }
        const bool timing_only=memory.photons && memory.photons->enhanced_web;
        const auto a=project(point,near_depth,intensity*4);
        const auto b=project(point+4,near_depth,intensity*4);
        const auto c=project(point,far_depth,intensity);
        const auto d=project(point+4,far_depth,intensity);
        shaded_triangle(memory,framebuffer,{a,b,c},colour,true,timing_only);
        shaded_triangle(memory,framebuffer,{d,c,b},colour,true,timing_only);
    }
}
void render_xcamel_polygon(GameMemory& memory,GameAddress framebuffer,uint32_t selector) {
    if((framebuffer&7)||uint64_t(framebuffer)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated xcamel framebuffer");
    if(selector==3){
        const auto source=memory.read_long(0xf03f60),mask=memory.read_long(0xf03f64);
        const auto start=memory.read_long(0xf03f68)&mask;
        const auto mx=mask&0xffffu,my=mask>>16;
        if(mx>255||my>255||((mx+1)&mx)||((my+1)&my))throw std::runtime_error("Unvalidated tile mask");
        auto sx=start&0xffffu,sy=start>>16;
        for(uint32_t row=0;row<240;++row){
            for(uint32_t column=0;column<384;++column){
                const auto src=source+((sy*384)+sx)*2,dst=framebuffer+(row*384+column)*2;
                if(!memory.native_buffers || !memory.native_buffers->transfer(memory,src,dst))
                    memory.write_word(dst,memory.read_word(src));
                sx=(sx+1)&mx;sy&=my;
            }
            // A2's row step is applied after phrase alignment. Its first
            // subsequent source read precedes masking; later increments mask.
            sx=uint16_t(((sx+3u)&~3u)-(mx+1));sy=uint16_t(sy+1);
        }
        return;
    }
    if(selector==2){render_colour_triangle(memory,framebuffer);return;}
    if(selector==4){render_expanded_pixels(memory,framebuffer,selector,true);return;}
    if(selector!=1)throw std::runtime_error("Unreconstructed xcamel polygon selector");
    const auto source=memory.read_long(0xf03f60);
    std::array<ColourVertex,3> vertices;
    for(unsigned i=0;i<3;++i){vertices[i]={memory.read_word(source+i*6),memory.read_word(source+i*6+2),memory.read_word(source+i*6+4),0};
        if(vertices[i].x>=384||vertices[i].y>=238)throw std::runtime_error("Unvalidated unclipped xcamel triangle bounds");}
    shaded_triangle(memory,framebuffer,vertices,memory.read_word(source+18),false);
}

}


