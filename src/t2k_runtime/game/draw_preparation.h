#pragma once
#include "game_memory.h"
#include "condition_codes.h"
#include <array>
namespace tempest2000 {
enum class VectorPreparation {
    position,depth_only,header_only,selected_program,selected_angle
};
struct DrawPreparation {
    // A nonzero program is an explicit handoff, not a completed draw.
    GameAddress program=0,header_end=0,input_end=0;
    ConditionCodes flags;
    bool particle_pixels=false;
};
DrawPreparation prepare_vector_draw(GameMemory&,GameAddress object,GameAddress header,
    GameAddress destination,VectorPreparation,uint32_t depth,uint32_t angle,
    GameAddress program,ConditionCodes);
DrawPreparation prepare_object_draw(GameMemory&,GameAddress object,ConditionCodes);
DrawPreparation prepare_web_draw(GameMemory&,GameAddress object,
                                  const std::array<uint32_t,3>& viewpoint,ConditionCodes);
struct PolygonDrawParameters {
    std::array<uint32_t,3> position;
    std::array<uint32_t,2> center;
    uint32_t angle;
};
DrawPreparation prepare_solid_draw(GameMemory&,GameAddress shape,PolygonDrawParameters,
                                   bool default_center,ConditionCodes);
enum class EffectPreparation {pixel_explosion,particle_beam,particle_sphere};
DrawPreparation prepare_effect_draw(GameMemory&,GameAddress object,GameAddress preserved_a1,
                                    EffectPreparation,ConditionCodes);
}
