#include "native_player.h"
#include "player_controls.h"
#include "sound_effects.h"
#include "player_placement.h"
#include <algorithm>
#include <cmath>

namespace tempest2000 {
NativePlayer::JumpPose NativePlayer::jump_pose(int32_t depth,int32_t velocity,double time){
    constexpr int gravity=0xc11,ground=30<<16;
    const auto z=depth+time*(velocity+0.5*gravity*(time-1));
    const auto v=int32_t(std::lround(velocity+gravity*time));
    const bool landed=v>=0 && z>=ground;
    return {landed?ground:int32_t(std::lround(z)),landed?0:v,landed};
}
bool NativePlayer::place_jump(GameMemory& m,uint64_t time,const ElapsedMotion& motion) const{
    if(!jump_velocity || player==no_object || time<jump_start || player!=m.timed_player)return false;
    const auto pose=jump_pose(jump_depth,jump_velocity,double(time-jump_start)*motion.units()/motion.clock());
    auto camera=m.read_long(0xe34a)+uint32_t(pose.depth-(30<<16));
    if(pose.landed)camera&=0xfffc0000u;
    m.write_long(player+12,uint32_t(pose.depth));m.write_long(0xe85a,uint32_t(pose.velocity));
    m.write_long(0xe33a,camera);m.write_long(0xe346,camera);
    return pose.landed;
}
void NativePlayer::sample(GameMemory& m,ElapsedMotion& motion){
    const auto claw=m.read_long(0xcb08);
    const bool active=m.read_long(0xe326)==0x80c960 && !m.read_word(0xe9b6) &&
        !m.read_word(0xe854) && !m.read_word(0xe382) && claw && claw+64<GameMemory::ram_size &&
        m.read_word(claw+54)==16 && !m.read_word(claw+50) && !(m.read_byte(0x80b0)&8);
    const auto now=motion.now();
    if(!active){
        player=m.timed_player=no_object;timestamp=now;distance_remainder=0;digital_velocity=0;fire_ready=0;jump_velocity=0;return;
    }
    if(player!=claw){timestamp=now;player=claw;}
    m.timed_player=claw;
    const auto elapsed=now-timestamp;
    timestamp=now;
    const double units=double(elapsed)*motion.units()/motion.clock();
    const auto held=m.read_long(0x8488);
    if(m.read_word(0xe852)){
        // Sample the parabola through the cartridge's successive Euler positions.
        if(!jump_velocity && m.read_long(0xe85a)){
            jump_start=now;jump_depth=int32_t(m.read_long(claw+12));jump_velocity=int32_t(m.read_long(0xe85a));
        }
        if(jump_velocity && place_jump(m,now,motion))jump_velocity=0;
        if(!jump_velocity && m.read_word(0x8474)!=0xfffe && m.read_word(0xe41c) && (held&m.read_long(0x7fbe))){
            jump_velocity=-0x20000;jump_depth=int32_t(m.read_long(claw+12));jump_start=now;
            m.write_long(0xe85a,uint32_t(jump_velocity));m.write_word(0xea0c,6);play_selected_effect(m,{},claw);
        }
    }else jump_velocity=0;
    if(elapsed){
        const auto stick=m.claw_input?m.claw_input->velocity_over(m,claw,units):std::optional<int32_t>{};
        double velocity;
        if(stick){velocity=*stick;digital_velocity=0;}
        else{
            const auto directions=(held>>16)&0xc0;
            const int direction=!directions?0:((bool(directions&0x80)!=(m.read_word(0xea6c)!=0))?1:-1);
            if(direction==0 || digital_velocity*direction<0)digital_velocity=0;
            const auto before=digital_velocity;
            digital_velocity=std::clamp(before+direction*int32_t(m.read_long(claw+24))*units,-24576.,24576.);
            velocity=(before+digital_velocity)*0.5;
        }
        const auto speed=int32_t(std::lround(velocity));
        const int64_t distance=distance_remainder+int64_t(elapsed)*motion.units()*speed;
        const auto step=int32_t(distance/motion.clock());distance_remainder=distance%motion.clock();
        if(step){
            m.write_long(claw+20,uint32_t(step));
            move_claw_on_web(m,claw);
        }
        m.write_long(claw+20,uint32_t(speed));
    }
    if((held&m.read_long(0x7fc2)) && now>=fire_ready && int16_t(m.read_word(0xcac2))>=0){
        const auto slots=m.read_word(0xcac2);m.write_word(0xcac2,slots-1);
        const auto shot=m.read_long(address::free_objects);
        fire_player_shot(m,claw,0,{});
        if(shot!=no_object)motion.set(m,shot,shot+12,int32_t(m.read_long(0xe870)));
        const auto interval=uint64_t(m.read_byte(claw+49)+1)*motion.clock();
        fire_ready=now+(interval+motion.units()-1)/motion.units();
    }
}
}
