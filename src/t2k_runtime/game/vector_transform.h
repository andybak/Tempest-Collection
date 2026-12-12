#pragma once
#include "player_placement.h"
#include <array>
namespace tempest2000 {
struct VectorTransformContext {
    uint32_t rotation_mode,horizontal_scale;
    std::array<uint32_t,3> translation;
    GameAddress vertices;
    std::array<double,3> angle_offset{};
    std::optional<ClawPoseBlend> claw_pose;
};
struct TransformedVectorVertex {
    uint32_t screen_x,screen_y,intensity,x,y,z;
    double precise_depth=0,precise_x=0,precise_y=0;
};
// Native math/cache helpers from llama's vector path. These do not rasterize
// lines or stand in for the complete vect3d operation.
VectorTransformContext initialize_vector_transform(GameMemory&);
TransformedVectorVertex transform_vector_vertex(GameMemory&,const VectorTransformContext&,uint16_t index);
// Completed llama vect3d pixel/cache effect. Loader/register state and
// asynchronous submission/completion are separate contracts.
void render_vector_object(GameMemory&,GameAddress framebuffer,GameAddress claw=0);
void render_segmented_line(GameMemory&,GameAddress framebuffer);
// Completed goat selector 4 matrix storage; GPU control registers/timing are
// outside this boundary.
double sample_rotation_sine(const GameMemory&,double angle);
void prepare_viewer_matrix(GameMemory&);
// Goat vect3d: uses the previously prepared viewer matrix and dynamic viewport
// centres; retains the original combined object matrix in GPU shared RAM.
void render_matrix_vector_object(GameMemory&,GameAddress framebuffer);
}
