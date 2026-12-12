#include "fireworks.h"
#include "object_lists.h"
#include "world_drawing.h"
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress position=0xe8f6,velocity=0xe902,duration=0xe90e,color=0xe910;
constexpr GameAddress delay=0xe912,program=0xe914,stack_pointer=0xe918,stack_base=0xe91c;

void launch(GameMemory& m) {
    const auto free=m.read_word(address::spawn_capacity);
    if(free&0x8000)return;
    const auto o=m.read_long(address::free_objects);
    for(unsigned axis=0;axis<3;++axis) {
        m.write_long(o+4+4*axis,m.read_long(position+4*axis));
        m.write_long(o+16+4*axis,m.read_long(velocity+4*axis));
    }
    m.write_long(o+28,0x100);m.write_word(o+32,m.read_word(duration));m.write_word(o+34,14);
    m.write_word(o+36,0);m.write_word(o+38,1);m.write_word(o+40,m.read_word(color));
    m.write_long(o+50,0);m.write_word(o+54,29);
    m.write_word(address::spawn_capacity,free-1);insert_object(m,o,{});
}
void run_script(GameMemory& m) {
    m.write_word(delay,m.read_word(delay)-1);
    if(!(m.read_word(delay)&0x8000))return;
    auto pc=m.read_long(program);
    for(;;) {
        const auto op=m.read_byte(pc++);
        const auto stack=m.read_long(stack_pointer);
        switch(op) {
        case '.':launch(m);break;
        case 'd':m.write_word(duration,m.read_byte(pc++));break;
        case 'c':m.write_word(color,m.read_byte(pc++));break;
        case 'w':m.write_word(delay,m.read_byte(pc++));m.write_long(program,pc);return;
        case '(':
            m.write_word(stack,m.read_byte(pc++));m.write_long(stack+2,pc);m.write_long(stack_pointer,stack+6);break;
        case ')':
            m.write_word(stack-6,m.read_word(stack-6)-1);
            if(m.read_word(stack-6)&0x8000)m.write_long(stack_pointer,stack-6);
            else pc=m.read_long(stack-4);
            break;
        case '[':m.write_long(stack,pc);m.write_long(stack_pointer,stack+4);break;
        case ']':pc=m.read_long(stack-4);break;
        case '+':case '-': {
            const bool change_duration=m.read_byte(pc++)=='d';
            const auto addr=change_duration?duration:color;
            const auto step=change_duration?5:1;
            m.write_word(addr,m.read_word(addr)+(op=='+'?step:-step));
            break;
        }
        default: {
            const bool speed=op<='Z';
            const auto addr=(speed?velocity:position)+4u*uint8_t(op-(speed?'X':'x'));
            switch(m.read_byte(pc++)) {
            case '!':m.write_long(addr,0u-m.read_long(addr));break;
            case '=':m.write_long(addr,uint32_t(int32_t(std::bit_cast<int8_t>(m.read_byte(pc++)))*4096));break;
            case '+':m.write_long(addr,m.read_long(addr)+(uint32_t(m.read_byte(pc++))<<12));break;
            case '-':m.write_long(addr,m.read_long(addr)-(uint32_t(m.read_byte(pc++))<<12));break;
            }
        }
        }
    }
}
}
void start_fireworks(GameMemory& m,GameAddress script) {
    m.write_word(delay,1);m.write_long(program,script);m.write_long(stack_pointer,stack_base);
}
void advance_fireworks(GameMemory& m) {
    run_script(m);
    update_scene_objects(m);
}
}
