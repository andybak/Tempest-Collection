#include "draw_preparation.h"
#include "integer_operations.h"
#include "object_lists.h"
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress input_buffer=0xf03f60,scaler=0xf03fd4,selector=0xf03ffc;
constexpr GameAddress fast_vector=0x81a526,saved_draw=0xe828;
ConditionCodes compare_depth(uint32_t left,uint32_t right,bool extend) {
    auto flags=subtract_long(left,right).flags;flags.extend=extend;return flags;
}
}
DrawPreparation prepare_vector_draw(GameMemory& memory,GameAddress object,GameAddress header,
    GameAddress destination,VectorPreparation entry,uint32_t depth,uint32_t angle,
    GameAddress program,ConditionCodes incoming) {
    auto flags=incoming;
    if(entry==VectorPreparation::position) {
        destination=input_buffer+4;
        const auto x=subtract_long(memory.read_long(object+4),memory.read_long(0xe332));
        memory.write_long(destination,x.value);destination+=4;
        const auto y=subtract_long(memory.read_long(object+8),memory.read_long(0xe336));
        memory.write_long(destination,y.value);destination+=4;depth=memory.read_long(object+12);
    }
    if(entry==VectorPreparation::position || entry==VectorPreparation::depth_only) {
        const auto z=subtract_long(depth,memory.read_long(0xe33a));memory.write_long(destination,z.value);destination+=4;flags=z.flags;
    }
    if(entry!=VectorPreparation::selected_program && entry!=VectorPreparation::selected_angle)program=fast_vector;
    if(entry!=VectorPreparation::selected_angle)angle=memory.read_word(object+28);
    memory.write_long(header+24,angle&255);
    memory.write_long(header+28,memory.read_word(object+30)&255);
    memory.write_long(header+32,memory.read_word(object+32)&255);
    auto source=header;
    for(unsigned i=0;i<12;++i){memory.write_long(destination,memory.read_long(source));source+=4;destination+=4;}
    memory.write_long(destination,memory.read_word(object+40)&255);destination+=4;
    const auto scale=uint32_t(int32_t(std::bit_cast<int16_t>(memory.read_word(object+42))));
    memory.write_long(scaler,scale);memory.write_long(saved_draw+4,source);
    memory.write_long(saved_draw+8,memory.read_long(object));memory.write_long(selector,2);
    return {program,source,destination,moved_long(2,flags.extend)};
}
DrawPreparation prepare_object_draw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_long(saved_draw,object);const auto header=memory.read_long(object);
    if(!(header&0x80000000u))
        return prepare_vector_draw(memory,object,header,0,VectorPreparation::position,0,0,0,incoming);
    const auto record=memory.read_long(address::free_priority);
    memory.write_long(record,object);const auto depth=memory.read_long(object+12);memory.write_long(record+12,depth);
    auto successor=memory.read_long(address::active_priority),previous=successor;
    auto flags=incoming;
    while(true) {
        flags=compare_depth(successor,no_object,flags.extend);
        if(successor==no_object)break;
        flags=compare_depth(depth,memory.read_long(successor+12),flags.extend);
        if(!signed_less(flags))break;
        previous=successor;successor=memory.read_long(successor+8);
    }
    return {0,0,0,insert_priority(memory,record,successor,previous,flags)};
}
DrawPreparation prepare_web_draw(GameMemory& memory,GameAddress object,
    const std::array<uint32_t,3>& viewpoint,ConditionCodes incoming) {
    memory.write_long(saved_draw,object);const auto header=memory.read_long(object);
    const auto x=subtract_long(memory.read_long(object+4),viewpoint[0]);memory.write_long(input_buffer+4,x.value);
    const auto y=subtract_long(memory.read_long(object+8),viewpoint[1]);memory.write_long(input_buffer+8,y.value);
    auto z=subtract_long(memory.read_long(object+12),viewpoint[2]);const bool duel=memory.read_word(0xe99e)!=0;
    if(duel)z=subtract_long(z.value,0x40000);
    memory.write_long(input_buffer+12,z.value);
    return prepare_vector_draw(memory,object,header,input_buffer+16,
        duel?VectorPreparation::selected_program:VectorPreparation::header_only,0,0,duel?0x81afae:fast_vector,z.flags);
}
DrawPreparation prepare_solid_draw(GameMemory& memory,GameAddress shape,PolygonDrawParameters parameters,
    bool default_center,ConditionCodes incoming) {
    if(default_center){parameters.position[0]=parameters.position[1]=0;parameters.center={9,9};}
    auto destination=input_buffer;memory.write_long(destination,shape);destination+=4;
    for(auto coordinate:parameters.position){memory.write_long(destination,coordinate);destination+=4;}
    for(auto center:parameters.center){memory.write_long(destination,center);destination+=4;}
    memory.write_long(destination,parameters.angle);memory.write_long(selector,0);
    return {0x81eb52,shape,destination+4,moved_long(0,incoming.extend)};
}
DrawPreparation prepare_effect_draw(GameMemory& memory,GameAddress object,GameAddress a1,
    EffectPreparation kind,ConditionCodes incoming) {
    auto flags=incoming;
    auto destination=input_buffer;
    const auto put=[&](uint32_t value){memory.write_long(destination,value);destination+=4;};
    const auto put_position=[&]{
        uint32_t depth=0;
        for(unsigned axis=0;axis<3;++axis) {
            const bool beam_y=kind==EffectPreparation::particle_beam && axis==1;
            if(beam_y)memory.prepare_gpu_field(DrawBoundary::BeamY);
            const auto coordinate=memory.read_long(object+4+axis*4);
            if(beam_y)memory.prepare_gpu_field(DrawBoundary::BeamCameraY);
            const auto difference=subtract_long(coordinate,memory.read_long(0xe332+axis*4));
            put(difference.value);
            flags=difference.flags;
            depth=difference.value;
        }
        return depth;
    };
    if(kind==EffectPreparation::pixel_explosion){
        memory.write_long(selector,4);put(0x820000);put(memory.read_long(object+36));put(memory.read_long(object+46));
        const auto scale=memory.read_long(object+42);
        memory.prepare_gpu_field(DrawBoundary::SpriteScale);
        const auto quarter=(scale>>2)|((scale&0x80000000u)?0xc0000000u:0u);
        put(quarter);put(quarter);put(0);put(0);put(1);
        const auto depth=put_position();
        return {0x81ca4a,a1,destination,moved_long(depth,flags.extend),true};
    }
    if(kind==EffectPreparation::particle_beam){
        memory.write_long(selector,6);put(4);
        const auto phase=put_position()>>16;
        memory.prepare_gpu_field(DrawBoundary::BeamColour);
        const auto sin_byte=memory.read_byte(0x815a46+(phase&255u));
        const auto cos_byte=memory.read_byte(0x815a46+((phase+64)&255u));
        const auto red=(uint32_t(int32_t(std::bit_cast<int8_t>(sin_byte)))+128u)&0xf0u;
        const auto blue=uint32_t(int32_t(std::bit_cast<int8_t>(cos_byte)))+128u;
        put(red|((blue>>4)&15u));put(0x80000);put(phase&255u);
        return {0x81d0da,a1,destination,moved_long(phase&255u,bool(blue&8u))};
    }
    put_position();
    const auto scale=memory.read_word(object+42)&255u;
    const auto colour=((255u-(scale>>2))&15u)|memory.read_word(object+46);
    put(scale<<2);put(0);put(memory.read_word(0xe37e)&255u);
    const auto type=uint16_t(memory.read_word(object+48)-1);
    const auto table=0x807494u+uint32_t(std::bit_cast<int16_t>(uint16_t(type<<4)));
    for(unsigned field=0;field<4;++field)put(memory.read_long(table+field*4));
    put(colour);put(255u-scale);memory.write_long(selector,4);
    return {0x81e10e,table+16,destination,moved_long(4,scale!=0)};
}

}
