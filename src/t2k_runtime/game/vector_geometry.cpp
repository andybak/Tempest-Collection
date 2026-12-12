#include "vector_geometry.h"
#include "integer_operations.h"
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress next_header=0xe32e,next_vertices=0x84a2,next_connections=0x84a6;
constexpr GameAddress web_z=0xc984,web_x=0xc986,web_points=0xc988,web_angles=0xc98c;
constexpr GameAddress web_lanes=0xc990,web_start=0xc992,web_closed=0xdb3e;
uint32_t sign_extend(uint16_t value) {return uint32_t(int32_t(std::bit_cast<int16_t>(value)));}
void append_word(GameMemory& memory,GameAddress& destination,uint16_t value) {
    memory.write_word(destination,value);destination+=2;
}
void append_long(GameMemory& memory,GameAddress& destination,uint32_t value) {
    memory.write_long(destination,value);destination+=4;
}
void publish_geometry(GameMemory& memory,const GeometryBuildResult& result) {
    memory.write_long(next_connections,result.connection_end);
    memory.write_long(next_vertices,result.vertex_end);
    memory.write_long(next_header,result.header_end);
}
}
GeometryBuildResult initialize_vector_header(GameMemory& memory,GameAddress object,const VectorParameters& p) {
    auto destination=object;
    for(auto value:p.scale)append_long(memory,destination,value);
    for(auto value:p.center)append_long(memory,destination,value);
    append_long(memory,destination,p.angle_xz);
    append_long(memory,destination,p.angle_xy);
    append_long(memory,destination,p.angle_yz);
    const auto alignment=add_long(memory.read_long(next_vertices),4);
    const auto vertices=alignment.value&0xfffffffcu;
    const auto connections=memory.read_long(next_connections);
    append_long(memory,destination,vertices);append_long(memory,destination,connections);
    return {object,0,destination,vertices,connections,0,moved_word(1,alignment.flags.extend)};
}
GeometryBuildResult build_vector_3d(GameMemory& memory,GameAddress source,const VectorParameters& p) {
    auto result=initialize_vector_header(memory,memory.read_long(next_header),p);
    uint16_t number=1,color=0;
    bool done=false;
    for(uint32_t vertex=0;vertex<65536 && !done;++vertex) {
        for(unsigned axis=0;axis<3;++axis) {
            const auto value=memory.read_byte(source++);
            // The actual instruction tests every component, not just X.
            if(!value){done=true;break;}
            append_long(memory,result.vertex_end,value);
        }
        if(done)break;
        if(!memory.read_byte(source))++source;
        else {
            append_word(memory,result.connection_end,number);
            for(uint32_t connection=0;;++connection) {
                if(connection>=65536)throw std::runtime_error("Unterminated vector connections");
                auto index=memory.read_byte(source++);
                if(index&0x80) {
                    color=uint16_t(memory.read_byte(source++))<<8;
                    index=memory.read_byte(source++);
                }
                const auto value=index?uint16_t(index|color):0;
                append_word(memory,result.connection_end,value);
                if(!value)break;
            }
        }
        const auto increment=add_word(number,1);number=increment.value;result.flags=increment.flags;
    }
    if(!done)throw std::runtime_error("Unterminated vector vertices");
    append_long(memory,result.connection_end,0);
    append_long(memory,result.header_end,number);
    publish_geometry(memory,result);result.source_end=source;
    result.flags=moved_long(result.header_end,result.flags.extend);
    return result;
}
GeometryBuildResult build_vector_2d(GameMemory& memory,GameAddress object,GameAddress source,
                                    const Vector2DParameters& p,ConditionCodes incoming) {
    memory.write_long(object,p.x_scale);memory.write_long(object+4,p.y_scale);
    memory.write_long(object+16,p.x_center);memory.write_long(object+20,p.y_center);memory.write_word(object+24,p.angle);
    uint32_t extent_x=p.x_extent_seed&0xffff0000u,extent_y=p.y_extent_seed&0xffff0000u;
    auto destination=object+32;
    auto previous_x=p.x_scale,previous_y=p.y_scale;
    bool done=false;
    for(uint32_t vertex=0;vertex<65536;++vertex) {
        const auto x=memory.read_byte(source++);
        if(x&0x80){done=true;break;}
        const auto y=memory.read_byte(source++),info=memory.read_byte(source++);
        const auto raw_x=uint16_t((previous_x&0xff00u)|x);
        const auto raw_y=uint16_t((previous_y&0xff00u)|y);
        if(signed_less(compare_word(uint16_t(extent_x),raw_x,incoming.extend)))extent_x=(extent_x&0xffff0000u)|raw_x;
        if(signed_less(compare_word(uint16_t(extent_y),raw_y,incoming.extend)))extent_y=(extent_y&0xffff0000u)|raw_y;
        previous_x=uint32_t(x)<<16;previous_y=uint32_t(y)<<16;
        append_long(memory,destination,previous_x);append_long(memory,destination,previous_y);
        append_long(memory,destination,uint32_t(int32_t(std::bit_cast<int8_t>(info))));
    }
    if(!done)throw std::runtime_error("Unterminated 2D vector vertices");
    append_long(memory,destination,0xffffffff);
    memory.write_long(object+8,extent_x);memory.write_long(object+12,extent_y);
    return {object,source,destination,0,0,0,moved_long(extent_y,incoming.extend)};
}
GeometryBuildResult extrude_web(GameMemory& memory,GameAddress source,GameAddress lane_table,
                                uint32_t depth,const VectorParameters& p) {
    const auto object=memory.read_long(next_header);
    memory.write_word(web_closed,0);
    auto result=initialize_vector_header(memory,object,p);
    const auto first_connection=result.connection_end;
    const auto depth_word=uint16_t(depth);
    const auto centered_depth=uint16_t((depth_word>>1)|(depth_word&0x8000));
    memory.write_word(web_z,centered_depth);
    const auto segments=memory.read_word(source);source+=2;memory.write_word(web_lanes,segments);
    memory.write_word(web_start,memory.read_word(source));source+=2;memory.write_long(web_points,source);
    uint16_t number=1,maximum_y=0;
    append_long(memory,lane_table,result.connection_end);
    for(uint32_t point=0;point<=segments;++point) {
        const auto x=memory.read_word(source),y=memory.read_word(source+2);source+=4;
        if(!signed_less(compare_word(y,maximum_y,false)))maximum_y=y;
        append_long(memory,result.vertex_end,sign_extend(x));append_long(memory,result.vertex_end,sign_extend(y));
        append_long(memory,result.vertex_end,0);
        append_long(memory,result.vertex_end,sign_extend(x));append_long(memory,result.vertex_end,sign_extend(y));
        append_long(memory,result.vertex_end,depth);
        append_word(memory,result.connection_end,number);
        if(point==segments)break;
        append_word(memory,result.connection_end,uint16_t(number+1));
        append_word(memory,result.connection_end,uint16_t(number+2));append_word(memory,result.connection_end,0);
        append_word(memory,result.connection_end,uint16_t(number+1));
        append_word(memory,result.connection_end,uint16_t(number+3));append_word(memory,result.connection_end,0);
        append_long(memory,lane_table,result.connection_end);number=add_word(number,2).value;
    }
    number=add_word(number,1).value;append_word(memory,result.connection_end,number);
    const auto closed=memory.read_word(source+4);memory.write_word(web_closed,closed);
    if(closed) {
        memory.write_word(web_lanes,add_word(memory.read_word(web_lanes),1).value);
        append_word(memory,result.connection_end,1);append_word(memory,result.connection_end,0);
        append_word(memory,result.connection_end,number);append_word(memory,result.connection_end,2);
    }
    append_long(memory,result.connection_end,0);append_long(memory,result.header_end,number);
    source+=6;memory.write_long(web_angles,source);publish_geometry(memory,result);
    append_long(memory,lane_table,first_connection);
    const auto half_maximum=uint16_t((maximum_y>>1)|(maximum_y&0x8000));
    const auto ignored_center=add_word(half_maximum,1);
    // The computed maximum is discarded by the actual constant write.
    memory.write_word(web_x,8);memory.write_long(object+12,8);memory.write_long(object+20,centered_depth);
    result.source_end=source;result.lane_end=lane_table;
    result.flags=moved_long(centered_depth,ignored_center.flags.extend);
    return result;
}
GeometryBuildResult build_claw_geometry(GameMemory& memory) {
    const VectorParameters p{{0,1,1},{9,9,0},0,0,0};GeometryBuildResult result;
    for(unsigned claw=0;claw<8;++claw) {
        result=build_vector_3d(memory,memory.read_long(0x8158fe + claw*4),p);
        memory.write_long(0xdb40+claw*4,result.object);
    }
    result.flags=moved_word(0,result.flags.extend);return result;
}
GeometryBuildResult build_web_geometry(GameMemory& memory,const VectorParameters& incoming) {
    auto raw=GameAddress(0x7d3e),web=GameAddress(0x84aa);auto p=incoming;GeometryBuildResult result;
    for(unsigned count=0;count<256;++count) {
        const auto source=memory.read_long(raw);
        p.scale={1,1,1};p.center[1]=8;p.angle_xy=p.angle_xz=p.angle_yz=0;
        result=extrude_web(memory,source,web+32,40,p);
        p.center[2]=memory.read_word(web_z);
        raw+=4;memory.write_long(web,result.object);memory.write_long(web+4,memory.read_long(web_angles));
        memory.write_long(web+8,memory.read_long(web_points));memory.write_word(web+12,memory.read_word(web_lanes));
        memory.write_long(web+14,memory.read_long(web_start));memory.write_word(web+18,memory.read_word(web_x));
        memory.write_word(web+20,memory.read_word(web_z));memory.write_word(web+22,memory.read_word(web_closed));web+=128;
        if(!memory.read_long(raw)){result.flags=moved_long(0,result.flags.extend);return result;}
    }
    throw std::runtime_error("Unterminated raw web table");
}
}
