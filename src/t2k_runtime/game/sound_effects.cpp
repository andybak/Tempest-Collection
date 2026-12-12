#include "sound_effects.h"
#include "integer_operations.h"
#include <bit>
#include <algorithm>
#include <cmath>

namespace tempest2000 {
namespace {
constexpr GameAddress driver_state=0x5ea0, priorities=driver_state+0x28;
constexpr GameAddress voices=0xf1b800;
}
SoundEffectResult start_sound_effect(GameMemory& memory,GameAddress descriptor,uint16_t priority,
                                     uint32_t volume,uint32_t pitch,ConditionCodes incoming) {
    if(!priority) priority=memory.read_word(descriptor);
    if(!memory.read_byte(driver_state+0x26)) return {0,moved_long(0,incoming.extend)};
    const bool restricted=memory.read_byte(driver_state+0x27)!=0;
    const unsigned first=restricted?4:0,count=restricted?2:6;
    for(unsigned i=first;i<first+count;++i)
        if(memory.read_long(voices+i*32)==0xfffffffcu) memory.write_word(priorities+i*2,0xffff);
    auto minimum=priority;
    int chosen=-1;
    for(unsigned i=first;i<first+count;++i) {
        const auto current=memory.read_word(priorities+i*2);
        if(!signed_less(compare_word(minimum,current,incoming.extend))) {chosen=int(i);minimum=current;}
    }
    if(chosen<0) return {0,moved_long(0,incoming.extend)};
    const auto voice=voices+uint32_t(chosen)*32;
    memory.write_word(priorities+uint32_t(chosen)*2,priority);
    memory.write_long(voice,0xfffffffcu);
    memory.write_long(voice+16,memory.read_long(descriptor+4));
    memory.write_long(voice+8,memory.read_long(descriptor+8));
    memory.write_long(voice+28,memory.read_long(descriptor+12));
    memory.write_long(voice+24,0);
    if(!uint16_t(volume)) volume=memory.read_long(driver_state+0x1a);
    const auto signed_volume=int32_t(std::bit_cast<int16_t>(uint16_t(volume)));
    auto packed_volume=uint32_t(signed_volume)<<6;
    const auto loop=memory.read_long(descriptor+16);
    memory.write_long(voice+20,loop);
    if(loop) packed_volume|=0x80000000u;
    memory.write_long(voice+4,packed_volume);
    if(!pitch) pitch=memory.read_word(descriptor+2);
    const auto increment=(uint32_t(uint16_t(pitch))*28)/43;
    memory.write_long(voice+12,increment);
    memory.write_long(voice,28); // Publish only after the descriptor is complete.
    const auto handle=uint16_t(chosen+1);
    return {handle,moved_word(handle,false)};
}
namespace {
EffectVoice* native_voice(GameMemory& m,uint16_t handle){
    if(handle<16)return nullptr;
    auto& voice=m.effects.voices[handle%16];
    return voice.playing && voice.handle==handle ? &voice : nullptr;
}
void place(EffectVoice& voice,float x,float y,float z){
    const float distance=std::sqrt(x*x+y*y+z*z);
    const float pan=std::clamp(x/std::max(16.f,std::sqrt(x*x+.36f*z*z)), -.96f,.96f);
    // Rim level is the cartridge gain. Reach 60% at the deep end of the web.
    const float travel=std::clamp((distance-36.f)/(220.f-36.f),0.f,1.f);
    const float gain=EffectVoice::native_gain*(1.f-.4f*travel);
    const float opposite=std::sqrt((1.f-std::abs(pan))/(1.f+std::abs(pan)));
    const float behind=std::clamp(-z/50.f,0.f,1.f);
    voice.positioned=true;
    voice.pan=pan;
    voice.left=pan>0 ? gain*opposite : gain;
    voice.right=pan<0 ? gain*opposite : gain;
    voice.brightness=1.f-.52f*behind;
}
float coordinate(GameMemory& m,GameAddress p){return std::bit_cast<int32_t>(m.read_long(p))/65536.f;}
uint16_t start_native(GameMemory& m,uint16_t effect,GameAddress d,GameAddress emitter){
    if(!m.read_byte(driver_state+0x26))return 0;
    auto priority=m.read_word(0xea0e);
    if(!priority)priority=m.read_word(d);
    auto& pool=m.effects;
    auto* slot=pool.active_count()>=pool.limit ? pool.lowest_priority() :
        &*std::find_if(pool.voices.begin(),pool.voices.end(),[](const auto& voice){return !voice.playing;});
    if(slot->playing && priority<slot->priority)return 0;
    const auto index=unsigned(slot-pool.voices.data());
    *slot={};
    slot->serial=++pool.serial;
    slot->handle=uint16_t((1+(slot->serial%4094))*16+index);
    slot->priority=priority;slot->playing=true;
    slot->base=m.read_long(d+4);slot->length=m.read_long(d+8);
    slot->loop_base=m.read_long(d+12);slot->loop_length=m.read_long(d+16);
    auto volume=m.read_word(0xea10);
    if(!volume)volume=m.read_word(driver_state+0x1c);
    constexpr uint16_t particle_laser=11;
    const int gain=effect==particle_laser ? int16_t(volume)*48*4/5 : int16_t(volume)*64;
    slot->volume=uint32_t(gain) | (slot->loop_length?0x80000000u:0);
    auto pitch=uint16_t(m.read_long(0xea12));
    if(!pitch)pitch=m.read_word(d+2);
    slot->pitch=uint32_t(pitch)*28/43;
    if(emitter && emitter<=GameMemory::ram_size-16){
        float x=coordinate(m,emitter+4)-coordinate(m,0xe332);
        const float y=coordinate(m,emitter+8)-coordinate(m,0xe336);
        float z=coordinate(m,emitter+12)-coordinate(m,0xe33a);
        if(m.read_word(0xe99e)){
            const bool far=z>110.f;
            if(far){x=-x;z=220.f-z;}
            x=x*.5f+(far?.5f:-.5f)*std::max(16.f,z);
        }
        place(*slot,x,y,z);
    }
    return slot->handle;
}
}
// The cartridge reuses these two controls for warp, capture and power-up cues.
// Release their old loops before replacing the handles in the larger native pool.
void release_managed_loops(GameMemory& m){
    if(!m.effects.enabled)return;
    for(auto address:{0xea26,0xea28}){
        auto* voice=native_voice(m,m.read_word(address));
        if(voice && (voice->volume&0x80000000u))voice->playing=false;
    }
}
void position_warp_effect(GameMemory& m,uint16_t handle,int side,float depth,bool starting){
    auto* v=native_voice(m,handle);
    if(!v || (!starting && v->flyby!=side))return;
    v->flyby=side;
    place(*v,side*24.f,side*6.f,((side<0?145.f:320.f)-depth)*.55f);
}
ConditionCodes play_selected_effect(GameMemory& memory,ConditionCodes incoming,GameAddress emitter) {
    const auto selected=memory.read_word(0xea0c);
    // Keep the original word-sized multiply-by-40 table index.
    const auto index=add_word(uint16_t(selected<<5),uint16_t(selected<<3));
    const auto offset=index.value;
    const auto descriptor=0x9ac800u+20+int32_t(std::bit_cast<int16_t>(offset));
    const auto result=memory.effects.enabled ? SoundEffectResult{start_native(memory,selected,descriptor,emitter),{}} : start_sound_effect(memory,descriptor,memory.read_word(0xea0e),
        memory.read_word(0xea10),memory.read_long(0xea12),index.flags);
    memory.write_word(0xea2a,result.handle);
    memory.write_word(0xea0e,0);memory.write_word(0xea10,0);memory.write_long(0xea12,0);
    return moved_long(0,result.flags.extend);
}
SoundChangeResult change_sound_effect(GameMemory& memory,uint32_t commands,uint16_t handle,
                                       uint32_t volume_delta,uint32_t pitch_delta) {
    const auto index=uint16_t(handle-1),offset=uint16_t(index<<5);
    const bool shifted_out=bool(index&0x0800);
    auto flags=ConditionCodes{shifted_out,bool(offset&0x8000),offset==0,false,shifted_out};
    const auto voice=voices+int32_t(std::bit_cast<int16_t>(offset));
    SoundChangeResult result{offset,volume_delta,pitch_delta,flags};
    auto* native=native_voice(memory,handle);
    if(memory.effects.enabled && !native)return result;
    auto read=[&](unsigned field){return native?(field==4?native->volume:native->pitch):memory.read_long(voice+field);};
    auto write=[&](unsigned field,uint32_t value){
        if(!native)memory.write_long(voice+field,value);
        else if(field==4)native->volume=value;
        else native->pitch=value;
    };
    if(commands&1) {
        if(native)native->playing=false;else memory.write_long(voice,0xfffffffcu);result.flags=moved_long(0xfffffffcu,flags.extend);return result;
    }
    if(commands&2) {
        const auto volume=read(4)&0x7fffffffu;
        write(4,volume);flags=moved_long(volume,flags.extend);
    }
    if(commands&4) {
        const auto before=read(4);
        const auto changed=add_word(uint16_t(before),uint16_t(uint16_t(volume_delta)<<7));
        const uint16_t volume=changed.flags.overflow?0x7fff:changed.flags.negative?0:changed.value;
        const auto packed=(before&0xffff0000u)|volume;
        result.volume=(volume_delta&0xffff0000u)|volume;
        write(4,packed);flags=moved_long(packed,changed.flags.extend);
    }
    // The final BTST sets Z even when it leaves all other flags untouched.
    flags.zero=!(commands&8);
    if(commands&8) {
        const auto delta=uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(pitch_delta))));
        const auto changed=add_long(read(12),delta);
        result.pitch=changed.flags.overflow?0x7fffffffu:changed.flags.negative?0:changed.value;
        write(12,result.pitch);flags=moved_long(result.pitch,changed.flags.extend);
    }
    result.flags=flags;return result;
}
ConditionCodes set_effects_enabled(GameMemory& memory,bool enabled,ConditionCodes incoming) {
    memory.write_byte(driver_state+0x26,enabled?255:0);
    if(enabled)return incoming; // ST.B preserves CCR.
    memory.effects.stop_all();
    const unsigned count=memory.read_byte(driver_state+0x27)?6:2;
    for(unsigned i=0;i<count;++i) {
        const auto voice=voices+(5-i)*32;
        memory.write_long(voice,0xfffffffcu);memory.write_long(voice+4,0);
    }
    return moved_long(0,incoming.extend);
}
ConditionCodes stop_warp_audio(GameMemory& memory,bool clear_running_flag,ConditionCodes incoming) {
    if(clear_running_flag)memory.write_word(0xea48,0);
    change_sound_effect(memory,1,memory.read_word(0xea26),0,0);
    auto flags=change_sound_effect(memory,1,memory.read_word(0xea28),0,0).flags;
    flags=moved_word(memory.read_word(0xea30),flags.extend);
    if(!flags.zero) {
        flags=set_effects_enabled(memory,false,flags);flags=set_effects_enabled(memory,true,flags);
    }
    return flags;
}
}
