#pragma once
#include <array>
#include <memory>
#include <algorithm>
#include <vector>
#include <span>
#include <functional>
#include <cstdint>

namespace tempest2000 {

enum class DrawRole : uint8_t {
    other, starfield, web, enemy, enemy_shot, player_shot, claw, droid, power_up, spawn, particle, bolt, sprite, star_plane
};
// draw_vex (d_obj's object table, yak.s) and solids (the priority list's table) entry -> role.
constexpr DrawRole role_for_draw_vex(unsigned entry){
    switch(entry){
    case 1:case 2:case 3:case 4:case 13:return DrawRole::enemy;  // draw, draw_z, draw_vxc, draw_spike, drawsphere
    case 5:case 6:case 14:case 15:return DrawRole::particle;     // draw_pixex, draw_mpixex, draw_fw, dmpix
    case 7:return DrawRole::sprite;                              // draw_oneup
    case 8:return DrawRole::spawn;                               // draw_pel (and negative-type pixels)
    case 10:case 11:return DrawRole::power_up;                   // draw_pring, draw_prex
    case 12:return DrawRole::player_shot;                        // dxshot
    case 16:case 17:return DrawRole::claw;                       // dsclaw, dsclaw2
    default:return DrawRole::other;                              // rrts, changex
    }
}
constexpr DrawRole role_for_solid(unsigned entry){
    switch(entry){
    case 3:case 7:case 20:return DrawRole::enemy_shot;           // s_shot, ringbull
    case 9:return DrawRole::particle;                            // draw_pixex
    case 10:case 17:return DrawRole::power_up;                   // draw_pup1, draw_pprex
    case 12:return DrawRole::claw;                               // draw_h2hclaw
    case 14:case 16:return DrawRole::player_shot;                // draw_h2hshot, dxshot
    case 26:return DrawRole::droid;                              // draw_adroid
    case 0:case 11:return DrawRole::other;                       // rrts, draw_gate
    default:return DrawRole::enemy;                              // flippers, tankers, fuseballs, pulsars, beasts ...
    }
}
struct WebCameraPoint {double x,y,z;};
struct WebPoint {float x,y,shade;};
struct WebBeam {WebPoint first,last;uint8_t chroma;float weight;DrawRole role=DrawRole::other;};
struct WebTriangle {std::array<WebPoint,3> points;uint8_t chroma; std::array<uint8_t,3> vertex_chroma{}; bool multicolour=false;DrawRole role=DrawRole::other;};
struct HeatedBlade {
    std::array<WebTriangle,2> faces;
    float lag_x,lag_y,radius;
};
// Premultiplied ARGB coverage, resolved over transparent black.
struct TriangleTile {
    int x=0,y=0,width=0,height=0;
    std::vector<uint32_t> pixels;
};
struct PhotonField;
struct FrameImage;
struct PageRect {unsigned left,top,right,bottom; bool viewport_width=false;};
struct GroundRow {
    int32_t x=0;
    uint32_t step=0,row=0;
    int32_t light=256; // Outside the projected plane.
};
struct RasterText {
    uint32_t* pixels=nullptr;
    unsigned pitch=0;
    PageRect bounds{};
    virtual ~RasterText()=default;
};
struct RasterPage {
    virtual ~RasterPage()=default;
    virtual std::shared_ptr<RasterPage> clone()=0;
    virtual std::shared_ptr<RasterPage> clone_clearing_rows(PageRect band){
        auto copy=clone();
        copy->erase(std::span(&band,1));
        return copy;
    }
    virtual std::shared_ptr<RasterPage> reframe(unsigned){return clone();}
    virtual unsigned margin()const{return 0;}
    // (collection) something was drawn into the margin since the page was last cleared whole: only then does the
    // page claim the screen's side columns (extend_line), so an empty overlay no longer hides the page under it
    virtual bool margin_used()const{return margin()!=0;}
    virtual unsigned drawn_rows() const=0;
    virtual std::shared_ptr<RasterText> begin_text(unsigned,unsigned){return {};}
    virtual void finish_text(RasterText&){}
    virtual void erase(std::span<const PageRect>)=0;
    virtual void read(const std::function<void(const uint32_t*,size_t)>&)=0;
};
struct RasterPicture {
    virtual ~RasterPicture()=default;
    virtual void download(std::vector<uint32_t>&) const=0;
};
class TriangleRasterizer {
public:
    virtual std::shared_ptr<RasterPage> create_page(unsigned){return {};}
    virtual bool wide_pages()const{return false;}
    virtual std::shared_ptr<RasterPage> create_viewport_page(unsigned scale,unsigned){return create_page(scale);}
    virtual bool draw_blade(RasterPage&,const HeatedBlade&){return false;}
    virtual bool draw_shot(RasterPage&,std::span<const uint8_t>,unsigned,float,float,float){return false;}
    virtual bool ground_plane(RasterPage&,std::span<const uint8_t>,std::span<const GroundRow>,
                              unsigned,unsigned,bool){return false;}
    virtual bool nested_layers()const{return false;}
    virtual bool layered_crt()const{return false;}
    virtual bool groups_adjacent_faces()const{return false;}
    virtual std::shared_ptr<RasterPicture> upload_picture(const FrameImage&){return {};}
    virtual bool store_page(RasterPage&,const RasterPicture&,unsigned,unsigned,unsigned source_x=0){return false;}
    virtual bool draw_page(RasterPage&,const PhotonField&,unsigned,float){return false;}
    virtual std::shared_ptr<RasterPicture> scan_pages(const std::array<RasterPage*,3>&,
        std::span<const uint32_t>,unsigned,unsigned,unsigned){return {};}
    virtual ~TriangleRasterizer()=default;
};
struct WebLaneColour {uint8_t chroma;float near_shade,far_shade;};
struct WebVertex {WebCameraPoint camera;double shade;};
struct WebProjection {
    double cx,cy,side_margin=0;
    double distance(const WebVertex& v,unsigned plane) const{
        const auto& p=v.camera;
        switch(plane){
        case 0:return p.z-1;
        case 1:return p.x+(cx+8+side_margin)*p.z;
        case 2:return (392-cx+side_margin)*p.z-p.x;
        case 3:return p.y+(cy+8)*p.z;
        default:return (288-cy)*p.z-p.y;
        }
    }
    static WebVertex crossing(const WebVertex& a,const WebVertex& b,double da,double db){
        const auto t=da/(da-db);
        const auto mix=[t](double x,double y){return x+t*(y-x);};
        return {{mix(a.camera.x,b.camera.x),mix(a.camera.y,b.camera.y),mix(a.camera.z,b.camera.z)},mix(a.shade,b.shade)};
    }
    WebPoint project(const WebVertex& v) const{
        return {float(cx+v.camera.x/v.camera.z),float(cy+v.camera.y/v.camera.z),float(std::clamp(v.shade,0.,255.))};
    }
    bool clip_beam(WebVertex& a,WebVertex& b) const{
        for(unsigned plane=0;plane<5;++plane){
            const auto da=distance(a,plane),db=distance(b,plane);
            if(da<0 && db<0)return false;
            if(da<0)a=crossing(a,b,da,db);
            else if(db<0)b=crossing(a,b,da,db);
        }
        return true;
    }
    void triangle(std::vector<WebTriangle>& dest,std::array<WebVertex,3> input,uint8_t chroma) const{
        std::array<WebVertex,10> poly{},clipped{};
        std::copy(input.begin(),input.end(),poly.begin());
        unsigned count=3;
        for(unsigned plane=0;plane<5 && count;++plane){
            unsigned next=0;
            auto a=poly[count-1];auto da=distance(a,plane);
            for(unsigned i=0;i<count;++i){
                const auto b=poly[i];const auto db=distance(b,plane);
                if((da<0)!=(db<0))clipped[next++]=crossing(a,b,da,db);
                if(db>=0)clipped[next++]=b;
                a=b;da=db;
            }
            poly.swap(clipped);count=next;
        }
        for(unsigned i=2;i<count;++i)dest.push_back({{project(poly[0]),project(poly[i-1]),project(poly[i])},chroma});
    }
};
struct WebPicture {
    std::vector<WebBeam> beams;
    std::vector<WebTriangle> triangles;
    std::vector<WebLaneColour> lanes;
    bool capturing=false;
    void clear(){beams.clear();triangles.clear();lanes.clear();capturing=false;}
};
}
