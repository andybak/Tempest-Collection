#include "vector_transform.h"
#include "photon_field.h"
#include <bit>
#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace tempest2000 {
namespace {
constexpr GameAddress input=0xf03f60,cache=0xf03b40,trigonometry=0xf03fe0;
uint32_t arithmetic_right(uint32_t value,unsigned count) {
    if(!count)return value;
    if(count>=32)return value&0x80000000u?0xffffffffu:0;
    return (value>>count)|((value&0x80000000u)?(0xffffffffu<<(32-count)):0);
}
uint32_t signed_word_product(uint32_t left,uint32_t right) {
    return uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(left)))*int32_t(std::bit_cast<int16_t>(uint16_t(right))));
}
uint32_t variable_arithmetic_shift(uint32_t value,uint32_t count) {
    if(count&0x80000000u) {
        const auto left=uint32_t(0-count);return left>=32?0:value<<left;
    }
    // GPU SHA clears the result for a register count of 32 or more,
    // including a negative input; it does not sign-fill that case.
    return count>=32?0:arithmetic_right(value,count);
}
uint32_t signed_divide(uint32_t numerator,uint32_t denominator) {
    if(!denominator)throw std::runtime_error("Unresolved vector division by zero");
    const bool negative=bool(numerator&0x80000000u);
    const auto quotient=(negative?uint32_t(0-numerator):numerator)/denominator;
    return negative?uint32_t(0-quotient):quotient;
}
void rotate_pair(uint32_t& first,uint32_t& second,uint32_t sine,uint32_t cosine) {
    const auto original=first;
    first=arithmetic_right(signed_word_product(cosine,original),7)-arithmetic_right(signed_word_product(sine,second),7);
    second=arithmetic_right(signed_word_product(sine,original),7)+arithmetic_right(signed_word_product(cosine,second),7);
}
// The Jaguar multiplier takes signed 16-bit operands. Preserve that range
// while carrying the fractional result from one display rotation to the next.
double signed_operand(double v){return v-65536.*std::floor((v+32768.)/65536.);}
TransformedVectorVertex read_cached(GameMemory& memory,GameAddress slot) {
    return {memory.read_long(slot),memory.read_long(slot+4),memory.read_long(slot+8),
            memory.read_long(slot+12),memory.read_long(slot+16),memory.read_long(slot+20)};
}
TransformedVectorVertex project_vector_vertex(GameMemory& memory,uint32_t x,uint32_t y,uint32_t z,uint32_t center_x,uint32_t center_y) {
    TransformedVectorVertex result{0,0,0,x,y,z};
    if(!z || (z&0x80000000u)) {
        result.screen_x=(x&0xffff0000u)|(y>>16);result.screen_y=z;result.intensity=0xfffffffe;
    } else {
        const auto maximum=memory.read_long(0xf03fd8),top=memory.read_long(0xf03fdc);
        const auto distance=maximum-z;
        if(!(distance&0x80000000u)) {
            if(!maximum)throw std::runtime_error("Unresolved zero vector depth range");
            result.intensity=((uint32_t(uint16_t(distance))*uint16_t(top))/maximum)<<8;
        }
        result.screen_x=center_x+arithmetic_right(signed_divide(x,z),7);
        result.screen_y=center_y+arithmetic_right(signed_divide(y,z),7);
    }
    return result;
}
std::array<uint32_t,9> compose_orientation(GameMemory& memory,uint32_t first,uint32_t second,uint32_t third) {
    const auto sine=[&](uint32_t angle){return uint32_t(memory.read_byte(0x30000+(angle&255)))-128;};
    const auto sa=sine(first),ca=sine(first+64),sc=sine(second),cc=sine(second+64),sb=sine(third),cb=sine(third+64);
    const auto product=[](uint32_t a,uint32_t b){return arithmetic_right(signed_word_product(a,b),7);};
    const auto m3=product(sa,cc),m4=ca,m5=product(uint32_t(0-sc),sa);
    // Products in the last two rows are added before normalization. Moving
    // the shift into each product changes the original integer rounding.
    return {product(ca,cc),uint32_t(0-sa),product(uint32_t(0-ca),sc),
        arithmetic_right(signed_word_product(cb,m3)+signed_word_product(uint32_t(0-sb),sc),7),
        product(cb,m4),
        arithmetic_right(signed_word_product(cb,m5)+signed_word_product(uint32_t(0-sb),cc),7),
        arithmetic_right(signed_word_product(cb,sc)+signed_word_product(sb,m3),7),
        product(sb,m4),
        arithmetic_right(signed_word_product(cb,cc)+signed_word_product(sb,m5),7)};
}
}
double sample_rotation_sine(const GameMemory& m,double angle){
    const int i=int(std::floor(angle));
    const auto sample=[&](int index){return double(m.read_byte(0x30000+(index&255)))-128.;};
    return std::lerp(sample(i),sample(i+1),angle-i);
}
void prepare_viewer_matrix(GameMemory& memory) {
    const auto matrix=compose_orientation(memory,memory.read_long(0xf03f00),memory.read_long(0xf03f04),memory.read_long(0xf03f08));
    for(unsigned i=0;i<matrix.size();++i)memory.write_long(0xf03f18+i*4,matrix[i]);
}
VectorTransformContext initialize_vector_transform(GameMemory& memory) {
    VectorTransformContext context{memory.read_long(input+16),memory.read_long(input+20),
        {memory.read_long(input+4),memory.read_long(input+8),memory.read_long(input+12)},memory.read_long(input+52)};
    if(memory.photons && memory.photons->web.capturing && memory.sampling_picture){
        const double f=memory.picture_tick_fraction;
        if(memory.read_long(0xe400)==0x806d2c)context.angle_offset={3*f,f,0};
        else switch(memory.read_long(0xe326)){
        case 0x802f68:context.angle_offset[0]=f;break;
        case 0x802f3a:context.angle_offset={f,2*f,f};break;
        case 0x8030f6:context.angle_offset[0]=2*f;break;
        case 0x803176:context.angle_offset[0]=-2*f;break;
        }
    }
    const auto count=memory.read_long(input+60);
    if(!count || count>44)throw std::runtime_error("Unvalidated vector cache size");
    for(unsigned i=0;i<count;++i)memory.write_long(cache+i*24+8,0xffffffff);
    for(unsigned axis=0;axis<(context.rotation_mode?3u:1u);++axis) {
        const auto angle=memory.read_long(input+40+axis*4);
        const auto sine=uint32_t(memory.read_byte(0x30000+(angle&255)))-128;
        const auto cosine=uint32_t(memory.read_byte(0x30000+((angle+64)&255)))-128;
        memory.write_long(trigonometry+axis*8,sine);memory.write_long(trigonometry+axis*8+4,cosine);
    }
    return context;
}
TransformedVectorVertex transform_vector_vertex(GameMemory& memory,const VectorTransformContext& context,uint16_t index) {
    if(!index || index>44)throw std::runtime_error("Unvalidated vector vertex index");
    const auto slot=cache+(index-1)*24;
    // All values other than the exact -1 cache-miss marker are reused,
    // including the -2 marker for an already transformed point behind Z.
    if(!(memory.photons && memory.photons->enhanced_web) && memory.read_long(slot+8)!=0xffffffffu)return read_cached(memory,slot);
    memory.spend_gpu_cycles(96);
    const auto source=context.vertices+(index-1)*12;
    auto x=memory.read_long(source)-memory.read_long(input+28);
    auto y=memory.read_long(source+4)-memory.read_long(input+32);
    auto z=memory.read_long(source+8)-memory.read_long(input+36);
    std::array<double,3> visual{};
    const bool enhanced=memory.photons && memory.photons->enhanced_web;
    if(enhanced){
        visual={double(int32_t(signed_word_product(context.horizontal_scale,x)<<8)),double(int32_t(y<<8)),double(int32_t(z<<8))};
        auto rotate=[&](unsigned i,unsigned j,unsigned axis){
            const double delta=context.angle_offset[axis];
            const double angle=memory.read_long(input+40+4*axis)+delta;
            const double sine=(delta?sample_rotation_sine(memory,angle):int32_t(memory.read_long(trigonometry+axis*8)))/128.;
            const double cosine=(delta?sample_rotation_sine(memory,angle+64):int32_t(memory.read_long(trigonometry+axis*8+4)))/128.;
            const double a=signed_operand(visual[i]),b=signed_operand(visual[j]);
            visual[i]=cosine*a-sine*b;visual[j]=sine*a+cosine*b;
        };
        rotate(0,1,0);
        if(const auto& pose=context.claw_pose){
            // Reflection swaps left/right tips, shoulders and outside edges.
            constexpr unsigned reflected[]={5,4,3,2,1,8,7,6};
            const unsigned next=pose->swap_sides?reflected[index-1]:index;
            const auto end=pose->vertices+12*(next-1);
            const double nx=int32_t(memory.read_long(end)-memory.read_long(input+28))*pose->mirror;
            const double ny=int32_t(memory.read_long(end+4)-memory.read_long(input+32));
            visual[0]=std::lerp(visual[0],2*(pose->cosine*nx-pose->sine*ny),pose->amount);
            visual[1]=std::lerp(visual[1],2*(pose->sine*nx+pose->cosine*ny),pose->amount);
        }
        if(context.rotation_mode){rotate(0,2,1);rotate(1,2,2);}
    }
    x=signed_word_product(context.horizontal_scale,x)<<8;y<<=8;z<<=8;
    rotate_pair(x,y,memory.read_long(trigonometry),memory.read_long(trigonometry+4));
    if(context.rotation_mode) {
        rotate_pair(x,z,memory.read_long(trigonometry+8),memory.read_long(trigonometry+12));
        rotate_pair(y,z,memory.read_long(trigonometry+16),memory.read_long(trigonometry+20));
    }
    const auto shift=memory.read_long(0xf03fd4)-8;
    x=variable_arithmetic_shift(x,shift)+context.translation[0];
    y=variable_arithmetic_shift(y,shift)+context.translation[1];
    const auto full_depth=variable_arithmetic_shift(z,shift)+context.translation[2];
    z=arithmetic_right(full_depth,14);
    auto result=project_vector_vertex(memory,x,y,z,192,memory.read_long(0xf03fd0)&0x20?140:120);
    if(enhanced){
        for(unsigned i=0;i<3;++i)visual[i]=std::ldexp(visual[i],-int32_t(shift))+int32_t(context.translation[i]);
        if(const auto& pose=context.claw_pose){
            visual[0]+=pose->dx*pose->amount;
            visual[1]+=pose->dy*pose->amount;
        }
        result.precise_x=visual[0]/128.;result.precise_y=visual[1]/128.;result.precise_depth=visual[2]/16384.;
    }
    if(result.intensity==0xfffffffeu) {
        memory.write_long(slot+12,x);memory.write_long(slot+16,y);memory.write_long(slot+20,z);
        memory.write_long(slot,result.screen_x);memory.write_long(slot+4,result.screen_y);memory.write_long(slot+8,result.intensity);
    } else {
        memory.write_long(slot,result.screen_x);memory.write_long(slot+4,result.screen_y);memory.write_long(slot+8,result.intensity);
        memory.write_long(slot+12,x);memory.write_long(slot+16,y);memory.write_long(slot+20,z);
    }
    return result;
}
namespace {
struct LinePoint {uint32_t x,y,intensity;float precise_x=0,precise_y=0;};
uint32_t magnitude(uint32_t value) {return value&0x80000000u?uint32_t(0-value):value;}
bool negative(uint32_t value) {return bool(value&0x80000000u);}
unsigned outcode(const LinePoint& point) {
    unsigned bits=0;
    if(negative(279-point.y))bits|=8;
    if(negative(point.y))bits|=4;
    if(negative(382-point.x))bits|=2;
    if(negative(point.x))bits|=1;
    return bits;
}
bool clip_vector_line(LinePoint& first,LinePoint& second) {
    bool swapped=false;
    for(unsigned iteration=0;iteration<64;++iteration) {
        auto a=outcode(first),b=outcode(second);
        if(!(a+b)) {
            if(swapped){std::swap(first.x,second.x);std::swap(first.y,second.y);}
            return true;
        }
        if(a&b)return false;
        if(!a) {
            std::swap(first.x,second.x);std::swap(first.y,second.y);std::swap(a,b);swapped=!swapped;
        }
        const auto dx=second.x-first.x,dy=second.y-first.y;
        if(a&8) {
            const auto offset=signed_divide(signed_word_product(279-first.y,dx),magnitude(dy));
            first.x-=offset;first.y=279;
        } else if(a&4) {
            const auto offset=signed_divide(signed_word_product(0-first.y,dx),magnitude(dy));
            first.x+=offset;first.y=0;
        } else if(a&2) {
            const auto offset=signed_divide(signed_word_product(382-first.x,dy),magnitude(dx));
            first.y-=offset;first.x=382;
        } else if(a&1) {
            const auto offset=signed_divide(signed_word_product(0-first.x,dy),magnitude(dx));
            first.y+=offset;first.x=0;
        } else return false;
    }
    throw std::runtime_error("Vector clipping failed to converge");
}
LinePoint clip_near_plane(GameMemory& memory,const TransformedVectorVertex& legal,const TransformedVectorVertex& illegal) {
    const auto x=arithmetic_right(legal.x,12),y=arithmetic_right(legal.y,12);
    const auto distance=magnitude(legal.z-illegal.z);
    const auto dx=arithmetic_right(illegal.x,12)-x,dy=arithmetic_right(illegal.y,12)-y;
    const auto projected_x=x+signed_divide(signed_word_product(legal.z,dx),distance);
    const auto projected_y=y+signed_divide(signed_word_product(legal.z,dy),distance);
    // Retail near clipping uses 120 even in PAL mode.
    return {192+(projected_x<<5),120+(projected_y<<5),memory.read_long(0xf03fdc)<<8};
}
void raster_vector_line(GameMemory& memory,GameAddress framebuffer,LinePoint first,LinePoint second,uint32_t color,unsigned copies,bool timing_only=false) {
    const auto dx=second.x-first.x,dy=second.y-first.y;
    const auto ax=magnitude(dx),ay=magnitude(dy);
    if(!ax && !ay)return;
    const bool x_major=ay<ax;
    const auto length=(x_major?ax:ay)+1;
    const auto gradient=signed_divide((x_major?dy:dx)<<16,x_major?ax:ay);
    const auto intensity_step=signed_divide(second.intensity-first.intensity,length);
    for(unsigned copy=0;copy<copies;++copy) {
        memory.issue_blit(BlitTransfer::FillPixels,length,1);
        if(timing_only)continue;
        auto x=(first.x+copy)<<16,y=first.y<<16,intensity=first.intensity;
        for(uint32_t pixel=0;pixel<length;++pixel) {
            const auto px=x>>16,py=y>>16;
            if(px>=384 || py>=280)throw std::runtime_error("Vector blitter step outside captured framebuffer");
            const auto shade=uint16_t((intensity>>16)&255);
            memory.write_word(framebuffer+(py*384+px)*2,uint16_t((color&255)<<8)|shade);
            if(x_major){x+=negative(dx)?0xffff0000u:0x10000u;y+=gradient;}
            else {x+=gradient;y+=negative(dy)?0xffff0000u:0x10000u;}
            intensity=(intensity+intensity_step)&0xffffffu;
        }
    }
}
}
namespace {
void web_panels(WebPicture& web,const WebProjection& projection,const std::array<WebVertex,256>& points,unsigned count){
    if(!count || count>44 || count%2)throw std::runtime_error("Invalid extruded web vertex count");
    // Each original profile point owns a pair of near and far vertices.
    // The closing lane reuses the first pair on closed webs.
    for(unsigned i=0;i<web.lanes.size();++i){
        const auto colour=web.lanes[i];
        const auto left=1+2*i,right=1+(2*i+2)%count;
        auto a=points.at(left),b=points.at(right),c=points.at(left+1),d=points.at(right+1);
        a.shade=b.shade=colour.near_shade;
        c.shade=d.shade=colour.far_shade;
        projection.triangle(web.triangles,{a,b,c},colour.chroma);
        projection.triangle(web.triangles,{d,c,b},colour.chroma);
    }
    web.lanes.clear();

}
template<class Transform>
void render_vector_connections(GameMemory& memory,GameAddress framebuffer,bool hide_color_one,Transform&& transform) {
    if((framebuffer&7) || uint64_t(framebuffer)+384*280*2>GameMemory::ram_size)
        throw std::runtime_error("Unvalidated vector framebuffer");
    auto* field=memory.photons;
    const bool enhanced=field && field->enhanced_web;
    const WebProjection projection{hide_color_one?192.:double(memory.read_long(0xf03efc)),
        hide_color_one?((memory.read_long(0xf03fd0)&32)?140.:120.):double(memory.read_long(0xf03ef8)),field?double(field->side_margin):0.};
    std::array<WebVertex,256> points{};
    const auto point=[&](const TransformedVectorVertex& p){
        return WebVertex{{p.precise_x,p.precise_y,p.precise_depth},
            p.precise_depth<1?double(memory.read_long(0xf03fdc))/256.:double(p.intensity)/65536.};
    };
    auto connections=memory.read_long(input+56);auto color=memory.read_long(input+64);
    const auto spiker=memory.read_long(0xcb28);
    const bool spiral=enhanced && spiker && spiker<GameMemory::ram_size-44 &&
                      connections==memory.read_long(spiker+40);
    const float stroke=((memory.read_long(0xf03fd0)&2)?1.f:2.f)*(spiral?.45f:1.f);
    for(unsigned group=0;group<65536;++group) {
        const auto index=memory.read_word(connections);connections+=2;
        if(!index){
            if(enhanced && field->web.capturing && !field->web.lanes.empty())
                web_panels(field->web,projection,points,memory.read_long(input+60));
            return;
        }
        const auto fixed=transform(index);
        if(enhanced)points.at(index)=point(fixed);
        bool terminated=false;
        for(unsigned edge=0;edge<65536;++edge) {
            const auto command=memory.read_word(connections);connections+=2;
            const auto next=uint16_t(command&255),new_color=uint16_t(command>>8);
            if(new_color)color=new_color;
            if(!next){terminated=true;break;}
            memory.spend_gpu_cycles(448); // connection decode, clip, and line parameter setup
            const auto moving=transform(next);
            if(enhanced)points.at(next)=point(moving);
            if(hide_color_one && color==1)continue;
            if(enhanced){
                auto a=points[next],b=points[index];
                if(projection.clip_beam(a,b))field->web.beams.push_back({
                    projection.project(a),projection.project(b),uint8_t(color),stroke});
                if(!memory.tracks_gpu_time())continue;
            }
            LinePoint first{moving.screen_x,moving.screen_y,moving.intensity};
            LinePoint second{fixed.screen_x,fixed.screen_y,fixed.intensity};
            if(negative(first.intensity) || negative(second.intensity)) {
                if(first.intensity==second.intensity)continue;
                if(negative(second.intensity))second=clip_near_plane(memory,moving,fixed);
                else first=clip_near_plane(memory,fixed,moving);
            }
            if(clip_vector_line(first,second))raster_vector_line(memory,framebuffer,first,second,color,
                                                                  (memory.read_long(0xf03fd0)&2)?1:2,enhanced);
        }
        if(!terminated)throw std::runtime_error("Unterminated vector connection group");
    }
    throw std::runtime_error("Unterminated vector connection stream");
}
uint32_t matrix_dot(const std::array<uint32_t,9>& matrix,unsigned row,const std::array<uint32_t,3>& point) {
    return signed_word_product(matrix[row*3],point[0])+signed_word_product(matrix[row*3+1],point[1])+signed_word_product(matrix[row*3+2],point[2]);
}
}
void render_segmented_line(GameMemory& m,GameAddress framebuffer) {
    const auto count=m.read_long(input+28);
    if (!count || count>65536) throw std::runtime_error("Unvalidated segmented line count");
    std::array<uint32_t,3> position,step;
    for (unsigned axis=0;axis<3;++axis) {
        position[axis]=m.read_long(input+4*axis);
        step[axis]=signed_divide(m.read_long(input+12+4*axis)-position[axis],count);
    }
    auto seed=m.read_long(input+32);
    const auto jitter=[&]() {
        seed=(seed>>1)^((seed&1)?0xb8u:0u);
        return (seed-128)<<10;
    };
    const auto maximum=m.read_long(0xf03fd8),peak=m.read_long(0xf03fdc);
    const auto project=[&](const std::array<uint32_t,3>& p) {
        const auto depth=p[2]>>14;
        const auto relative=maximum-depth;
        uint32_t brightness=0;
        if (!negative(relative)) {
            const auto scaled=(relative&65535)*(peak&65535);
            brightness=(maximum?scaled/maximum:0xffffffffu)<<8;
        }
        const auto screen_axis=[&](uint32_t v,GameAddress center) {
            const auto divided=depth?signed_divide(v,depth):(negative(v)?1u:0xffffffffu);
            return m.read_long(center)+arithmetic_right(divided,7);
        };
        LinePoint point{screen_axis(p[0],0xf03efc),screen_axis(p[1],0xf03ef8),brightness};
        if(m.photons && m.photons->enhanced_web){
            const double divisor=std::max(1.,double(p[2])/16384.)*128;
            point.precise_x=float(m.read_long(0xf03efc)+int32_t(p[0])/divisor);
            point.precise_y=float(m.read_long(0xf03ef8)+int32_t(p[1])/divisor);
        }
        return point;
    };
    auto start=project(position);
    const auto height=(m.read_long(0xf03fd0)&32)?280u:240u;
    const auto color=m.read_long(input+24);
    for (unsigned i=1;i<=count;++i) {
        for (unsigned axis=0;axis<3;++axis) position[axis]+=step[axis];
        auto endpoint=position;
        if (i<count) {endpoint[0]+=jitter();endpoint[1]+=jitter();}
        const auto end=project(endpoint);
        // Ox discards the entire segment if either endpoint is outside.
        if (start.x<384 && end.x<384 && start.y<height && end.y<height)
        {
            if(m.photons && m.photons->enhanced_web){
                m.photons->web.beams.push_back({{start.precise_x,start.precise_y,float(start.intensity>>16)},
                    {end.precise_x,end.precise_y,float(end.intensity>>16)},uint8_t(color),1.f});
                if(m.tracks_gpu_time())raster_vector_line(m,framebuffer,start,end,color,1,true);
            }else raster_vector_line(m,framebuffer,start,end,color,1);
        }
        start=end;
    }
}

void render_vector_object(GameMemory& memory,GameAddress framebuffer,GameAddress claw) {
    auto context=initialize_vector_transform(memory);
    if(claw && memory.photons && memory.photons->enhanced_web)
        context.claw_pose=next_claw_pose(memory,claw,memory.read_long(claw),true);
    std::array<std::optional<TransformedVectorVertex>,45> cache;
    render_vector_connections(memory,framebuffer,true,[&](uint16_t index){
        if(!memory.photons || !memory.photons->enhanced_web)return transform_vector_vertex(memory,context,index);
        auto& vertex=cache.at(index);
        if(!vertex)vertex=transform_vector_vertex(memory,context,index);
        return *vertex;
    });
}
void render_matrix_vector_object(GameMemory& memory,GameAddress framebuffer) {
    std::array<uint32_t,9> viewer;
    for(unsigned i=0;i<9;++i)viewer[i]=memory.read_long(0xf03f18+i*4);
    auto object=compose_orientation(memory,memory.read_long(input+40),memory.read_long(input+48),memory.read_long(input+44));
    for(unsigned i=0;i<9;++i)memory.write_long(0xf03f3c+i*4,object[i]);
    const auto original_object=object;
    for(unsigned column=0;column<3;++column) {
        const std::array<uint32_t,3> point{original_object[column],original_object[3+column],original_object[6+column]};
        for(unsigned row=0;row<3;++row) {
            const auto index=row*3+column;
            object[index]=arithmetic_right(matrix_dot(viewer,row,point),7);
            memory.write_long(0xf03f3c+index*4,object[index]);
        }
    }
    std::array<uint32_t,3> offset,local,translation;
    for(unsigned i=0;i<3;++i) {
        offset[i]=memory.read_long(0xf03f0c+i*4);
        local[i]=arithmetic_right(memory.read_long(input+4+i*4)-offset[i],8);
    }
    for(unsigned row=0;row<3;++row)translation[row]=(matrix_dot(viewer,row,local)<<1)+offset[row];
    const auto vertices=memory.read_long(input+52),horizontal_scale=memory.read_long(input+20);
    const auto shift=memory.read_long(0xf03fd4)-8;
    render_vector_connections(memory,framebuffer,false,[&](uint16_t index){
        if(!index)throw std::runtime_error("Invalid matrix-vector vertex index");
        const auto source=vertices+(index-1)*12;
        std::array<uint32_t,3> point;
        for(unsigned i=0;i<3;++i)point[i]=memory.read_long(source+i*4)-memory.read_long(input+28+i*4);
        point[0]=signed_word_product(horizontal_scale,point[0]);
        for(auto& value:point)value<<=8;
        std::array<uint32_t,3> transformed;
        for(unsigned row=0;row<3;++row)transformed[row]=variable_arithmetic_shift(arithmetic_right(matrix_dot(object,row,point),7),shift)+translation[row];
        const auto full_depth=transformed[2];
        transformed[2]=arithmetic_right(full_depth,14);
        auto result=project_vector_vertex(memory,transformed[0],transformed[1],transformed[2],memory.read_long(0xf03efc),memory.read_long(0xf03ef8));
        if(memory.photons && memory.photons->enhanced_web){
            std::array<double,3> precise{};
            for(unsigned row=0;row<3;++row){
                double rotated=0,translated=int32_t(offset[row]);
                for(unsigned k=0;k<3;++k){
                    double coefficient=0;
                    for(unsigned j=0;j<3;++j)
                        coefficient+=int16_t(viewer[3*row+j])*int16_t(original_object[3*j+k])/128.;
                    rotated+=coefficient*int16_t(point[k])/128.;
                    const auto delta=int32_t(memory.read_long(input+4+k*4)-offset[k]);
                    translated+=2*int16_t(viewer[3*row+k])*signed_operand(delta/256.);
                }
                precise[row]=std::ldexp(rotated,-int32_t(shift))+translated;
            }
            result.precise_x=precise[0]/128.;result.precise_y=precise[1]/128.;result.precise_depth=precise[2]/16384.;
        }
        return result;
    });
}

}
