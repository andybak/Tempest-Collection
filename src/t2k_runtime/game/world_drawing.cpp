#include "world_drawing.h"
#include "render_profile.h"
#include "native_buffers.h"
#include "web_geometry.h"
#include "frame_scene_updates.h"
#include "object_traversal.h"
#include "basic_object_updates.h"
#include "draw_preparation.h"
#include "gpu_storage.h"
#include "game_effects.h"
#include "hud_drawing.h"
#include "gpu_framebuffer.h"
#include "player_placement.h"
#include "priority_drawing.h"
#include <bit>
#include <string>

namespace tempest2000 {
namespace {
constexpr GameAddress inputs=0xf03f60, selector=0xf03ffc, llama=0x81a526;
constexpr GameAddress web=0xcac8, viewpoint=0xe332;

ConditionCodes submit(GameMemory& m, DrawPreparation draw,GameAddress claw=0) {
    if (draw.program) submit_gpu_draw(m,draw.program,draw.particle_pixels,false,claw);
    return draw.flags;
}

std::array<uint32_t,3> relative_position(GameMemory& m,GameAddress o) {
    return {m.read_long(o+4)-m.read_long(viewpoint),m.read_long(o+8)-m.read_long(viewpoint+4),
            m.read_long(o+12)-m.read_long(viewpoint+8)};
}

void draw_superzapper_bolts(GameMemory& m,const BoltFractions& fractions) {
    const GameMemory::RoleScope role(m,DrawRole::bolt);
    auto claw=m.read_long(0xcb08);
    if (m.read_word(0xea50)) claw=m.read_long(claw+56);
    if (claw==0xffffffffu) return;
    const auto lane=query_web(m,claw,WebQuery::current_lane,0);
    m.write_long(0xf03efc,192);
    m.write_long(0xf03ef8,static_cast<uint16_t>(120+m.read_word(0xea96)));
    m.write_long(selector,0);
    // The cartridge connects the far edge first, then the near edge.
    for (const unsigned edge : {2u,0u}) {
        for (unsigned axis=0;axis<3;++axis)
            m.write_long(inputs+4*axis,m.read_long(0xe862+4*axis)-m.read_long(viewpoint+4*axis));
        m.write_long(inputs+12,((uint32_t(lane.words[edge])<<16)|fractions[edge])-m.read_long(viewpoint));
        m.write_long(inputs+16,((uint32_t(lane.words[edge+1])<<16)|fractions[edge+1])-m.read_long(viewpoint+4));
        m.write_long(inputs+20,m.read_long(claw+12)-m.read_long(viewpoint+8));
        m.write_long(inputs+24,m.read_word(0xe3c0)&255);
        m.write_long(inputs+28,32);
        m.write_long(inputs+32,(m.read_word(0xe37e)&255)|1);
        submit_gpu_draw(m,0x81e10e);
    }
}

void draw_depth_layers(GameMemory& m,GameAddress o,GameAddress claw=0) {
    submit(m,prepare_object_draw(m,o,{}),claw);
    const auto base_color=m.read_word(o+40);
    const auto step=uint32_t(int32_t(std::bit_cast<int16_t>(m.read_word(o+36))))<<8;
    auto depth=m.read_long(o+12);
    for (unsigned i=0;i<3;++i) {
        depth+=step;
        m.write_word(o+40,m.read_word(o+40)+m.read_word(o+38));
        m.write_long(inputs+4,m.read_long(o+4)-m.read_long(viewpoint));
        m.write_long(inputs+8,m.read_long(o+8)-m.read_long(viewpoint+4));
        submit(m,prepare_vector_draw(m,o,m.read_long(o),inputs+12,
                                     VectorPreparation::depth_only,depth,0,0,{}),claw);
    }
    m.write_word(o+40,base_color);
}

void draw_expanded_image(GameMemory& m,GameAddress page,uint32_t origin,uint32_t dimensions,
                         uint32_t scale,const std::array<uint32_t,3>& position,bool particles=false) {
    profile::Scope work(profile::Work::effects);
    const uint32_t parameters[]={page,origin,dimensions,scale,scale,0,0,1,
                                 position[0],position[1],position[2]};
    for (unsigned i=0;i<11;++i) m.write_long(inputs+4*i,parameters[i]);
    m.write_long(selector,4);
    submit_gpu_draw(m,0x81ca4a,particles);
}

void draw_one_up(GameMemory& m,GameAddress o) {
    profile::Scope work(profile::Work::effects);
    const auto distance=(uint32_t(uint16_t(150-m.read_word(o+46)))<<16)>>2;
    auto pos=relative_position(m,o);
    draw_expanded_image(m,0x83f400,0x94,0x150032,distance>>2,pos,true);
    auto depth=m.read_long(o+12)-distance;
    if (depth&0x80000000u) return;
    // The first DBRA starts at zero. The second starts at five.
    depth+=2*distance;
    pos[1]-=0x80000;
    for (unsigned i=0;i<6;++i) {
        pos[2]=depth-m.read_long(viewpoint+8);
        draw_expanded_image(m,0x83f400,0xc6,0x15000f,distance>>3,pos,true);
        depth-=distance;
        if (depth&0x80000000u) break;
    }
}

void draw_ring_explosion(GameMemory& m,GameAddress o) {
    profile::Scope work(profile::Work::effects);
    auto pos=relative_position(m,o);
    auto count=m.read_word(o+46);
    auto radius=uint32_t(m.read_word(o+44))<<16;
    m.write_long(selector,7);
    for (unsigned i=0;i<3;++i) {
        m.write_long(inputs,count);
        for (unsigned axis=0;axis<3;++axis) m.write_long(inputs+4*axis+4,pos[axis]);
        m.write_long(inputs+16,pulse_color(m,uint8_t(radius>>16)));
        m.write_long(inputs+20,radius);
        m.write_long(inputs+24,m.read_word(0xe37e)&255);
        submit_gpu_draw(m,0x81d0da);
        pos[2]-=0x40000;radius*=2;count-=2;
    }
}

void draw_firework(GameMemory& m,GameAddress o) {
    profile::Scope work(profile::Work::effects);
    for (unsigned i=0;i<3;++i) m.write_long(inputs+4*i,m.read_long(o+4+4*i));
    const auto color=m.read_word(o+40)&255;
    if (!(m.read_word(o+32)&0x8000)) {
        m.write_long(inputs+12,color);
        m.write_long(selector,5);
        submit_gpu_draw(m,0x81d0da);
        return;
    }
    const auto radius=(m.read_word(o+36)&255)*4;
    m.write_long(inputs+12,radius);
    m.write_long(inputs+16,0);m.write_long(inputs+20,0);
    const auto offset=std::bit_cast<int16_t>(uint16_t((m.read_word(0xe99c)-1)*16));
    for (unsigned i=0;i<4;++i) m.write_long(inputs+24+4*i,m.read_long(0x807494+offset+4*i));
    m.write_long(inputs+40,color);
    m.write_long(inputs+44,255u-radius);
    m.write_long(selector,4);
    submit_gpu_draw(m,0x81e10e);
}

class WorldObjects final : public ObjectCallbacks {
public:
    explicit WorldObjects(std::optional<std::array<uint32_t,3>> position):inherited_position(position){}
    ConditionCodes update(GameMemory& m,GameAddress o,uint16_t type,ConditionCodes cc) override {
        return update_basic_object(m,o,type,cc);
    }
    ConditionCodes draw_pixel(GameMemory& m,GameAddress o,ConditionCodes) override {
        for (unsigned i=0;i<3;++i) {
            const auto coordinate=m.read_long(o+4+i*4);
            if(i==2)m.prepare_gpu_field(DrawBoundary::PixelCameraZ);
            m.write_long(inputs+i*4,coordinate-m.read_long(viewpoint+i*4));
        }
        m.write_long(inputs+12,m.read_byte(0x815936+(m.read_word(o+54)&255)));
        m.write_long(selector,5);
        submit_gpu_draw(m,0x81d0da);
        return moved_long(5,false);
    }
    ConditionCodes draw(GameMemory& m,GameAddress o,uint16_t type,ConditionCodes cc) override {
        switch(type) {
        case 0:return cc;
        case 1:return submit(m,prepare_object_draw(m,o,cc),o);
        case 2:draw_depth_layers(m,o);return cc;
        case 3:{
            const auto shape=m.read_long(o);
            if (shape&0x80000000u) return submit(m,prepare_object_draw(m,o,cc));
            const auto saved=m.read_long(shape+12);
            m.write_long(shape+12,uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(9-m.read_word(o+36))))));
            cc=submit(m,prepare_object_draw(m,o,cc));
            m.write_long(shape+12,saved);
            return moved_long(saved,cc.extend);
        }
        case 4:{
            const auto shape=m.read_long(o), vertices=m.read_long(shape+36);
            m.write_long(shape+20,0);m.write_long(vertices+8,0);
            const auto depth=std::bit_cast<int16_t>(uint16_t(0-m.read_word(o+36)));
            m.write_long(vertices+20,uint32_t(depth>>1));
            return submit(m,prepare_object_draw(m,o,cc));
        }
        case 5:
        case 6: // draw_mpixex also starts its DBRA at zero.
            return submit(m,prepare_effect_draw(m,o,0,EffectPreparation::pixel_explosion,cc));
        case 7:draw_one_up(m,o);return cc;
        case 8:return draw_pixel(m,o,cc);
        case 9:return convert_death_effect(m,o);
        case 10:return submit(m,prepare_effect_draw(m,o,0,EffectPreparation::particle_beam,cc));
        case 11:draw_ring_explosion(m,o);return cc;
        case 12:{
            if (!inherited_position) throw std::runtime_error("Missing dxshot caller position");
            const auto center=uint32_t(m.read_word(o+30)&255);
            uint8_t angle=uint8_t(m.read_word(o+46));
            for (unsigned i=0;i<3;++i) {
                cc=submit(m,prepare_solid_draw(m,0x6aa0,{*inherited_position,{center,9},angle},false,cc));
                angle+=0x55;
            }
            return cc;
        }
        case 13:return submit(m,prepare_effect_draw(m,o,0,EffectPreparation::particle_sphere,cc));
        case 14:draw_firework(m,o);return cc;
        case 15:{
            const auto scale=(uint32_t(uint16_t(150-m.read_word(o+46)))<<16)>>4;
            draw_expanded_image(m,m.read_long(o+16),m.read_long(o+36),m.read_long(o+40),
                                scale,relative_position(m,o),true);
            return cc;
        }
        case 16:{
            auto claw=(m.read_long(o+16)>>13)&7;
            if (m.read_word(o+40)==95) claw+=8;
            const auto shape=m.read_long(0x8110d2+claw*4);
            return submit(m,prepare_solid_draw(m,shape,{relative_position(m,o),{9,9},
                                          uint32_t(m.read_word(o+28)&255)},false,cc),o);
        }
        case 17:
            if (m.read_word(o+46)!=21) select_claw_polygon(m,o);
            draw_depth_layers(m,o,o);
            return cc;
        default:throw std::runtime_error("Unreconstructed world draw callback "+std::to_string(type));
        }
    }
    // submit_gpu_draw returns when the native storage operation is complete.
    void wait_for_gpu() override {}
private:
    std::optional<std::array<uint32_t,3>> inherited_position;
};

void submit_web_outline(GameMemory& m,const std::array<uint32_t,3>& camera){
    const GameMemory::RoleScope role(m,DrawRole::web);
    auto* previous=m.photons;
    if(m.native_buffers)m.photons=m.native_buffers->select(m.read_long(0xf03ff8));
    if(m.photons && m.photons->enhanced_web){
        m.photons->web.capturing=true;
    }
    submit(m,prepare_web_draw(m,web,camera,{}));
    if(m.photons)m.photons->web.capturing=false;
    m.photons=previous;
}
void finish_duel_frame(GameMemory& m) {
    m.write_long(selector,4);
    for (unsigned i=0;i<5;++i) m.write_long(0xf03f00+4*i,0);
    m.write_long(0xf03f14,m.read_long(web+12));
    submit_gpu_draw(m,0x81afae);
    m.write_long(0xf03efc,NativeBuffers::duel_center_x(m,false));
    m.write_long(0xf03ef8,uint16_t(120+m.read_word(0xea96)));
    m.write_long(selector,2);
    if (m.read_word(web+34)) {
        const std::array camera={m.read_long(viewpoint),m.read_long(viewpoint+4),m.read_long(viewpoint+8)};
        submit_web_outline(m,camera);
        const auto angle=m.read_word(web+32);
        m.write_word(web+32,angle+128);
        m.write_long(0xf03efc,NativeBuffers::duel_center_x(m,true));
        submit_web_outline(m,camera);
        m.write_word(web+32,angle);
    }
    draw_world_objects(m,m.read_long(address::active_objects));
    draw_priority_objects(m,true);
    draw_active_message(m);
    for (const bool left:{false,true}) {
        const auto dirty=left?0xe9a6:0xe9a8;
        if (!m.read_word(dirty)) continue;
        const auto offset=26*((4-m.read_word(left?0xe9aa:0xe9ac))&7);
        const auto x=left?298-offset:42+offset;
        for (int row=0;row<32;++row)
            for (int col=0;col<26;++col) m.write_word(0x50000+2*(row*384+x+col),0);
        m.write_word(dirty,0);
    }
}
void draw_vector_web(GameMemory& m,std::array<uint32_t,3> camera) {
    profile::Scope work(profile::Work::web);
    if (m.read_word(0xe852)&&m.read_word(0xcb34)==1) {
        m.write_word(0xe856,m.read_word(0xe856)+1);
        // The last pulser call writes its first colour component into the
        // low word of D5. DrawWeb subsequently uses that register as camera Z.
        const auto colour=paint_web(m,true);
        camera[2]=(camera[2]&0xffff0000u)|(colour&0xf0);
    }
    m.write_long(selector,2);
    if (m.read_word(web+34))
        submit_web_outline(m,camera);
}
}

void update_scene_objects(GameMemory& m) {
    WorldObjects callbacks({});
    update_object_list(m,callbacks,{});
}
void draw_scene_objects(GameMemory& m) {
    WorldObjects callbacks({});
    auto object=m.read_long(address::active_objects);
    while(object!=0xffffffffu) {
        const auto next=m.read_long(object+60);
        if(m.read_word(object+50)) {
            const auto previous=m.read_long(object+56);
            if(!(previous&0x80000000u))m.write_long(previous+60,next);
            m.write_word(object+50,0xffff);reclaim_simple_object(m,object,{});
        } else callbacks.draw(m,object,m.read_word(object+34),{});
        object=next;
    }
    draw_score_overlay(m);
    if(m.read_word(0xe414))draw_priority_objects(m,false);
    draw_active_message(m);
}
void draw_world_objects(GameMemory& m,GameAddress first,std::optional<std::array<uint32_t,3>> position) {
    profile::Scope work(profile::Work::objects);
    WorldObjects callbacks(position);
    draw_object_list(m,first,callbacks,{});
}

static void draw_world_layers(GameMemory& m) {
    const bool duel=m.read_word(0xe99e)!=0;
    if (!duel) m.write_word(0xe9a2,0);
    m.write_long(selector,0);
    submit_gpu_draw(m,llama);
    m.write_long(0xf03fd0,m.read_byte(0x80b0));
    if (duel||m.read_word(0xe360)) {
        m.write_long(selector,3);
        m.write_long(inputs+4,m.read_long(viewpoint));
        m.write_long(inputs+8,m.read_long(viewpoint+4));
        m.write_long(inputs+12,m.read_long(viewpoint+8)+m.read_long(0xdb66));
        m.write_long(inputs+16,0x31000);
        m.write_long(inputs+20,m.read_long(0xdff4));
        m.write_long(inputs+24,m.read_long(0xdff8));
        submit_gpu_draw(m,llama);
    }
    if (duel) {finish_duel_frame(m);return;}
    m.write_long(0xf03ef8,(120+m.read_word(0xea96))&255);
    // The 68000 keeps D3-D5 across the solid pass, even when VBlank moves the camera.
    const std::array camera={m.read_long(viewpoint),m.read_long(viewpoint+4),m.read_long(viewpoint+8)};
    bool draw_outline=true;
    if (m.read_word(0xe8ce)&&m.read_word(0xcb34)!=1) {
        draw_outline=false;
        if (m.read_word(web+34)) {
            m.write_long(inputs,m.read_long(web+46));
            m.write_long(inputs+4,m.read_long(web+4)-camera[0]);
            m.write_long(inputs+8,m.read_long(web+8)-camera[1]);
            const auto depth=m.read_long(web+12)-camera[2];
            if (!(depth&0x80000000u)) {
                m.write_long(inputs+12,depth);
                m.write_long(inputs+16,m.read_word(0xe8ce)&255);
                m.write_long(inputs+24,m.read_word(web+28)&255);
                m.write_long(inputs+28,m.read_word(0xe37e)&255);
                m.write_long(inputs+32,0x812f2e);
                m.write_long(selector,0);
                submit_gpu_draw(m,0x81f6a2);
                draw_outline=true;
            }
        }
    }
    if (draw_outline) draw_vector_web(m,camera);
    draw_world_objects(m,m.read_long(address::active_objects));
    draw_score_overlay(m);
    BoltFractions fractions{};
    if (m.read_word(0xe414)) draw_priority_objects(m,false,m.read_word(0xe86e)?&fractions:nullptr);
    draw_active_message(m);
    draw_demo_prompt(m);
    if (m.read_word(0xe414)&&m.read_word(0xe86e))
        draw_superzapper_bolts(m,fractions);
}

void draw_world(GameMemory& m){
    profile::Scope work(profile::Work::world);
    m.batch_glows=m.native_buffers && m.native_buffers->triangle_renderer;
    draw_world_layers(m);
    if(m.batch_glows)m.native_buffers->finish_queued(m);
    m.batch_glows=false;
}

void draw_web_selection(GameMemory& m,bool show_beastly_prompt) {
    if (m.read_word(0xcb34)==1) {
        const auto phase=(m.read_word(0xe856)+1)&7;
        m.write_word(0xe856,phase);
        if (!phase) paint_web(m,true);
    }
    draw_world(m);
    if (const auto bonus=m.read_long(0xe9ba)) {
        m.write_long(0xf03ff8,0x50000);
        copy_framebuffer_rectangle(m,0x50000,0x50000,{0,84,384,32,0,0},FramebufferCopy::screen);
        m.write_long(0xe9ba,0);
        if (!m.read_word(0xe99e)) centered_text(m,bonus,0x7848,20);
    }
    if (show_beastly_prompt && (m.read_byte(0x80b0)&4) && !m.read_word(0xe99e)) {
        const auto y=180+(m.read_word(0x18d36)?m.read_word(0xea96):0);
        centered_text(m,0x81443e,0x7b58,uint16_t(y));
    }
}

void draw_high_score_background(GameMemory& m,float frame_fraction) {
    m.write_long(selector,0);
    m.write_long(0xf03ff0,0x4420);
    m.write_long(0xf03fec,0);
    submit_gpu_draw(m,llama);
    if(!m.sampling_picture){
        m.write_word(web+28,m.read_word(web+28)+3);
        m.write_word(web+30,m.read_word(web+30)+1);
    }
    draw_world(m);

    const uint16_t frames=m.read_word(0xe37e);
    uint16_t displacement=frames,intensity=0x70;
    m.write_long(inputs,32);
    m.write_long(inputs+20,84);
    m.write_long(selector,1);
    // These eleven original commands have no intervening non-star draw.
    // Keep each layer's seed, colour and timing, then submit their photons together.
    const bool previous_batch=m.batch_glows;
    m.batch_glows=m.native_buffers && m.native_buffers->triangle_renderer;
    auto* field=m.native_buffers?m.native_buffers->select(m.read_long(0xf03ff8)):m.photons;
    for (int layer=10;layer>=0;--layer) {
        m.write_long(inputs+8,0);
        if(field && field->glowing_stars){
            const float position=(float(displacement)+frame_fraction*(11-layer))*0.25f;
            const auto whole=uint32_t(position);
            field->plane_fraction_y=position-whole;
            m.write_long(inputs+12,whole&511);
        }else m.write_long(inputs+12,(displacement>>2)&511);
        m.write_long(inputs+16,layer+1);
        const auto color=pulse_color(m,uint8_t(frames+4*layer));
        m.write_long(inputs+4,(uint32_t(color)<<8)|intensity);
        submit_gpu_draw(m,0x81f6a2);
        displacement+=frames;
        intensity+=8;
    }
    if(m.batch_glows)m.native_buffers->finish_queued(m);
    m.batch_glows=previous_batch;
}
}

