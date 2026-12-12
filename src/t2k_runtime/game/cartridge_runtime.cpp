#include "cartridge_runtime.h"
#include "state_archive.h"
#include "render_profile.h"
#include <algorithm>
#include <bit>
#include <complex>
#include <cstdlib>
#include "timed_world.h"
#include "display_list.h"
#include "player_placement.h"
#include "world_drawing.h"
#include "basic_object_updates.h"
#include "collision.h"
#include "game_effects.h"
#include "hud_drawing.h"
#include "bonus_gate.h"
#include "player_collision.h"

namespace tempest2000 {
namespace {
bool uses_feedback_history(GameAddress callback){
    return callback==0x803f04 || callback==0x806052 || callback==0x806086 || callback==0x8058b4 || callback==0x803b66 || callback==0x803cfa;   // (collection) + victory
}
}
CartridgeRuntime::CartridgeRuntime(std::span<const uint8_t> rom,VideoRegion region,
                                   CartridgeEeprom& save,CartridgeOutput& output)
    : memory_(rom),devices_(region),save_(save),output_(output),
      original_width_(cartridge_visible_width(region==VideoRegion::Pal)),height_(region==VideoRegion::Pal?280:240),
      width_(original_width_),master_hz_(region==VideoRegion::Pal?26593900:26590906),motion_(master_hz_,60),scene_motion_(motion_),screen_(width_*height_) {
    if(const auto rate=output_.host_mix_rate()){
        devices_.enable_host_audio(rate);
        memory_.effects.enabled=true;
    }
    native_timing_=output_.display_rate()!=0;
    if(native_timing_){devices_.enable_game_clock();memory_.motion=&motion_;}
    configure_graphics();
    memory_.set_gpu_wait(this);
    devices_.set_observer(this);
}
void CartridgeRuntime::clock_edge(const CartridgeClockStep& step) {
    // Interrupt execution occupies the 68000 while the GPU and blitter keep
    // running. Only a foreground CPU boundary has to wait for its return.
    if(native_timing_ && (step.event.controller_timer || step.event.game_update || step.event.vertical_blank)){
        if(memory_.read_word(0xe854) || memory_.read_word(0xe382))motion_.clear();
        motion_.advance(memory_,step.event.cycle);
        if(!memory_.read_word(0xe854) && !memory_.read_word(0xe382))player_.place_jump(memory_,step.event.cycle,motion_);
    }
    if(step.event.controller_timer){
        output_.sample_input(memory_,devices_.controllers);
        cpu_ready_=std::max(cpu_ready_,step.event.cycle)+2788;
    }
    if(step.event.vertical_blank){
        const bool combat=memory_.read_long(0xe326)==0x80c960;
        cpu_ready_=std::max(cpu_ready_,now())+(combat?31121:13356);
    }
    if(step.sample)output_.audio(*step.sample);

}
void CartridgeRuntime::scan(GameMemory& m,const JaguarPalette& palette,uint16_t bg,std::vector<uint16_t>& raw,FrameImage& out){
    m.native_buffers->score_sprite_feed=m.read_long(0xe400)==0x806d2c && m.native_buffers->triangle_renderer &&
                                       m.native_buffers->triangle_renderer->layered_crt();
    scan_sources_.assign(raw.size(),0);
    scan_mixed_.clear();m.scan_mixed=&scan_mixed_;
    m.scan_sources=&scan_sources_;
    m.scanout_read=true;
    scan_jaguar_frame(m,m.read_long(0xef9a),uint16_t(m.read_word(0x18d32)+2),palette,bg,width_,raw,int((width_-original_width_)/2));
    m.scanout_read=false;
    m.scan_sources=nullptr;m.scan_mixed=nullptr;
    if(std::any_of(scan_sources_.begin(),scan_sources_.end(),[](auto a){return a!=0;})){
        if(m.native_buffers->scan_gpu(raw,scan_sources_,width_,out,scan_mixed_))return;
        m.native_buffers->resolve_all(m);
        m.native_buffers->scan(raw,scan_sources_,width_,out,scan_mixed_);
    }else {out.rgb.clear();out.gpu.reset();}
}
void CartridgeRuntime::display_refresh(){
    width_=std::clamp(output_.viewport_width(original_width_),original_width_,unsigned(JaguarLine{}.size()));
    screen_.resize(width_*height_);
    if(buffers_)buffers_->finish_queued(memory_);
    const auto list=memory_.read_long(0xef9a);
    const auto first_line=uint16_t(memory_.read_word(0x18d32)+2);
    const auto rate=output_.display_rate();
    if(rate!=display_millihz_){
        display_millihz_=rate;next_picture_=now();display_remainder_=0;
    }
    if(buffers_){
        if(buffers_->scale()!=output_.framebuffer_scale())buffers_->resolve_all(memory_);
        buffers_->resize(output_.framebuffer_scale());
        buffers_->set_side_margin((width_-original_width_)/2);
        buffers_->solid_models=output_.enhanced_models();
        buffers_->stars=output_.enhanced_stars();buffers_->web=output_.enhanced_web();
        const auto callback=memory_.read_long(0xe400);
        if(uses_feedback_history(callback)){
            const auto list=memory_.ram_bytes(0xeb20,uint32_t(feedback_list_.size()));
            std::copy(list.begin(),list.end(),feedback_list_.begin());
        }
        scan(memory_,devices_.palette,devices_.background_colour,screen_,displayed_);
    }else scan_jaguar_frame(memory_,list,first_line,devices_.palette,devices_.background_colour,width_,screen_,int((width_-original_width_)/2));
    if(!rate){output_.video(screen_,devices_.controllers);return;}
    capture_history();
    output_.logic_refresh(now(),master_hz_);
    service_presentation(now());
}
namespace {
bool timed_target(const GameMemory& m,GameAddress object){
    if(m.read_word(object+50) || int16_t(m.read_word(object+34))<0)return false;
    switch(m.read_word(object+54)){
    case 2:{
        const auto mode=m.read_word(object+24),behavior=m.read_word(object+44);
        return mode==0 || (mode==2 && (behavior==0 || behavior>=5 || !m.read_word(object+48)));
    }
    case 8:return true;
    case 9:return m.read_word(object+44)==1 && m.read_word(object+36)>=4 && m.read_word(object+36)<=12 && !(m.read_word(object+18)&0x8000);
    case 5:case 7:return true;
    case 11:return m.read_word(0x8474)!=0xfffe;
    default:return false;
    }
}
}
void CartridgeRuntime::input_updated(){
    const auto shots=memory_.read_word(0xcac2);
    player_.sample(memory_,motion_);
    if(session_.scene==CartridgeScene::Bonus)sample_bonus_steering(memory_);
    bool changed=shots!=memory_.read_word(0xcac2);
    if(memory_.timed_player!=no_object && memory_.read_word(0x8474)!=0xfffe){
        for(auto o=memory_.read_long(address::active_objects);o!=no_object;o=memory_.read_long(o+60)){
            if(memory_.read_word(o+54)!=8 || memory_.read_word(o+50) || int16_t(memory_.read_word(o+34))<0)continue;
            const auto threshold=memory_.read_word(o+20)?10:30;
            if(int16_t(memory_.read_word(o+12))<=threshold)continue;
            const auto contact=check_player_collision(memory_,o,false,{});
            if(contact.flags.zero){
                apply_shot_player_hit(memory_,o,contact.player,contact.flags);
                changed=true;break;
            }
        }
    }
    if(changed)game_updated();
}
void CartridgeRuntime::schedule_contacts(){
    contact_time_=0;contact_object_=no_object;
    devices_.schedule_contact(0);
    if(session_.scene==CartridgeScene::Bonus && memory_.read_long(0xe326)==0x805978
       && !memory_.read_word(0xe854) && !memory_.read_word(0xe382)){
        // The original gate callback accepts depths whose integer part is <= 2.
        // Find that crossing on the same trajectory used for projection.
        for(auto gate=memory_.read_long(address::active_objects);gate!=no_object;gate=memory_.read_long(gate+60)){
            if(memory_.read_word(gate+54)!=27 || memory_.read_word(gate+50))continue;
            const auto z=motion_.trajectory(memory_,gate+12);
            uint64_t lo=1,hi=(master_hz_+59)/60;
            if(z.at(hi,master_hz_,60)>=(3<<16))continue;
            while(lo<hi){
                const auto mid=(lo+hi)/2;
                if(z.at(mid,master_hz_,60)>=(3<<16))lo=mid+1;else hi=mid;
            }
            const auto deadline=motion_.now()+lo;
            if(!contact_time_ || deadline<contact_time_){contact_time_=deadline;contact_object_=gate;}
        }
        if(contact_time_)devices_.schedule_contact(std::max(now()+1,contact_time_));
        return;
    }
    if(memory_.read_long(0xe326)!=0x80c960 || memory_.read_word(0xe854) || memory_.read_word(0xe382))return;
    const auto slots=uint32_t(memory_.read_word(0xe396))+1;
    constexpr int radius=6<<16;
    for(auto o=memory_.read_long(address::active_objects);o!=no_object;o=memory_.read_long(o+60)){
        if(!timed_target(memory_,o))continue;
        const auto target=motion_.trajectory(memory_,o+12);
        for(unsigned i=0;i<slots;++i){
            const auto shot=memory_.read_long(0xca6e + i*4);
            if(!shot || memory_.read_word(shot+16)!=memory_.read_word(o+16))continue;
            const auto bullet=motion_.trajectory(memory_,shot+12);
            const auto lo=contact_delay(bullet,target,radius,master_hz_,60,(master_hz_+59)/60);
            if(!lo)continue;
            const auto deadline=motion_.now()+lo;
            if(!contact_time_ || deadline<contact_time_){contact_time_=deadline;contact_object_=o;}
        }
    }
    if(contact_time_)devices_.schedule_contact(std::max(now()+1,contact_time_));
}
void CartridgeRuntime::after_events(uint64_t cycle){
    if(contact_time_ && cycle>=contact_time_ && !devices_.handling_interrupt()){
        motion_.advance(memory_,cycle);
        player_.place_jump(memory_,cycle,motion_);
        const auto target=contact_object_;
        if(session_.scene==CartridgeScene::Bonus && memory_.read_long(0xe326)==0x805978
           && !memory_.read_word(0xe854) && !memory_.read_word(0xe382) && memory_.read_word(target+54)==27
           && !memory_.read_word(target+50) && int16_t(memory_.read_word(target+12))<3){
            position_gate_camera(memory_);
            update_bonus_gate(memory_,target,{});
            game_updated();
        }else if(memory_.read_long(0xe326)==0x80c960 && !memory_.read_word(0xe854) && !memory_.read_word(0xe382)
           && timed_target(memory_,target) && !collide(memory_,target,CollisionEntry::probe_bullets,0,{}).flags.zero){
            if(memory_.read_word(target+54)==9){
                const auto hit=collide(memory_,target,CollisionEntry::bullets_only,0,{});
                if(!hit.flags.zero)award_enemy_bonus(memory_,target,hit.flags);
            }else update_basic_object(memory_,target,memory_.read_word(target+54),{});
            game_updated();
        }else schedule_contacts();
    }
    if(display_millihz_ && cycle>=next_picture_)service_presentation(cycle);
}
void CartridgeRuntime::game_updated(){
    schedule_contacts();
    last_refresh_=devices_.last_game_update();
    if(!output_.enhanced_graphics()){
        scene_.reset();bonus_picture_=false;menu_picture_=0;
        return;
    }
    const bool world=memory_.read_long(0xe374)==0x80f05e && session_.scene==CartridgeScene::Playing
                     && !memory_.read_word(0xe854) && !memory_.read_word(0xe382);
    bonus_picture_=session_.scene==CartridgeScene::Bonus && bonus_motion_picture(memory_)
                  && !memory_.read_word(0xe854) && !memory_.read_word(0xe382);
    if(bonus_picture_ && session_.bonus.tunnel){
        const auto ring=memory_.read_long(0xe3dc);
        if(!ring_period_ || ring!=last_ring_){
            ring_period_=ring_period_?std::max<uint64_t>(1,last_refresh_-ring_origin_):master_hz_/60;
            ring_origin_=last_refresh_;last_ring_=ring;
        }
    }else ring_period_=0;
    menu_picture_=0;
    if((output_.enhanced_stars() || output_.enhanced_web()) && !memory_.read_word(0xe854)){
        if(session_.scene==CartridgeScene::LevelChoice && session_.choice.phase==WebChoicePhase::Selecting)
            menu_picture_=0x802e26;
        else if(session_.scene==CartridgeScene::Credits || session_.scene==CartridgeScene::HighScores ||
                (session_.scene==CartridgeScene::Menu && session_.menu.phase==MenuPhase::Choosing)){
            switch(const auto callback=memory_.read_long(0xe400);callback){
            case 0x806eee:case 0x806f16:case 0x806f3c:case 0x806d2c:case 0x804534:menu_picture_=callback;break;
            }
        }
    }
    if(menu_picture_ && session_.scene==CartridgeScene::Credits){
        const auto phase=memory_.read_long(0xe3d8);
        if(!credits_period_ || phase!=credits_phase_){
            credits_period_=credits_period_?std::max<uint64_t>(1,last_refresh_-credits_origin_):master_hz_/60;
            credits_origin_=last_refresh_;credits_phase_=phase;
        }
    }else credits_period_=0;
    if(world || bonus_picture_ || menu_picture_){
        if(buffers_)buffers_->finish_queued(memory_);
        profile::Scope capture(profile::Work::snapshot);
        if(buffers_)scene_buffers_=buffers_;
        scene_=memory_;
        scene_->native_buffers=nullptr;scene_->photons=nullptr;
        scene_->set_gpu_wait(nullptr);scene_->claw_input=nullptr;scene_->second_claw_input=nullptr;scene_->motion=nullptr;scene_motion_=motion_;
        scene_palette_=devices_.palette;scene_background_=devices_.background_colour;
    }else scene_.reset();
}
void CartridgeRuntime::service_presentation(uint64_t cycle){
    if(next_picture_>cycle)return;
    profile::Scope presentation(profile::Work::presentation);
    const auto deadline=next_picture_;
    const uint64_t quantum=uint64_t(master_hz_)*1000;
    do {
        display_remainder_+=quantum;
        next_picture_+=display_remainder_/display_millihz_;
        display_remainder_%=display_millihz_;
    }while(next_picture_<=cycle);
    if(!output_.present_at(deadline,master_hz_))return;
    if(present_history(deadline))return;
    if(!scene_){
        if(!displayed_.empty())output_.display_frame(displayed_);
        else output_.display_picture(screen_);
        return;
    }
    {profile::Scope copy(profile::Work::snapshot);drawing_=*scene_;}
    auto& m=*drawing_;
    m.sampling_picture=true;
    if(scene_buffers_){
        {profile::Scope copy(profile::Work::snapshot);drawing_buffers_=scene_buffers_;}
        if(drawing_buffers_->scale()!=output_.framebuffer_scale())drawing_buffers_->resolve_all(m);
        drawing_buffers_->resize(output_.framebuffer_scale());
        drawing_buffers_->set_side_margin((width_-original_width_)/2);
        drawing_buffers_->solid_models=output_.enhanced_models();
        drawing_buffers_->stars=output_.enhanced_stars();drawing_buffers_->web=output_.enhanced_web();
        m.native_buffers=&*drawing_buffers_;
        m.photons=drawing_buffers_->select(m.read_long(0x7fb0));
    }
    const auto elapsed=deadline>last_refresh_?deadline-last_refresh_:0;
    const auto fraction=std::min<uint64_t>(65535,elapsed*60ull*65536/master_hz_);
    m.picture_tick_fraction=double(fraction)/65536;
    scene_motion_.sample(m,deadline);
    if(menu_picture_){
        m.write_long(0xf03ff8,m.read_long(0x7fb0));
        switch(menu_picture_){
        case 0x802e26:draw_web_selection(m,true);break;
        case 0x804534:draw_web_selection(m,false);draw_option_labels(m);break;
        case 0x806d2c:draw_high_score_background(m,float(fraction)/65536);break;
        default:{
            const auto elapsed=deadline>credits_origin_?deadline-credits_origin_:0;
            draw_credits_picture(m,menu_picture_,std::min(1.f,float(elapsed)/credits_period_));
            break;
        }
        }
        m.write_word(0xe368,1);m.write_word(0xe366,1);prepare_frame_display(m,{});
    }else if(bonus_picture_){
        const auto ring_phase=ring_period_ && deadline>ring_origin_
            ?std::min<uint64_t>(65535,(deadline-ring_origin_)*65536/ring_period_):0;
        for(GameAddress axis:{0x7ce0u,0x7cfcu,0x7d18u}){
            const auto trajectory=motion_.trajectory(memory_,axis);
            const auto ahead=deadline>motion_.now()?deadline-motion_.now():0;
            m.write_long(axis,uint32_t(trajectory.at(ahead,master_hz_,60)));
        }
        m.write_long(0xf03ff8,m.read_long(0x7fb0));
        // A preview draws into a private snapshot. Its affine pass may use the
        // GPU, but must never publish a new interval into the live feedback history.
        struct PreviewFeedback final:GpuWait{
            FeedbackShader* shader=nullptr;
            void completed(GameMemory&,GameAddress,uint32_t)override{}
            bool history_pass(GameMemory& m,GameAddress src,GameAddress dst,unsigned rows,const FeedbackMap& map)override{
                if(!shader || !m.native_buffers)return false;
                auto& buffers=*m.native_buffers;
                FrameImage source,prior,result;
                const auto margin=buffers.feedback_margin();
                buffers.export_picture(m,src,rows,source,margin!=0);
                buffers.export_picture(m,dst,rows,prior,margin!=0);
                auto shifted=map;shifted.x+=margin*(1-map.real);shifted.y-=margin*map.imag;
                if(!shader->begin(source,prior) || !shader->evaluate(shifted,buffers.scale(),result))return false;
                buffers.store_picture(dst,rows,result);return true;
            }
        } preview;
        if(m.read_long(0xe400)==0x806120 && m.read_word(0xe8c0)){
            preview.shader=output_.feedback_shader();
            if(preview.shader)m.set_gpu_wait(&preview);
        }
        draw_bonus_motion_picture(m,uint32_t(ring_phase));
        m.set_gpu_wait(nullptr);
        // Publish the private back buffer once, including the original HUD layers.
        m.write_word(0xe368,1);m.write_word(0xe366,1);prepare_frame_display(m,{});
    }else{
        advance_world_picture(m,uint32_t(fraction));
        const auto claw=m.timed_player;
        if(claw!=no_object && claw==memory_.timed_player && m.read_long(0xcb08)==claw){
            m.write_long(claw+12,memory_.read_long(claw+12));
            m.write_long(0xe33a,memory_.read_long(0xe33a));m.write_long(0xe346,memory_.read_long(0xe346));
            player_.place_jump(m,deadline,motion_);
            const auto speed=m.read_long(claw+20);
            m.write_long(claw+20,memory_.read_long(claw+16)-m.read_long(claw+16));
            move_claw_on_web(m,claw);
            m.write_long(claw+20,speed);
        }
        prepare_frame_display(m,{});
        m.write_long(0xf03ff8,m.read_long(0x7fac));
        draw_world(m);
    }
    modern_screen_.resize(screen_.size());
    if(m.native_buffers){
        scan(m,scene_palette_,scene_background_,modern_screen_,sampled_);
        if(sampled_.empty())output_.display_picture(modern_screen_);
        else output_.display_frame(sampled_);
        return;
    }
    scan_jaguar_frame(m,m.read_long(0xef9a),uint16_t(m.read_word(0x18d32)+2),
                      scene_palette_,scene_background_,width_,modern_screen_,int((width_-original_width_)/2));
    output_.display_picture(modern_screen_);
}
bool CartridgeRuntime::history_pass(GameMemory& m,GameAddress src,GameAddress dst,unsigned rows,const FeedbackMap& map){
    auto* shader=output_.feedback_shader();
    if(!buffers_ || !shader || m.read_word(0xe854) ||
       src!=m.read_long(0x7fac) || dst!=m.read_long(0x7fb0) ||
       !((src==0x100000 && dst==0x134800) || (src==0x134800 && dst==0x100000)))return false;
    auto& step=pending_history_;
    step.page=0;
    // (collection) wide_title: the title's history wide too (Remaster)
    const bool wide=buffers_->side_margin && (m.read_long(0xe400)!=0x803f04 || output_.wide_title());
    step.scale=buffers_->scale();
    buffers_->export_picture(m,src,rows,step.source,wide);
    buffers_->export_picture(m,dst,rows,step.prior,wide);
    step.callback=m.read_long(0xe400);
    step.map=map;
    if(wide){
        // Shift the inverse transform into the widened framebuffer.
        step.map.x+=buffers_->feedback_margin()*(1-map.real);
        step.map.y-=buffers_->feedback_margin()*map.imag;
    }
    step.map.cartridge_cells=step.callback==0x806052 || step.callback==0x806086;
    if(!shader->begin(step.source,step.prior) || !shader->evaluate(step.map,step.scale,feedback_picture_))return false;
    buffers_->store_picture(dst,rows,feedback_picture_);
    step.page=dst;
    step.logo_to={};
    return true;
}

void CartridgeRuntime::capture_history(){
    const auto callback=memory_.read_long(0xe400);
    if(!buffers_ || !output_.feedback_shader() || !uses_feedback_history(callback) || memory_.read_word(0xe854)){
        feedback_callback_=0;published_history_.clear();pending_history_.page=0;last_logo_={};
        return;
    }
    const auto page=memory_.read_long(0x7fac);
    if(callback!=feedback_callback_){
        published_history_.clear();feedback_page_=0;last_publication_=now();last_logo_={};
        feedback_callback_=callback;
    }
    if(page==feedback_page_)return;
    feedback_page_=page;
    auto& step=pending_history_;
    if(step.page==page && step.callback==callback && (step.map.cartridge_cells || step.logo_to.x || callback==0x803cfa) && now()>last_publication_){
        // Play completed intervals in order. A shorter interval can queue
        // behind a longer one without cutting off its last part.
        while(!published_history_.empty() && published_history_.front().end<=now())published_history_.pop_front();
        step.start=published_history_.empty()?now():published_history_.back().end;
        step.end=step.start+(now()-last_publication_);
        step.logo_from=last_logo_.x?last_logo_:step.logo_to;
        last_logo_=step.logo_to;
        published_history_.push_back(std::move(step));
        step={};
    }
    last_publication_=now();
}

void CartridgeRuntime::paint_logo(FrameImage& image,LogoPose pose){
    if(!pose.x)return;
    const int w=pose.game_over?145:288,h=pose.game_over?68:108;
    const auto source=pose.game_over?0x83f400+2*(21*320+148):0x820000+2*(320+1);
    auto& art=pose.game_over?game_over_texture_:logo_texture_;
    if(art.empty()){
        art.resize(w*h);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const auto cry=memory_.read_word(source+2*(y*320+x));
            const auto c=decode_jaguar_colour(cry);
            art[y*w+x]=cry?(0xff000000u|(c.red<<16)|(c.green<<8)|c.blue):0;
        }
    }
    // (collection) a wide history picture ((384 + 2 x margin) cells, wide_title) has the screen's 384 at the margin
    const auto bs=buffers_?buffers_->scale():0u;
    const auto scale=bs && image.width%bs==0 && image.width/bs>=384?bs:image.width/384;
    const double dx=pose.x*scale,dy=pose.y*scale;
    const auto left=(pose.cx+(image.width/scale-384)/2.)*scale-w*dx/2,top=pose.cy*scale-h*dy/2;
    if(image.gpu){
        if(auto* shader=output_.feedback_shader();shader && shader->paint_logo(image,art,w,h,left,top,dx,dy))return;
        image.gpu->download(image.rgb);image.gpu.reset();
    }
    for(int y=std::max(0,int(std::floor(top)));y<std::min(int(image.height),int(std::ceil(top+h*dy)));++y){
        const auto v=(y+.5-top)/dy-.5;
        for(int x=std::max(0,int(std::floor(left)));x<std::min(int(image.width),int(std::ceil(left+w*dx)));++x){
            const auto u=(x+.5-left)/dx-.5;
            const int ix=int(std::floor(u)),iy=int(std::floor(v));
            auto& dst=image.rgb[size_t(y)*image.width+x];
            double r=0,g=0,b=0,alpha=0;
            for(int j=0;j<2;++j)for(int i=0;i<2;++i){
                if(ix+i<0 || ix+i>=w || iy+j<0 || iy+j>=h)continue;
                const auto c=art[(iy+j)*w+ix+i];
                if(!c)continue;
                const auto weight=(i?u-ix:1-(u-ix))*(j?v-iy:1-(v-iy));
                alpha+=weight;r+=weight*((c>>16)&255);g+=weight*((c>>8)&255);b+=weight*(c&255);
            }
            dst=(unsigned(std::lround(r+(1-alpha)*(dst>>16)))<<16)|
                (unsigned(std::lround(g+(1-alpha)*((dst>>8)&255)))<<8)|unsigned(std::lround(b+(1-alpha)*(dst&255)));
        }
    }
}

bool CartridgeRuntime::present_history(uint64_t deadline){
    while(!published_history_.empty() && published_history_.front().end<=deadline)published_history_.pop_front();
    if(published_history_.empty() || memory_.read_long(0xe400)!=feedback_callback_ || memory_.read_word(0xe854))return false;
    const auto& step=published_history_.front();
    const auto scale=step.scale;
    if(scale!=buffers_->scale())return false;
    if(deadline<step.start || scale!=output_.framebuffer_scale())return false;
    const double t=double(deadline-step.start)/double(step.end-step.start);
    auto map=step.map;
    map.phase=t;
    if(!map.cartridge_cells){
        using C=std::complex<double>;
        const C a{map.real,map.imag},b{map.x,map.y};
        const auto rotation=std::pow(a,t),shift=b*(std::abs(a-1.)<1e-10?C{t,0}:(rotation-1.)/(a-1.));
        map.real=rotation.real();map.imag=rotation.imag();map.x=shift.real();map.y=shift.imag();
    }
    auto* shader=output_.feedback_shader();
    if(!shader || !shader->begin_interval(step.source,step.prior,step.start) || !shader->evaluate(map,scale,preview_picture_))return false;
    if(step.logo_to.x){
        const auto& a=step.logo_from;const auto& b=step.logo_to;
        paint_logo(preview_picture_,{std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),
                                    std::lerp(a.cx,b.cx,t),std::lerp(a.cy,b.cy,t),b.game_over});
    }
    drawing_=memory_;drawing_buffers_=buffers_;
    // (collection) the live pages may have text open (a bonus round ring collected just as the melt starts: the
    // melt's copy finished the game's text layer, which then crashed writing to it)
    drawing_buffers_->forget_open_text();
    auto& m=*drawing_;
    m.set_gpu_wait(nullptr);m.native_buffers=&*drawing_buffers_;
    drawing_buffers_->store_picture(feedback_page_,step.source.height/scale,preview_picture_);
    m.restore_ram(0xeb20,feedback_list_);
    modern_screen_.resize(screen_.size());
    scan(m,devices_.palette,devices_.background_colour,modern_screen_,sampled_);
    if(sampled_.empty())output_.display_picture(modern_screen_);else output_.display_frame(sampled_);
    return true;
}

void CartridgeRuntime::finish_menu_warp(GameMemory& m){
    auto* shader=output_.menu_shader();
    const auto dst=m.read_long(0xf03ff8);
    if(!buffers_ || !shader || m.read_long(0xf03f60)!=0x860380 || (dst!=0x100000 && dst!=0x134800))return;
    const bool pal=m.read_long(0xf03fd0)&32;
    const unsigned rows=pal?280:240;
    const auto scale=buffers_->scale();
    const auto height=rows*scale;
    if(menu_texture_.rgb.empty()){
        menu_texture_={320,240,std::vector<uint32_t>(320*240)};
        for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x){
            const auto c=decode_jaguar_colour(m.read_word(0x860380+2*(320*y+x)));
            menu_texture_.rgb[y*320+x]=(c.red<<16)|(c.green<<8)|c.blue;
        }
    }
    menu_lines_.width=3;menu_lines_.height=height;menu_lines_.rgb.resize(3*height);
    const auto wave=[&](double phase){
        const auto i=int(std::floor(phase));
        return std::lerp(double(m.read_byte(0x30000+(i&255))),double(m.read_byte(0x30000+((i+1)&255))),phase-i);
    };
    for(unsigned y=0;y<height;++y){
        const double line=rows-1-((y+.5)/scale-.5);
        const auto edge=[&](unsigned phase_word,unsigned amplitude_word,unsigned step_word){
            const auto phase=(m.read_long(phase_word)+line*m.read_long(step_word))/65536.;
            return wave(phase)*(m.read_long(amplitude_word)&65535)/65536.;
        };
        const double start=1+edge(0xf03f64,0xf03f68,0xf03f74);
        auto* params=menu_lines_.rgb.data()+size_t(y)*3;
        params[0]=std::bit_cast<uint32_t>(float(start));
        params[1]=std::bit_cast<uint32_t>(float((320-edge(0xf03f6c,0xf03f70,0xf03f78)-start)/384));
        params[2]=std::bit_cast<uint32_t>(float((pal?229.:239.)-line*(pal?.75:1.)));
    }
    const bool rendered=buffers_->side_margin
        ? shader->viewport_menu_warp(menu_texture_,menu_lines_,scale,buffers_->feedback_margin(),preview_picture_)
        : shader->menu_warp(menu_texture_,menu_lines_,scale,preview_picture_);
    if(rendered)buffers_->store_picture(dst,rows,preview_picture_);
}
void CartridgeRuntime::wait_until(uint64_t cycle) {
    if(cycle>now())devices_.advance_to(memory_,cycle,[](const CartridgeClockStep&){});
}
void CartridgeRuntime::resume_cpu(){while(now()<cpu_ready_)wait_until(cpu_ready_);}
void CartridgeRuntime::submitting(GameMemory&,GameAddress program,uint32_t selector) {
    // Short foreground paths from the previous GPU wait to GPURun. Times are
    // from the original CPU with intervening interrupts excluded.
    uint32_t clocks=0;
    switch(program){
    case 0x81a526:clocks=selector==0?468:selector==3?784:2247;break;
    case 0x81f6a2:clocks=1244;break;
    case 0x81ca4a:clocks=1236;break;
    case 0x81eb52:clocks=1332;break;
    case 0x81d0da:clocks=selector==5?1005:selector==7?1085:864;break;
    case 0x81de12:clocks=3292;break;
    }
    resume_cpu();
    wait_until(now()+clocks);
    resume_cpu();
}
void CartridgeRuntime::starting(GameMemory&,GameAddress program,uint32_t) {program_=program;}
void CartridgeRuntime::blit(const BlitWork& work) {
    if(work.transfer==BlitTransfer::CopyPhrases){
        // The loader can program the next transfer while the preceding bitmap
        // is busy. GPU execution waits for both the preceding draw and upload.
        wait_until(now()+948); // 68000 register writes before the B_CMD store
        blitter_ready_=std::max(blitter_ready_,now()+work.master_cycles());
        wait_until(blitter_ready_);
    }else{
        wait_until(std::max(next_command_,blitter_ready_));
        blitter_ready_=now()+work.master_cycles();
        // Distances between consecutive hardware B_CMD stores in the retail
        // combat trace. The GPU computes the next edge while a span is busy,
        // then polls and writes its registers. Costs are Jaguar master clocks.
        if(program_==0x81f6a2 || program_==0x81eb52){
            const bool phrase=work.transfer==BlitTransfer::FillPhrases;
            next_command_=phrase?std::max(now()+151,blitter_ready_+109):std::max(now()+101,blitter_ready_+59);
        }
        else if(program_==0x81a526 && work.height==1)
            next_command_=std::max(now()+94,blitter_ready_+46);
        else if(program_==0x81de12)
            next_command_=blitter_ready_+77;
        else next_command_=blitter_ready_;
    }
}
void CartridgeRuntime::completed(GameMemory& m,GameAddress program,uint32_t selector) {
    if(program==0x81bbfa && selector==1)finish_menu_warp(m);
    if(program==0x81ca4a && selector==4 && pending_history_.page && ((pending_history_.callback==0x803f04 && m.read_long(0xf03f60)==0x820000) ||
       (pending_history_.callback==0x803b66 && m.read_long(0xf03f60)==0x83f400 && m.read_long(0xf03f64)==0x150094)) && m.read_long(0xf03ff8)==pending_history_.page){
        const auto depth=m.read_long(0xf03f88)>>14;
        // (collection) or the wide history ((384 + 2 x margin) cells, wide_title)
        if(depth && (feedback_picture_.width==384*buffers_->scale() ||
                     feedback_picture_.width==(384+2*buffers_->feedback_margin())*buffers_->scale())){
            const auto project=[&](unsigned offset){return int32_t(m.read_long(0xf03f60+offset))*512./(65536.*depth);};
            pending_history_.logo_to={project(12),project(16),192+project(32),((m.read_long(0xf03fd0)&32)?140:120)+project(36),pending_history_.callback==0x803b66};
            paint_logo(feedback_picture_,pending_history_.logo_to);
            buffers_->store_picture(pending_history_.page,feedback_picture_.height/buffers_->scale(),feedback_picture_);   // (collection) (width/384 = scale only when not wide)
        }
    }
    if((program==0x81a526 || program==0x81afae) && selector==3){
        const auto stars=m.read_long(m.read_long(0xf03f70));
        const auto samples=uint64_t(stars)*(1+m.read_long(0xf03f74));
        wait_until(now()+samples*125);
    }
    if(program==0x81d0da && (selector==6 || selector==7))
        wait_until(now()+64*(1+m.read_long(0xf03f60)));
    if((program==0x81a526 || program==0x81afae) && selector==0)
        wait_until(blitter_ready_);
    // The framebuffer feedback caller explicitly polls B_CMD. Other drawing
    // programs can signal GPU completion with the last blit still in flight.
    if(program==0x81bbfa)wait_until(blitter_ready_);
    resume_cpu();
}
void CartridgeRuntime::configure_graphics(){
    if(buffers_ && !output_.enhanced_graphics()){
        buffers_->finish_queued(memory_);
        for(auto page:{0x100000u,0x134800u,0x50000u})buffers_->readable(memory_,page,384*280*2);
        memory_.photons=nullptr;memory_.native_buffers=nullptr;
        scene_.reset();drawing_.reset();drawing_buffers_.reset();scene_buffers_.reset();
        published_history_.clear();pending_history_={};displayed_={};sampled_={};
        buffers_.reset();
    }
    if(buffers_)return;
    if(const auto scale=output_.framebuffer_scale();native_timing_ && output_.enhanced_graphics() && scale){
        buffers_.emplace(scale);
        buffers_->gpu_pages=output_.gpu_frames();
        buffers_->triangle_renderer=output_.triangle_renderer();
        buffers_->set_side_margin((width_-original_width_)/2);
        buffers_->solid_models=output_.enhanced_models();
        buffers_->stars=output_.enhanced_stars();buffers_->web=output_.enhanced_web();
        memory_.native_buffers=&*buffers_;
    }
}

namespace {
constexpr uint32_t state_magic=0x4e4b3254; // "T2KN"
constexpr uint32_t state_version=1;
static_assert(std::is_trivially_copyable_v<CartridgeSession>);
static_assert(std::is_trivially_copyable_v<NativePlayer>);
}
template<class A> void CartridgeRuntime::state(A& a){
    a.same(state_magic,"program (not a native Tempest 2000 state)");
    a.same(state_version,"version of the native game");
    a.same(master_hz_,"video region");a.same(native_timing_,"timing mode");
    memory_.state(a);devices_.state(a);
    a.pod(session_);a.pod(booted_);motion_.state(a);a.pod(player_);
    a.pod(next_picture_);a.pod(display_remainder_);a.pod(last_refresh_);
    a.pod(cpu_ready_);a.pod(blitter_ready_);a.pod(next_command_);a.pod(program_);
    a.pod(contact_time_);a.pod(contact_object_);
    a.pod(menu_picture_);a.pod(credits_phase_);a.pod(credits_origin_);a.pod(credits_period_);
    a.pod(bonus_picture_);a.pod(last_ring_);a.pod(ring_origin_);a.pod(ring_period_);
    a.pod(feedback_list_);
}
// Enhanced graphics keep the framebuffers' detail in native buffers: the RAM copies brought up to date (as
// switching to Original does).
void CartridgeRuntime::ram_up_to_date(){
    if(!buffers_)return;
    buffers_->finish_queued(memory_);
    for(auto page:{0x100000u,0x134800u,0x50000u})buffers_->readable(memory_,page,384*280*2);
}
void CartridgeRuntime::save_state(std::vector<uint8_t>& out){
    // a load (which rebuilds the buffers from RAM) starts from this picture
    ram_up_to_date();
    StateWriter w;w.out.swap(out);
    state(w);
    out.swap(w.out);
}
void CartridgeRuntime::load_state(std::span<const uint8_t> data){
    std::vector<uint8_t> backup;save_state(backup);
    try{
        StateReader r(data.data(),data.size());
        state(r);
        if(r.at!=r.end)throw std::runtime_error("the state file has extra data");
    }catch(...){
        StateReader undo(backup.data(),backup.size());state(undo);
        throw;
    }
    reset_graphics();
    restore_hud_pyramids();
    next_picture_=now();display_remainder_=0;   // show the loaded game at once
}
// (collection) The HUD's earned warp pyramids are drawn once, when earned, as smooth triangles on the overlay's
// GPU page. A state keeps only RAM, so after a load they showed as the original pixels beside a newly earned
// smooth one (owner, 2026-12-08). Redrawn here as the game draws them (draw_score_overlay) on a scratch copy of
// the memory (no game state or timing changes); their RAM pixels cleared so no stair edges show under them.
void CartridgeRuntime::restore_hud_pyramids(){
    if(!buffers_ || !buffers_->gpu_pages || !buffers_->triangle_renderer || !buffers_->solid_models)return;
    const auto remaining=int16_t(memory_.read_word(0xe8c4));   // 2 at a level's start, -1 once the third is taken
    if(remaining>1 || remaining<-1)return;   // none earned this level
    constexpr GameAddress overlay=0x50000;
    constexpr unsigned top=5,rows=26,cols=35,pitch=384*2;
    const auto drawn=[&](unsigned cx){   // the pyramid's middle columns hold pixels
        for(unsigned y=top;y<top+rows;++y)
            for(auto b:memory_.ram_bytes(overlay+y*pitch+(cx-3)*2,7*2))if(b)return true;
        return false;
    };
    // draw_score_overlay puts the one just earned at 352-(2-remaining)*32: the first at 320, then 288, then 256.
    // (2026-12-09: this looked at 320 and 352 - the 320 one's edge reached the 352 test, so a load showed a phantom
    // third pyramid and left the real 288 one as raw pixels; the owner's "3, then 4".)
    std::vector<unsigned> centres;
    for(int r=1;r>=remaining;--r)if(const unsigned cx=unsigned(352-(2-r)*32);drawn(cx))centres.push_back(cx);
    if(centres.empty())return;
    const std::vector<uint8_t> blank(cols*2);
    for(auto cx:centres){
        for(unsigned y=top;y<top+rows;++y)memory_.restore_ram(overlay+y*pitch+(cx-17)*2,blank);
        memory_.anchor_hud(cx-17,top,cols,rows,1);
    }
    GameMemory scratch=memory_;
    scratch.set_gpu_wait(nullptr);scratch.photons=nullptr;scratch.native_buffers=&*buffers_;
    for(auto cx:centres){
        scratch.write_long(0xf03ff8,overlay);
        scratch.write_long(0xe844,0x40000);scratch.write_long(0xe848,0x560100);
        draw_pyramid(scratch,31,20,uint16_t(cx),20);
    }
    buffers_->finish_queued(scratch);
}
void CartridgeRuntime::reset_graphics(){
    memory_.photons=nullptr;memory_.native_buffers=nullptr;
    scene_.reset();drawing_.reset();drawing_buffers_.reset();scene_buffers_.reset();
    published_history_.clear();pending_history_={};displayed_={};sampled_={};
    feedback_page_=0;feedback_callback_=0;last_logo_={};last_publication_=now();
    buffers_.reset();
    configure_graphics();
}
void CartridgeRuntime::step_foreground() {
    profile::Scope foreground(profile::Work::session);
    profile::InSession sampled;   // (collection) T2KN_SAMPLE
    if(native_timing_ && bool(buffers_)!=output_.enhanced_graphics())configure_graphics();
    if(!booted_){boot_cartridge_session(memory_,devices_,save_,session_);booted_=true;return;}
    if(memory_.read_word(0xe366) || session_.scene==CartridgeScene::EraseRelease ||
       session_.scene==CartridgeScene::LetterRelease || session_.scene==CartridgeScene::Reset){
        profile::Scope devices(profile::Work::device_step);
        do {devices_.step(memory_);} while(memory_.read_word(0xe366));
    }
    resume_cpu();
    advance_cartridge_session(memory_,devices_,devices_,save_,session_);
}
}

