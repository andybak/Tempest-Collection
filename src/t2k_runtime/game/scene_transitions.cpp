#include "scene_transitions.h"
#include "integer_operations.h"
#include "gpu_framebuffer.h"
#include "gpu_storage.h"
#include "random_table.h"
namespace tempest2000 {
DrawPreparation prepare_meltovision_frame(GameMemory& memory,GameAddress a1,ConditionCodes incoming){
 const auto phase=uint16_t(memory.read_word(0xe3cc)+1);memory.write_word(0xe3cc,phase);
 if(!(phase&3u)){
  auto angle=memory.read_byte(0xe3d1);
  if(angle){if(!(angle&128u))angle=uint8_t(angle-2);memory.write_byte(0xe3d1,uint8_t(angle+1));}
 }
 memory.write_long(0xf03ff4,0x4420);memory.write_long(0xf03ff0,0x4420);
 const auto center=add_long(0x780000,memory.read_long(0xea9a));
 const uint32_t parameters[]={memory.read_long(0x7fac),384,uint16_t(240+memory.read_word(0xea94)),500,500,
     memory.read_word(0xe3d0)&255u,0xc00000,center.value,0,memory.read_long(0x7fd4)};
 for(unsigned i=0;i<10;++i)memory.write_long(0xf03f60+i*4,parameters[i]);
 memory.write_long(0xf03ffc,2);
 return {0x81bbfa,a1,0xf03f88,moved_long(2,center.flags.extend)};
}
ConditionCodes advance_meltovision_counter(GameMemory& memory,ConditionCodes incoming){
 const auto next=subtract_word(memory.read_word(0xe3c8),1);memory.write_word(0xe3c8,next.value);
 if(next.flags.negative){memory.write_word(0xe8b2,0xffff);memory.write_word(0xe368,1);return moved_word(1,next.flags.extend);}
 return next.flags;
}

MeltovisionRun begin_meltovision(GameMemory& m) {
    constexpr auto overlay_mode=address::beasties+76;
    if (!(m.read_word(overlay_mode)&0x8000)) {
        uint16_t height=uint16_t(240+m.read_word(0xea94)),offset=0;
        if (m.read_word(0xea8e)) {
            height-=8;
            offset=8;
            m.write_word(0xea8e,0);
        }
        copy_framebuffer_rectangle(m,0x50000,m.read_long(0xf03ff8),{0,0,384,height,0,offset},FramebufferCopy::transparent_screen);
        m.write_word(overlay_mode,0xffff);
    }
    return begin_meltovision_without_overlay(m);
}
MeltovisionRun begin_meltovision_without_overlay(GameMemory& m) {
    m.write_word(0xea44,0);
    m.write_long(0xe400,0x806052);
    m.write_long(0xe326,0x806034);
    m.write_word(0xe3c8,150);
    const auto random_angle=uint8_t((random_byte(m,0).value&7)-3);
    m.write_word(0xe3d0,random_angle);
    m.write_long(0x7fd4,0xf80000);
    const auto saved_reset=m.read_word(0xe9b0);
    m.write_word(0xe9b0,0);
    m.write_word(0xe368,1);
    m.write_word(0xe36a,0);
    m.write_word(0xe8b2,0);
    m.write_word(0xe366,1);
    return {saved_reset,false};
}

void resume_meltovision(GameMemory& m,CartridgeEeprom& saves,MeltovisionRun& run) {
    if (run.finished || m.read_word(0xe366)) return;
    if (m.read_word(0xe854)) throw std::runtime_error("Unexpected pause during meltovision");
    m.write_long(0xf03ff8,m.read_long(0x7fb0));
    prepare_meltovision_frame(m,0,{});
    submit_gpu_draw(m,0x81bbfa,false,true);
    if (m.read_word(0xea58)) {
        save_cartridge_settings(m,saves);
        m.write_word(0xea58,0);
    }
    m.write_word(0xe368,1);
    if (m.read_word(0xe9b0)||m.read_word(0xe8b2)) {
        m.write_word(0xea44,0);
        m.write_long(0xe326,0x80e5aa);
        for (uint32_t i=0;i<384*280*2;i+=4) m.write_long(0x50000+i,0);
        m.write_word(0xe9b0,run.saved_reset);
        run.finished=true;
    }
    m.write_word(0xe366,1);
}
}
