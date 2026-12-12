#include "particle_renderer.h"
#include "photon_field.h"
#include <array>
#include <bit>
#include <stdexcept>
namespace tempest2000 {
namespace {
bool negative(uint32_t v){return bool(v&0x80000000u);}
uint32_t absolute(uint32_t v){return negative(v)?0u-v:v;}
uint32_t asr(uint32_t v,unsigned n){return (v>>n)|(negative(v)?0xffffffffu<<(32-n):0u);}
uint32_t divide(uint32_t v,uint32_t divisor){const auto q=divisor?absolute(v)/divisor:0xffffffffu;return negative(v)?0u-q:q;}
uint32_t product(uint32_t a,uint32_t b){return uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(a)))*int32_t(std::bit_cast<int16_t>(uint16_t(b))));}
uint32_t sine(GameMemory&m,uint32_t phase){return uint32_t(m.read_byte(0x30000+(phase&255u)))-128u;}
uint32_t depth_intensity(GameMemory&m,uint32_t depth,bool doubled){
 auto max=m.read_long(0xf03fd8);if(doubled)max<<=1;
 const auto remaining=max-depth;
 if(negative(remaining))return 0;
 const auto product=(remaining&0xffffu)*(m.read_long(0xf03fdc)&0xffffu);
 return (max?product/max:0xffffffffu)>>8;
}
// A particle footprint is expressed in original pixel units. Wider points
// share the star light profile and retain the centre of the original stamp.
void point(GameMemory& m,GameAddress fb,float x,float y,uint16_t colour,unsigned weight){
 if(m.photons && m.photons->glowing_stars){
  const float centre=(weight-1)*0.5f;
  m.photons->stars.push_back({x+centre,y+centre,colour,float(weight)});
  return;
 }
 const auto address=fb+2*(uint32_t(y)*384+uint32_t(x));
 for(unsigned row=0;row<weight;++row)
  for(unsigned col=0;col<weight;++col)m.write_word(address+row*768+col*2,colour);
}
float projected(uint32_t value,uint32_t divisor){
 return divisor?float(int32_t(value))/(128.f*divisor):0.f;
}
bool photons(const GameMemory& m){return m.photons && m.photons->glowing_stars;}
bool visible_x(const GameMemory& m,uint32_t x,unsigned right){
 const int margin=photons(m)?int(m.photons->side_margin):0;
 return int32_t(x)>=-margin && int32_t(x)<int(right)+margin;
}
void ring(GameMemory&m,GameAddress fb,const std::array<uint32_t,12>&p,unsigned kind=0){
 const auto count=p[0],divisor=p[3]>>14,raw_radius=kind?p[5]:absolute(p[5]);
 if(count>4096)throw std::runtime_error("Unvalidated particle ring count");
 const auto step=count?256u/count:0xffffffffu;
 const auto cx=asr(divide(p[1],divisor),7)+(kind?192u:m.read_long(0xf03efc));
 const auto cy=asr(divide(p[2],divisor),7)+(kind?((m.read_long(0xf03fd0)&32u)?140u:120u):m.read_long(0xf03ef8));
 const auto radius=asr(divide(raw_radius,divisor),7);
 const auto colour=(p[4]<<8)|(kind==1?depth_intensity(m,divisor,false):(255u-(raw_radius>>16)));
 const auto ymax=(m.read_long(0xf03fd0)&32u)?278u:238u;
 auto phase=p[6];
 for(uint32_t i=0;i<=count;++i){
  const auto x=cx+asr(product(sine(m,phase),radius),8);
  const auto y=cy+asr(product(sine(m,phase+64),radius),8);
  if(visible_x(m,x,382)&&!negative(y)&&negative(y-ymax)){
   float px=float(x),py=float(y);
   if(photons(m) && divisor){
    const float r=projected(raw_radius,divisor);
    px=float(kind?192u:m.read_long(0xf03efc))+projected(p[1],divisor)+int32_t(sine(m,phase))*r/256;
    py=float(kind?((m.read_long(0xf03fd0)&32u)?140u:120u):m.read_long(0xf03ef8))+projected(p[2],divisor)+int32_t(sine(m,phase+64))*r/256;
   }
   point(m,fb,px,py,uint16_t(colour),kind==1?2:1);
  }
  phase+=step;
 }
}
void sphere(GameMemory&m,GameAddress fb,const std::array<uint32_t,12>&p,bool ox=false){
 const auto ymax=ox?((m.read_long(0xf03fd0)&32u)?279u:239u):279u;
 const auto xmid=ox?191u:m.read_long(0xf03efc),ymid=ox?(ymax>>1):m.read_long(0xf03ef8);
 const auto inner=p[6],outer=p[7];
 if(!inner || !outer || inner>4096 || outer>4096 || uint64_t(inner)*outer>1048576)throw std::runtime_error("Unvalidated particle sphere count");
 auto twist=p[5];
 for(uint32_t j=0;j<outer;++j){auto phase=p[4];
  for(uint32_t i=0;i<inner;++i){
   const auto vx=product(sine(m,phase),p[3]),vy=product(sine(m,phase+64),p[3]);
   phase+=p[8];
   const auto z=product(vx,0u-sine(m,twist))+p[2];
   const auto x3=product(vx,sine(m,twist+64))+p[0],y3=(vy<<7)+p[1];
   if(!negative(z)){
    const auto divisor=asr(z,14)+1;
    const auto x=asr(divide(x3,divisor),7)+xmid;
    const auto y=asr(divide(y3,divisor),7)+ymid;
    if(visible_x(m,x,383)&&!negative(y)&&negative(y-ymax)){
     const auto intensity=(((255u-((divisor>>4)&255u))&0xffffu)*(p[11]&0xffffu))>>8;
     point(m,fb,photons(m)?xmid+projected(x3,divisor):float(x),
         photons(m)?ymid+projected(y3,divisor):float(y),uint16_t((p[10]<<8)|intensity),1);
    }
   }
   phase+=p[8]; // Both original increments are observable; keep both.
  }
  twist+=p[9];
 }
}
}
void render_horse_particles(GameMemory&m,GameAddress fb,uint32_t selector){
 if(selector!=1 && selector!=2)throw std::runtime_error("Unreconstructed horse particle selector");
 if((fb&7)||uint64_t(fb)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated particle framebuffer");
 std::array<uint32_t,12>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 if(selector==1)ring(m,fb,p);else sphere(m,fb,p);
}
void render_xcamel_particles(GameMemory&m,GameAddress fb,uint32_t selector){
 if(selector>=1 && selector<=4)throw std::runtime_error("Unreconstructed xcamel particle selector");
 if((fb&7)||uint64_t(fb)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated particle framebuffer");
 std::array<uint32_t,12>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 if(selector==6 || selector==7){ring(m,fb,p,selector==6?1:2);return;}
 const auto depth=p[2]>>14;
 const auto x=asr(divide(p[0],depth),7)+192u;
 const auto y=asr(divide(p[1],depth),7)+((m.read_long(0xf03fd0)&32u)?140u:120u);
 if(visible_x(m,x,382)&&!negative(y)&&negative(y-278u)){
  const auto colour=uint16_t((p[3]<<8)|depth_intensity(m,depth,true));
  point(m,fb,photons(m)?192.f+projected(p[0],depth):float(x),
        photons(m)?((m.read_long(0xf03fd0)&32u)?140.f:120.f)+projected(p[1],depth):float(y),colour,2);
 }
}

void render_starfield(GameMemory&m,GameAddress fb,bool matrix_program){
 if((fb&7)||uint64_t(fb)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated starfield framebuffer");
 const auto vx=m.read_long(0xf03f64),vy=m.read_long(0xf03f68),vz=m.read_long(0xf03f6c);
 const auto source=m.read_long(0xf03f70),stars=m.read_long(source);
 const auto streaks=m.read_long(0xf03f74),separation=m.read_long(0xf03f78);
 if(!stars || stars>65536 || streaks>4096)throw std::runtime_error("Unvalidated starfield iteration count");
 // Goat's starfield retains its fixed 240-row bounds even in PAL mode.
 const auto height=(!matrix_program&&(m.read_long(0xf03fd0)&32u))?280u:240u;
 for(uint32_t star=0;star<stars;++star){
  const auto record=source+4+star*32;
  const auto sx=m.read_long(record)-vx,sy=m.read_long(record+4)-vy;
  auto z=m.read_long(record+8)-vz;
  for(uint32_t streak=0;streak<=streaks;++streak){
   z&=0x1ffffffu;
   const auto intensity=255u-(z>>17),divisor=(z>>14)+1;
   const auto colour=uint16_t(m.read_word(record+12)|intensity);
   if(m.photons && m.photons->glowing_stars){
    const double scale=1.0/(128.0+double(z)/128.0);
    const float x=float(192.0+int32_t(sx)*scale),y=float(height*0.5+int32_t(sy)*scale);
    if(x>=-4.f-m.photons->side_margin && x<388.f+m.photons->side_margin && y>=-4 && y<height+4)m.photons->stars.push_back({x,y,colour});
   }else{
    const auto x=asr(divide(sx,divisor),7)+192u,y=asr(divide(sy,divisor),7)+(height>>1);
    if(!negative(x)&&!negative(y)&&negative(x-384u)&&negative(y-height))
     m.write_word(fb+(y*384+x)*2,colour);
   }
   z+=separation;
  }
 }
}

void render_star_plane(GameMemory& m,GameAddress fb) {
    const auto count=m.read_long(0xf03f60);
    if (!count || count>65536) throw std::runtime_error("Unvalidated star plane count");
    const auto color=uint16_t(m.read_long(0xf03f64));
    const auto x_offset=m.read_long(0xf03f68), y_offset=m.read_long(0xf03f6c);
    auto x_seed=m.read_long(0xf03f70), y_seed=m.read_long(0xf03f74);
    for (uint32_t star=0;star<count;++star) {
        x_seed=(x_seed>>1)^((x_seed&1)?0x110u:0u);
        y_seed=(y_seed>>1)^((y_seed&1)?0xb8u:0u);
        const auto x=(x_seed+x_offset)&511u, y=(y_seed+y_offset)&511u;
        if(m.photons && m.photons->glowing_stars){
            // Wrap the fractional centre in the same 512-unit plane as the seed.
            const float px=float(x)+m.photons->plane_fraction_x,py=float(y)+m.photons->plane_fraction_y;
            const float sy=py>=508?py-512:py;
            const float margin=float(m.photons->side_margin);
            if(sy<284){
                // A wide view can see both ends of this repeating 512-cell plane.
                for(float sx:{px-512,px,px+512})
                    if(sx>=-4-margin && sx<388+margin)m.photons->stars.push_back({sx,sy,color});
            }
        }else if(x<384 && y<280)m.write_word(fb+(y*384+x)*2,color);
    }
}

void render_ox_tunnel_arcs(GameMemory& m,GameAddress framebuffer,uint16_t travel) {
    constexpr GameAddress in=0xf03f60;
    const auto table=m.read_long(in),global_phase=m.read_long(in+4);
    const auto newest=m.read_long(in+8)>>16;
    const auto x_offset=m.read_long(in+12),y_offset=m.read_long(in+16);
    const unsigned height=(m.read_long(0xf03fd0)&32)?280:240;
    for(unsigned ring_index=0;ring_index<64;++ring_index) {
        // Original GPU timings for 64 rings, each with three arcs. Invisible
        // points still run the projection and clipping instructions.
        m.spend_gpu_cycles(220);
        const auto ring=table+16*((newest-ring_index)&63);
        const unsigned depth=550-8*ring_index;
        const auto project=[&](uint32_t value){
            if(!travel)return divide(value,depth);
            return uint32_t(int64_t(int32_t(value))*65536/((depth<<16)-8u*travel));
        };
        const auto center_x=192+asr(project(x_offset),7);
        const auto center_y=height/2+asr(project(y_offset),7);
        const auto signed_radius=int32_t(std::bit_cast<int8_t>(m.read_byte(ring+3)));
        const auto radius=asr(project(uint32_t(signed_radius)<<16),7);
        const auto base_phase=global_phase+m.read_byte(ring);
        for(unsigned arc=0;arc<3;++arc) {
            const auto entry=ring+4+4*arc;
            const auto length=m.read_byte(0x30000+m.read_byte(entry));
            const unsigned pixels=1+m.read_byte(entry+1);
            const auto colour=uint16_t((m.read_byte(entry+2)<<8)|(64+3*ring_index));
            auto phase=(base_phase-(length>>1)+m.read_byte(entry+3))<<8;
            const unsigned step=(length<<8)/pixels;
            unsigned plotted=0;
            for(unsigned i=0;i<pixels;++i,phase+=step) {
                const auto px=center_x+asr(product(sine(m,phase>>8),radius),8);
                const auto py=center_y+asr(product(sine(m,(phase>>8)+64),radius),8);
                if(visible_x(m,px,384) && py<height){
                    float x=float(px),y=float(py);
                    if(photons(m)){
                        const float r=int32_t(project(uint32_t(signed_radius)<<16))/128.f;
                        x=192.f+int32_t(project(x_offset))/128.f+int32_t(sine(m,phase>>8))*r/256;
                        y=height*.5f+int32_t(project(y_offset))/128.f+int32_t(sine(m,(phase>>8)+64))*r/256;
                    }
                    point(m,framebuffer,x,y,colour,1);plotted+=px<384;
                }
            }
            m.spend_gpu_cycles(52*pixels+10*plotted);
        }
    }
}
void render_ox_point_model(GameMemory& m,GameAddress framebuffer) {
    constexpr GameAddress inputs=0xf03f60;
    auto points=m.read_long(inputs);
    const auto count=m.read_word(points);
    if (!count)throw std::runtime_error("Empty Jaguar point model");
    const auto x_offset=m.read_long(inputs+4),y_offset=m.read_long(inputs+8),z_offset=m.read_long(inputs+12);
    const auto x_scale=m.read_long(inputs+16),y_scale=m.read_long(inputs+20),z_scale=m.read_long(inputs+24);
    const auto colour=m.read_long(inputs+28)<<8,angle=m.read_long(inputs+32);
    const auto sin=sine(m,angle),cos=sine(m,angle+64);
    const unsigned max_y=(m.read_long(0xf03fd0)&32)?279:239;
    points+=2;
    for(unsigned i=0;i<count;++i,points+=6) {
        const auto x=product(m.read_word(points),x_scale);
        const auto y=product(m.read_word(points+2),y_scale);
        const auto depth=z_offset+(product(m.read_word(points+4),z_scale)<<14);
        if (negative(depth))continue;
        const auto divisor=(depth>>14)+1;
        const auto rotated_x=x_offset+((product(x,cos)+product(y,sin))<<6);
        const auto rotated_y=y_offset+((product(y,cos)+product(0u-x,sin))<<6);
        const auto px=191+asr(divide(rotated_x,divisor),7);
        const auto py=(max_y>>1)+asr(divide(rotated_y,divisor),7);
        if(!visible_x(m,px,383) || py>=max_y)continue;
        const auto value=uint16_t(colour|(255-((divisor>>2)&255)));
        point(m,framebuffer,photons(m)?191.f+projected(rotated_x,divisor):float(px),
              photons(m)?float(max_y>>1)+projected(rotated_y,divisor):float(py),value,2);
    }
}

void render_ox_sphere(GameMemory&m,GameAddress fb){
 if((fb&7)||uint64_t(fb)+384*280*2>GameMemory::ram_size)throw std::runtime_error("Unvalidated particle framebuffer");
 std::array<uint32_t,12>p;for(unsigned i=0;i<p.size();++i)p[i]=m.read_long(0xf03f60+i*4);
 sphere(m,fb,p,true);
}

}
