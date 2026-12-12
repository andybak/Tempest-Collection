#pragma once
#include "game_memory.h"
#include "condition_codes.h"
#include <array>

namespace tempest2000 {
struct VectorParameters {
    std::array<uint32_t,3> scale;
    std::array<uint32_t,3> center;
    uint16_t angle_xy,angle_xz,angle_yz;
};
struct Vector2DParameters {
    uint32_t x_scale,y_scale,x_center,y_center;
    uint16_t angle;
    // The original clears only the low words of its extent accumulators.
    uint32_t x_extent_seed,y_extent_seed;
};
struct GeometryBuildResult {
    GameAddress object=0,source_end=0,header_end=0,vertex_end=0,connection_end=0,lane_end=0;
    ConditionCodes flags;
};
GeometryBuildResult initialize_vector_header(GameMemory&,GameAddress object,const VectorParameters&);
GeometryBuildResult build_vector_3d(GameMemory&,GameAddress source,const VectorParameters&);
GeometryBuildResult build_vector_2d(GameMemory&,GameAddress object,GameAddress source,
                                    const Vector2DParameters&,ConditionCodes);
GeometryBuildResult extrude_web(GameMemory&,GameAddress source,GameAddress lane_table,
                                uint32_t depth,const VectorParameters&);
GeometryBuildResult build_claw_geometry(GameMemory&);
GeometryBuildResult build_web_geometry(GameMemory&,const VectorParameters&);
}
