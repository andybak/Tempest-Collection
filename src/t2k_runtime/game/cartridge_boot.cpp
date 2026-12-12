#include "cartridge_boot.h"
#include "display_list.h"
#include "music_control.h"
#include "object_lists.h"
#include <bit>

namespace tempest2000 {
namespace {
void initialize_video(GameMemory& m,StartupDevices& bus) {
    m.write_word(0x18d36,0);
    const bool pal = !(bus.read_video_config() & 16);
    if (pal) m.write_word(0x18d36,1);
    const uint16_t width = pal ? 1381 : 1409, height = pal ? 287 : 241;
    const int x = pal ? 843 : 823, y = pal ? 322 : 266;
    m.write_word(0x18d38,width);
    m.write_word(0x18d30,height);
    const auto end = uint16_t((width/2-1)|0x400);
    const auto start = uint16_t(x-width/2+4);
    m.write_word(0x18d3c,end);
    bus.write_word(0xf0003c,end);
    m.write_word(0x18d3a,start);
    bus.write_word(0xf00038,start);
    bus.write_word(0xf0003a,start);
    m.write_word(0x18d32,uint16_t(y-height));
    m.write_word(0x18d34,uint16_t(y+height));
    bus.write_word(0xf00048,0xffff);
    bus.write_word(0xf00058,0);
    bus.write_long(0xf0002a,0);
}

void initialize_sound(GameMemory& m,StartupDevices& bus) {
    bus.write_long(0xf1a114,0);
    bus.write_long(0xf1a100,0);
    // The inclusive DBRA copies one long beyond the 868-byte payload.
    for (unsigned offset=0;offset<872;offset+=4)
        m.write_long(0xf1b000+offset,m.read_long(0x5ed4+offset));
    for (unsigned i=0;i<6;++i) {
        const auto voice = 0xf1b800+32*i;
        m.write_long(voice,0xfffffffc);
        m.write_long(voice+4,0x4000);
        for (unsigned offset=8;offset<32;offset+=4) m.write_long(voice+offset,0);
    }
    bus.write_long(0xf1a150,27);
    bus.write_long(0xf1a154,21);
    bus.write_long(0xf1a110,0xf1b000);
    bus.write_long(0xf1a114,1);
    for (unsigned i=0;i<802;++i)
        m.write_word(0x5852+2*i,uint16_t(0xef74/(108+i)));
    m.write_long(0xf1b35c,0xffffffff);
}
}

void configure_input_timer(GameMemory& m,StartupDevices& bus) {
    const bool rotary = (m.read_byte(0x80b0)&24)!=0;
    auto period = m.read_word(0xe9fe);
    if (rotary) period >>= 3;
    bus.write_word(0xf00052,period);
    m.write_word(0xea88,period);
    m.write_word(0xea78,rotary ? 1 : 0);
}

void initialize_cartridge_hardware(GameMemory& m,StartupDevices& bus) {
    bus.write_long(0xf0210c,0x70007);
    bus.write_long(0xf1a10c,0x70007);
    bus.write_word(0xf14000,0x100);
    bus.write_word(0xf000e0,1);
    m.write_long(0x100,0x8028a6);
    initialize_video(m,bus);
    initialize_display_lists(m);
    const auto display = std::rotl(m.read_long(0xef9a),16);
    bus.write_word(0xf00024,0);
    bus.write_long(0xf00020,display);

    for (unsigned offset=0;offset<0x43e4;offset+=4)
        m.write_long(0x4000+offset,m.read_long(0x815fb2+offset));
    for (unsigned offset=0;offset<=0x66c4;offset+=4)
        m.write_long(0x83e6+offset,0);
    m.write_word(0xcac0,32);
    m.write_byte(0x40a0,9);
    m.write_word(0xe9b6,0);
    m.write_word(0xe9ec,3);
    m.write_word(0xe9ee,15);
    m.write_word(0xe9f2,15);
    initialize_sound(m,bus);
    change_music_volume(m,0,1,true,{});
    change_music_volume(m,0,0,true,{});
    initialize_beasties(m,{});
    m.write_word(0xe36a,0xffff);
    m.write_word(0xea06,0);
    m.write_word(0xea08,0);
    m.write_word(0xe368,0);
    m.write_long(0x30100,0xffffffff);
    m.write_long(0xe9fc,0x03e70213);
    m.write_long(0xe326,0x80e5aa);
    m.write_long(0xe32a,0x80e5aa);
    configure_input_timer(m,bus);
    m.write_long(0x100,0x80d772);
    bus.write_word(0xf0004e,m.read_word(0x18d34)|1);
    bus.write_word(0xf00050,m.read_word(0xe9fc));
    bus.write_word(0xf000e0,m.read_byte(0x40a0));
}
}
